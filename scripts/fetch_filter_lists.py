#!/usr/bin/env python3
# Copyright 2026 The Haze Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file.
"""Downloads the filter lists Haze bundles, for the build to pack.

The lists are named in overlay/third_party/filter_lists/lists.json and land in
build/src/third_party/haze_filter_lists/, which git ignores. A list already
there is kept, so a build tree keeps one snapshot until this runs with
--update. manifest.json records where and when each file came from.

  scripts/fetch_filter_lists.py            fetch the lists that are missing
  scripts/fetch_filter_lists.py --update   fetch all of them again
"""

import argparse
import datetime
import hashlib
import json
import pathlib
import re
import sys
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent
LISTS_DIR = ROOT / 'overlay' / 'third_party' / 'filter_lists'
OUT_DIR = ROOT / 'build' / 'src' / 'third_party' / 'haze_filter_lists'
# Every list is well over this; anything smaller is an error page or a cut-off
# download, and an empty list would quietly turn blocking off.
MIN_BYTES = 10_000
# No user data goes out: a fixed client name, nothing else.
USER_AGENT = 'Haze-build-filter-lists'


def die(message):
  sys.exit(f'fetch_filter_lists.py: {message}')


def configured_lists():
  lists = json.loads((LISTS_DIR / 'lists.json').read_text())['lists']
  grd = (LISTS_DIR / 'filter_lists.grd').read_text()
  packed = set(re.findall(r'haze_filter_lists/([^"]+)"', grd))
  named = {entry['file'] for entry in lists}
  if packed != named:
    die(f'lists.json and filter_lists.grd disagree: {sorted(packed ^ named)}')
  return lists


def looks_like_a_list(data):
  text = data.decode('utf-8', errors='replace')
  first = next((line for line in text.splitlines() if line.strip()), '')
  return first.startswith(('[Adblock', '!'))


def fetch(url):
  request = urllib.request.Request(url, headers={'User-Agent': USER_AGENT})
  with urllib.request.urlopen(request, timeout=60) as response:
    return response.read()


def main():
  parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
  parser.add_argument('--update', action='store_true',
                      help='download every list again')
  args = parser.parse_args()

  lists = configured_lists()
  OUT_DIR.mkdir(parents=True, exist_ok=True)
  manifest_path = OUT_DIR / 'manifest.json'
  manifest = (json.loads(manifest_path.read_text())
              if manifest_path.is_file() else {})

  for entry in lists:
    path = OUT_DIR / entry['file']
    if path.is_file() and not args.update:
      continue
    data = fetch(entry['url'])
    if len(data) < MIN_BYTES or not looks_like_a_list(data):
      die(f'{entry["url"]} did not return a filter list ({len(data)} bytes)')
    tmp = path.with_suffix('.tmp')
    tmp.write_bytes(data)
    tmp.replace(path)
    manifest[entry['file']] = {
        'url': entry['url'],
        'fetched': datetime.datetime.now(datetime.timezone.utc)
                   .strftime('%Y-%m-%dT%H:%M:%SZ'),
        'bytes': len(data),
        'sha256': hashlib.sha256(data).hexdigest(),
    }
    print(f'  fetched {entry["file"]} ({len(data)} bytes)')

  manifest_path.write_text(json.dumps(manifest, indent=2, sort_keys=True) +
                           '\n')
  missing = [e['file'] for e in lists if not (OUT_DIR / e['file']).is_file()]
  if missing:
    die(f'missing after fetching: {missing}')


if __name__ == '__main__':
  main()
