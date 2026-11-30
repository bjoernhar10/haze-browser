#!/usr/bin/env bash
# Copyright 2026 The Haze Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file.
#
# The parts of .github/workflows/build.yml that are more than one command.
#
#   scripts/ci.sh pack FILE           build/ -> FILE, to hand to the next job
#   scripts/ci.sh unpack FILE         FILE -> build/
#   scripts/ci.sh stamp-patches       record the patches build/src has
#   scripts/ci.sh catch-up-patches [COMMIT]
#                                     apply patches added since then
#   scripts/ci.sh bundle dev|release FILE
#                                     the runnable browser, without objects
#   scripts/ci.sh smoke dev|release DIR
#                                     start Haze once, check its name and
#                                     profile folder, screenshot into DIR
#
# A Chromium build takes longer than one GitHub job may run, so each job
# builds until a deadline and passes the whole tree on. tar keeps file times,
# which is what lets ninja in the next job see what is already built.
# Windows runs this from Git Bash; its smoke test is scripts/ci_smoke.ps1.

. "$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)/lib.sh"

HAZE_SCRIPT_NAME="ci.sh"

# zstd where the runner has it, gzip otherwise. The format goes into the file
# name only by convention; unpack looks at the magic bytes.
compressor() {
  if command -v zstd >/dev/null 2>&1; then
    printf 'zstd -T0 -3 -q\n'
  else
    printf 'gzip -1\n'
  fi
}

pack() {
  local file="$1"
  haze_require_dir "${HAZE_SRC_DIR}"
  haze_step "packing build/ into ${file}"
  # The tarball and the domain substitution cache only matter for a rebase,
  # which CI never does.
  rm -rf "${HAZE_DOWNLOAD_DIR}" "${HAZE_DOMSUB_CACHE}"
  local started
  started=$(haze_now)
  tar -C "${HAZE_BUILD_DIR}" -cf - . | $(compressor) > "${file}"
  haze_info "$(haze_disk_usage "${file}") in $(haze_elapsed "${started}")"
}

decompress() {
  local file="$1" magic
  magic=$(od -An -tx1 -N4 "${file}" | tr -d ' \n')
  case "${magic}" in
    28b52ffd) zstd -d -q -c "${file}" ;;
    1f8b*) gzip -d -c "${file}" ;;
    *) haze_die "${file} is neither zstd nor gzip" ;;
  esac
}

# Git Bash's tar makes a symlink by copying its target, which fails when the
# target comes later in the archive. Such links are made again in a second
# pass, once every target exists; any other tar error still fails.
unpack() {
  local file="$1" errors started
  haze_require_file "${file}"
  haze_step "unpacking ${file} into build/"
  mkdir -p "${HAZE_BUILD_DIR}"
  errors=$(mktemp)
  started=$(haze_now)
  if ! decompress "${file}" | tar -C "${HAZE_BUILD_DIR}" -xf - 2> "${errors}"; then
    local links
    links=$(sed -n 's/^tar: \(.*\): Cannot create symlink to .*/\1/p' "${errors}")
    if grep -v -e ': Cannot create symlink to ' -e 'Exiting with failure status' "${errors}" >&2 \
      || [ -z "${links}" ]; then
      rm -f "${errors}"
      haze_die "could not unpack ${file}"
    fi
    haze_info "making $(printf '%s\n' "${links}" | wc -l) symlinks whose targets came later"
    printf '%s\n' "${links}" > "${errors}"
    decompress "${file}" | tar -C "${HAZE_BUILD_DIR}" -xf - -T "${errors}"
  fi
  rm -f "${errors}" "${file}"
  haze_info "done in $(haze_elapsed "${started}")"
}

# "sha256  path" for each patch in the series, in order.
patch_manifest() {
  local p
  while IFS= read -r p; do
    case "${p}" in '' | '#'*) continue ;; esac
    printf '%s  %s\n' "$(sha256 < "${HAZE_PATCHES_DIR}/${p}")" "${p}"
  done < "${HAZE_SERIES_FILE}"
}

