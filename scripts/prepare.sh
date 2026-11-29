#!/usr/bin/env bash
# Copyright 2026 The Haze Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file.
#
# Applies ungoogled-chromium to the extracted tree in build/src, then makes it
# a git repo whose first commit is the baseline every Haze patch sits on:
#
#   prune binaries -> ungoogled patches -> domain substitution -> baseline
#
# Haze's own patches are NOT applied here; scripts/patch.sh does that on top of
# the baseline commit.
#
# Idempotent: each stage is guarded by a stamp in build/stamps/, which matters
# because none of ungoogled's utils are idempotent on their own. prune_binaries
# exits 1 when a file it wants to delete is already gone, patches.py fails on
# an already-patched tree, and domain_substitution refuses to run when its
# cache exists. A second run also never touches an existing baseline repo, so
# Haze patch commits survive it.

. "$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)/lib.sh"

HAZE_SCRIPT_NAME="prepare.sh"

main() {
  haze_require_python
  haze_require_cmd git patch
  haze_require_dir "${HAZE_UG_UTILS}"
  haze_assert_version_match
  haze_drop_stale_stamps

  if [ ! -f "${HAZE_SRC_DIR}/chrome/VERSION" ]; then
    haze_die "no Chromium tree at ${HAZE_SRC_DIR}; run scripts/fetch.sh first"
  fi
  haze_assert_src_version

  local version started
  version=$(haze_chromium_version)
  started=$(haze_now)

  haze_step "prepare Chromium ${version} (ungoogled $(haze_ungoogled_tag))"

  prune
  fetch_windows_deps
  apply_ungoogled_patches
  apply_ungoogled_windows_patches
  substitute_domains
  baseline "${version}"

  haze_step "prepare done in $(haze_elapsed "${started}")"
  haze_info "source tree  $(haze_disk_usage "${HAZE_SRC_DIR}")"
  haze_info "next: scripts/build.sh dev"
}

prune() {
  if haze_stamp_done prune; then
    haze_info "binaries already pruned; skipping"
    return 0
  fi
  haze_step "pruning bundled binaries"
  # Besides the pruning list, prune_binaries.py deletes "contingent" test and
  # tool directories except for a list of files the build still needs. It
  # matches that list against str() of a relative path, which has
  # backslashes on Windows, so there it deletes those files too (the build
  # then misses v8/test/torque/test-torque.tq). ungoogled-chromium-windows
  # never prunes the contingent paths; neither does Haze on Windows.
  local contingent=()
  if [ "$(haze_platform)" = win ]; then
    contingent=(--keep-contingent-paths)
  fi
  haze_run "${HAZE_PYTHON}" "${HAZE_UG_UTILS}/prune_binaries.py" \
    ${contingent[@]+"${contingent[@]}"} \
    "${HAZE_SRC_DIR}" \
    "${HAZE_UNGOOGLED_DIR}/pruning.list"
  haze_stamp_mark prune
}

apply_ungoogled_patches() {
  if haze_stamp_done patches; then
    haze_info "ungoogled patches already applied; skipping"
    return 0
  fi
  haze_step "applying ungoogled-chromium patches"
  haze_run "${HAZE_PYTHON}" "${HAZE_UG_UTILS}/patches.py" apply \
    "${HAZE_SRC_DIR}" \
    "${HAZE_UNGOOGLED_DIR}/patches"
  haze_stamp_mark patches
}

# After pruning, so the import libraries it removes can be put back, and
# before the baseline commit, so the baseline is the tree the build uses.
fetch_windows_deps() {
  [ "$(haze_platform)" = win ] || return 0
  if haze_stamp_done windeps; then
    haze_info "Windows dependencies already fetched; skipping"
    return 0
  fi
  haze_step "fetching Windows dependencies from ungoogled-chromium-windows"
  haze_require_file "${HAZE_UNGOOGLED_WIN_DOWNLOADS}"
  local components=() name
  while IFS= read -r name; do
    case "${name}" in '' | '#'*) continue ;; esac
    components+=("${name}")
  done < "${HAZE_UNGOOGLED_WIN_DOWNLOADS}"
  local ini="${HAZE_UNGOOGLED_WIN_DIR}/downloads.ini"
  # The archives are zips, which downloads.py unpacks with 7-Zip. It is run
  # by a native Python, so it needs the Windows form of the path.
  local sevenzip='_use_registry'
  if command -v 7z >/dev/null 2>&1; then
    sevenzip=$(cygpath -w "$(command -v 7z)")
  fi
  haze_run "${HAZE_PYTHON}" "${HAZE_UG_UTILS}/downloads.py" retrieve \
    -i "${ini}" -c "${HAZE_DOWNLOAD_DIR}" --hide-progress-bar --components "${components[@]}"
  haze_run "${HAZE_PYTHON}" "${HAZE_UG_UTILS}/downloads.py" unpack \
    -i "${ini}" -c "${HAZE_DOWNLOAD_DIR}" --7z-path "${sevenzip}" --components "${components[@]}" -- "${HAZE_SRC_DIR}"

  # Copy the libraries into the crates that declare them, instead of pointing
  # their BUILD.gn files at the windows-rs checkout as upstream's patch does.
  local vendor="${HAZE_SRC_DIR}/third_party/rust/chromium_crates_io/vendor"
  local target
  for target in x86_64_msvc i686_msvc aarch64_msvc; do
    mkdir -p "${vendor}/windows_${target}-v0_52/lib"
    cp "${vendor}/windows-rs-0.52.0/crates/targets/${target}/lib/windows.0.52.0.lib" \
      "${vendor}/windows_${target}-v0_52/lib/"
  done
  rm -rf "${vendor}/windows-rs-0.52.0"
  haze_stamp_mark windeps
}

