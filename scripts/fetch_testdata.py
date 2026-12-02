#!/usr/bin/env python3
# Copyright 2026 The Haze Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file.
"""Puts the test data haze_browser_tests needs into build/src.

  python3 -I scripts/fetch_testdata.py NINJA OUT_DIR TARGET [TARGET ...]

ungoogled-chromium builds from Chromium's "lite" source tarball, which leaves
out chrome/test/data. Chromium's test support code builds from a part of it,
so this asks check_sources.py what the targets are missing, downloads
chromium-<version>-testdata.tar.xz, checks it against the sha256 Chromium
publishes next to it and extracts exactly those files. Nothing happens when
nothing under chrome/test/data is missing.

The tarball is kept in build/download_cache. The downloaded archive is
untrusted: only regular files with the listed names are taken from it.

The WebUI tests get built but never run: test support only needs their
resource bundle. ungoogled removes UI some of them use (the Web Store link,
update status, sync), so they no longer type-check. Their shared tsconfig
bases get "noCheck": the TypeScript is emitted as it is, unchecked.
"""

import hashlib
import json
import pathlib
import re
import subprocess
import sys
import tarfile
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC_DIR = ROOT / 'build' / 'src'
CACHE_DIR = ROOT / 'build' / 'download_cache'
BASE_URL = 'https://commondatastorage.googleapis.com/chromium-browser-official'
# Only test data comes from this tarball; any other missing file is a real
# gap that check_sources.py reports afterwards.
TEST_DATA = 'chrome/test/data/'
USER_AGENT = 'Haze-build-testdata'


def die(message):
  sys.exit(f'fetch_testdata.py: {message}')


def missing_sources(ninja, out_dir, targets):
  result = subprocess.run(
      [sys.executable, '-I', str(ROOT / 'scripts' / 'check_sources.py'),
       ninja, out_dir, *targets],
      cwd=SRC_DIR, capture_output=True, text=True)
  return re.findall(r'^missing source: (.+)$', result.stderr, re.MULTILINE)


def fetch(url):
  request = urllib.request.Request(url, headers={'User-Agent': USER_AGENT})
  return urllib.request.urlopen(request, timeout=120)


def expected_sha256(name):
  with fetch(f'{BASE_URL}/{name}.hashes') as response:
    hashes = response.read().decode()
  match = re.search(rf'^sha256\s+([0-9a-f]{{64}})\s+{re.escape(name)}$',
                    hashes, re.MULTILINE)
  if not match:
    die(f'no sha256 for {name} in its .hashes file')
  return match.group(1)


def sha256_of(path):
  digest = hashlib.sha256()
  with path.open('rb') as file:
    for block in iter(lambda: file.read(1 << 20), b''):
      digest.update(block)
  return digest.hexdigest()


def download(name):
  path = CACHE_DIR / name
  want = expected_sha256(name)
  if path.is_file() and sha256_of(path) == want:
    return path
  CACHE_DIR.mkdir(parents=True, exist_ok=True)
  tmp = path.with_suffix('.part')
  print(f'  downloading {name}')
  with fetch(f'{BASE_URL}/{name}') as response, tmp.open('wb') as file:
    for block in iter(lambda: response.read(1 << 20), b''):
      file.write(block)
  if sha256_of(tmp) != want:
    tmp.unlink()
    die(f'{name} does not match its published sha256')
  tmp.replace(path)
  return path


# The tsconfig files every WebUI test library extends.
UNCHECKED_TSCONFIGS = (
    'chrome/test/data/webui/tsconfig_base.json',
    'chrome/test/data/webui/tsconfig_base_lit.json',
)


def skip_type_checks():
  for name in UNCHECKED_TSCONFIGS:
    path = SRC_DIR / name
    if not path.is_file():
      continue
    config = json.loads(path.read_text())
    if config.setdefault('compilerOptions', {}).get('noCheck') is True:
      continue
    config['compilerOptions']['noCheck'] = True
    path.write_text(json.dumps(config, indent=2) + '\n')


def main(argv):
  if len(argv) < 3:
    sys.exit(__doc__)
  ninja, out_dir, targets = argv[0], argv[1], argv[2:]
  wanted = {path for path in missing_sources(ninja, out_dir, targets)
            if path.startswith(TEST_DATA)}
  if not wanted:
    skip_type_checks()
    return 0

  version = (ROOT / 'chromium_version.txt').read_text().strip()
  name = f'chromium-{version}-testdata.tar.xz'
  archive = download(name)
  prefix = f'chromium-{version}/'
  print(f'  extracting {len(wanted)} files from {name}')
  found = set()
  with tarfile.open(archive, mode='r|xz') as tar:
    for member in tar:
      if not member.isfile() or not member.name.startswith(prefix):
        continue
      path = member.name[len(prefix):]
      if path not in wanted:
        continue
      member.name = path
      # The 'data' filter refuses absolute paths, links out of the tree and
      # special files on top of the name check above.
      tar.extract(member, SRC_DIR, filter='data')
      found.add(path)
  if wanted - found:
    print(f'fetch_testdata.py: {len(wanted - found)} file(s) are not in '
          f'{name}', file=sys.stderr)
    for path in sorted(wanted - found)[:20]:
      print(f'  {path}', file=sys.stderr)
    return 1
  skip_type_checks()
  return 0


if __name__ == '__main__':
  sys.exit(main(sys.argv[1:]))