# The same, as the repo had it at COMMIT.
patch_manifest_at() {
  local commit="$1" p
  git -C "${HAZE_ROOT}" show "${commit}:patches/series" | while IFS= read -r p; do
    case "${p}" in '' | '#'*) continue ;; esac
    printf '%s  %s\n' "$(git -C "${HAZE_ROOT}" show "${commit}:patches/${p}" | sha256)" "${p}"
  done
}

sha256() {
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum | cut -d' ' -f1
  else
    shasum -a 256 | cut -d' ' -f1
  fi
}

stamp_patches() {
  mkdir -p "${HAZE_STAMP_DIR}"
  patch_manifest > "${HAZE_STAMP_DIR}/patches.sha256"
}

# A tree handed on between jobs keeps the patches it was made with. When a
# fix adds patches, the hours already built need not be thrown away: patches
# appended to the series since are applied on top, and ninja rebuilds what
# they touch. Any other change to the series means building from scratch.
# Trees made before the stamp existed name the commit they were made from.
catch_up_patches() {
  local commit="${1:-}" stamp="${HAZE_STAMP_DIR}/patches.sha256" have want n p
  if [ -f "${stamp}" ]; then
    have=$(cat "${stamp}")
  elif [ -n "${commit}" ]; then
    have=$(patch_manifest_at "${commit}")
  else
    haze_die "the tree does not record its patches; pass the commit it was made from"
  fi
  want=$(patch_manifest)
  n=$(printf '%s\n' "${have}" | wc -l)
  if [ "$(printf '%s\n' "${want}" | head -n "${n}")" != "${have}" ]; then
    haze_die "patches changed since this tree was made, not only added; build from scratch"
  fi
  while IFS= read -r p; do
    [ -n "${p}" ] || continue
    p=${p#*  }
    haze_step "applying ${p}"
    patch -p1 --forward --no-backup-if-mismatch --batch -d "${HAZE_SRC_DIR}" \
      < "${HAZE_PATCHES_DIR}/${p}"
  done <<< "$(printf '%s\n' "${want}" | tail -n "+$(( n + 1 ))")"
  mkdir -p "${HAZE_STAMP_DIR}"
  printf '%s\n' "${want}" > "${stamp}"
}

out_dir() {
  case "$1" in
    dev) printf '%s\n' "${HAZE_OUT_DEV}" ;;
    release) printf '%s\n' "${HAZE_OUT_RELEASE}" ;;
    *) haze_die "unknown config: $1" ;;
  esac
}

# Everything ninja produced except what only the build itself reads. A
# component build loads its libraries from the output directory, so the
# layout stays as it is instead of being picked apart file by file.
bundle() {
  local out file="$2"
  out=$(out_dir "$1")
  haze_require_dir "${out}"
  haze_step "bundling ${out##*/} into ${file}"
  # tar writes to stdout: Git Bash's tar reads "D:\a\..." as host "D".
  tar -C "${out}" -czf - \
    --exclude='./obj' --exclude='./gen' --exclude='./*_toolchain' \
    --exclude='./clang_*' --exclude='./host_*' --exclude='./pyproto' \
    --exclude='./initialexe' --exclude='./*.ninja' --exclude='./.ninja_*' \
    --exclude='*.TOC' --exclude='*.lib' --exclude='*.exp' --exclude='*.ilk' \
    --exclude='*.pdb' --exclude='*.rsp' --exclude='*.stamp' \
    --exclude='./toolchain.ninja' --exclude='./build.ninja.d' \
    . > "${file}"
  haze_info "$(haze_disk_usage "${file}")"
}

# The checks steps 5 to 7 ask for, minus what needs a person: the window
# title, the profile folder in the default location (the runner's home is
# thrown away after the job) and a screenshot to look at.
smoke() {
  local out shots="$2"
  out=$(out_dir "$1")
  mkdir -p "${shots}"
  case "$(haze_platform)" in
    linux) smoke_linux "${out}" "${shots}" ;;
    mac) smoke_mac "${out}" "${shots}" ;;
    *) haze_die "the Windows smoke test is scripts/ci_smoke.ps1" ;;
  esac
}