# Applied with patch(1), as ungoogled's patches.py would, but from Haze's own
# list instead of the submodule's series. See patches/ungoogled-windows.series.
apply_ungoogled_windows_patches() {
  [ "$(haze_platform)" = win ] || return 0
  if haze_stamp_done winpatches; then
    haze_info "ungoogled-chromium-windows patches already applied; skipping"
    return 0
  fi
  haze_step "applying ungoogled-chromium-windows patches"
  haze_require_file "${HAZE_UNGOOGLED_WIN_SERIES}"
  local name
  while IFS= read -r name; do
    case "${name}" in '' | '#'*) continue ;; esac
    haze_require_file "${HAZE_UNGOOGLED_WIN_DIR}/patches/ungoogled-chromium/windows/${name}"
    haze_run patch -p1 --forward --no-backup-if-mismatch -d "${HAZE_SRC_DIR}" \
      -i "${HAZE_UNGOOGLED_WIN_DIR}/patches/ungoogled-chromium/windows/${name}"
  done < "${HAZE_UNGOOGLED_WIN_SERIES}"
  haze_stamp_mark winpatches
}

substitute_domains() {
  if haze_stamp_done domsub; then
    haze_info "domains already substituted; skipping"
    return 0
  fi
  haze_step "substituting domains"
  # The cache holds the pre-substitution originals. domain_substitution.py
  # refuses to run if it already exists, and rebases need it to revert.
  if [ -e "${HAZE_DOMSUB_CACHE}" ]; then
    haze_die "${HAZE_DOMSUB_CACHE} exists but the domsub stamp does not; remove the cache to redo substitution"
  fi
  haze_run "${HAZE_PYTHON}" "${HAZE_UG_UTILS}/domain_substitution.py" apply \
    -r "${HAZE_UNGOOGLED_DIR}/domain_regex.list" \
    -f "${HAZE_UNGOOGLED_DIR}/domain_substitution.list" \
    -c "${HAZE_DOMSUB_CACHE}" \
    "${HAZE_SRC_DIR}"
  haze_stamp_mark domsub
}

# Turn build/src into a git repo whose first commit is the prepared tree. Haze
# patches become commits on top, which is what lets scripts/patch.sh export
# them as a quilt series.
baseline() {
  local version="$1"

  if [ -d "${HAZE_SRC_DIR}/.git" ]; then
    if git -C "${HAZE_SRC_DIR}" rev-parse -q --verify refs/tags/baseline >/dev/null; then
      local head_desc
      head_desc=$(git -C "${HAZE_SRC_DIR}" log --oneline -1)
      haze_info "baseline commit already exists; leaving the repo alone"
      haze_info "  HEAD: ${head_desc}"
      if [ -n "$(git -C "${HAZE_SRC_DIR}" status --porcelain)" ]; then
        haze_info "  tree has uncommitted changes (expected while working on a patch)"
      fi
      return 0
    fi
    haze_die "${HAZE_SRC_DIR} is a git repo without a 'baseline' tag; refusing to touch it"
  fi

  haze_step "committing baseline ${version}"
  haze_run git init --quiet "${HAZE_SRC_DIR}"
  git -C "${HAZE_SRC_DIR}" symbolic-ref HEAD refs/heads/haze

  # A fixed local identity. This repo is never pushed, but the identity ends up
  # in the From: line of every exported patch, so it has to be the same on every
  # machine or scripts/patch.sh export would produce a diff elsewhere.
  git -C "${HAZE_SRC_DIR}" config user.name 'Haze'
  git -C "${HAZE_SRC_DIR}" config user.email 'patches@haze.invalid'
  git -C "${HAZE_SRC_DIR}" config commit.gpgsign false
  # Chromium is ~400k files: keep git from garbage-collecting mid-patch and use
  # the index features that make status on a tree this size bearable.
  git -C "${HAZE_SRC_DIR}" config gc.auto 0
  haze_src_git_settings
  git -C "${HAZE_SRC_DIR}" config core.untrackedCache true
  git -C "${HAZE_SRC_DIR}" config index.version 4

  # --force because Chromium's own .gitignore excludes directories that gclient
  # would normally manage but the tarball really ships. The baseline has to be
  # the whole tree, or exported patches would be measured against a partial one.
  haze_run git -C "${HAZE_SRC_DIR}" add --all --force
  haze_run git -C "${HAZE_SRC_DIR}" commit --quiet \
    -m "baseline ${version}" \
    -m "Chromium ${version} with ungoogled-chromium $(haze_ungoogled_tag) applied: pruning, patches and domain substitution. Haze patches sit on top of this commit."
  git -C "${HAZE_SRC_DIR}" tag baseline
  haze_info "baseline: $(git -C "${HAZE_SRC_DIR}" log --oneline -1)"
  haze_info "tracked files: $(git -C "${HAZE_SRC_DIR}" ls-files | wc -l | tr -d ' ')"
}

main "$@"