# The browser a smoke test started; stopped on any exit, failed checks too.
SMOKE_PID=''
stop_browser() {
  if [ -n "${SMOKE_PID}" ]; then
    kill -TERM "${SMOKE_PID}" 2>/dev/null || true
    wait "${SMOKE_PID}" 2>/dev/null || true
    SMOKE_PID=''
  fi
}
trap stop_browser EXIT

smoke_linux() {
  local out="$1" shots="$2" failed=0
  haze_step "starting ${out}/chrome"
  "${out}/chrome" --no-first-run about:blank > "${shots}/chrome.log" 2>&1 &
  SMOKE_PID=$!
  sleep 20
  kill -0 "${SMOKE_PID}" || haze_die "Haze exited at start; see chrome.log"
  xwininfo -root -tree > "${shots}/windows.txt"
  import -window root "${shots}/linux.png" || haze_warn "no screenshot"
  # xwininfo prints each window as 0x... "title": ("instance" "class").
  if grep -q '"[^"]*Haze": (' "${shots}/windows.txt"; then
    haze_info "window: $(grep -o '"[^"]*Haze": ([^)]*)' "${shots}/windows.txt" | head -1)"
  else
    haze_error "no window titled Haze"; failed=1
  fi
  stop_browser
  check_profile "${HOME}/.config/haze" "${HOME}/.config/chromium" || failed=1
  return "${failed}"
}

smoke_mac() {
  local out="$1" shots="$2" app failed=0 id
  app="${out}/Haze.app"
  haze_require_dir "${app}"
  id=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "${app}/Contents/Info.plist")
  haze_info "bundle ID: ${id}"
  case "${id}" in
    org.chromium.* | com.google.*) haze_error "bundle ID is still Chromium's"; failed=1 ;;
  esac
  haze_step "starting ${app}"
  "${app}/Contents/MacOS/Haze" --no-first-run about:blank > "${shots}/chrome.log" 2>&1 &
  SMOKE_PID=$!
  sleep 30
  kill -0 "${SMOKE_PID}" || haze_die "Haze exited at start; see chrome.log"
  screencapture -x "${shots}/mac.png" || haze_warn "no screenshot"
  osascript -e 'tell application "System Events" to get name of every process whose background only is false' \
    > "${shots}/processes.txt" 2>&1 || haze_warn "System Events not available; check the screenshot"
  stop_browser
  check_profile "${HOME}/Library/Application Support/Haze" \
    "${HOME}/Library/Application Support/Chromium" || failed=1
  return "${failed}"
}

# check_profile EXPECTED UNWANTED
check_profile() {
  if [ -d "$1" ]; then
    haze_info "profile: $1"
  else
    haze_error "no profile at $1"; return 1
  fi
  if [ -e "$2" ]; then
    haze_error "Haze also wrote $2, which belongs to Chromium"; return 1
  fi
}

main() {
  case "${1:-}" in
    pack) [ "$#" -eq 2 ] || haze_die "usage: scripts/ci.sh pack FILE"; pack "$2" ;;
    unpack) [ "$#" -eq 2 ] || haze_die "usage: scripts/ci.sh unpack FILE"; unpack "$2" ;;
    stamp-patches) stamp_patches ;;
    catch-up-patches) catch_up_patches "${2:-}" ;;
    bundle) [ "$#" -eq 3 ] || haze_die "usage: scripts/ci.sh bundle dev|release FILE"; bundle "$2" "$3" ;;
    smoke) [ "$#" -eq 3 ] || haze_die "usage: scripts/ci.sh smoke dev|release DIR"; smoke "$2" "$3" ;;
    *) haze_die "usage: scripts/ci.sh pack|unpack|stamp-patches|catch-up-patches|bundle|smoke ..." ;;
  esac
}

main "$@"
