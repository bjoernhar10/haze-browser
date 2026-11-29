# Copyright 2026 The Haze Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file.
"""Lists every source file the build needs that is not in the tree.

  python3 -I scripts/check_sources.py NINJA OUT_DIR TARGET [TARGET ...]

The source tarball leaves out some platform-only DEPS, and ungoogled's
pruning deletes prebuilt files. ninja only names the first missing file it
runs into, which on a hosted runner costs half an hour per file, so this asks
ninja for all inputs of the targets and checks the ones in the source tree
(the ones outside the output directory) up front. Exits 1 if any is missing.
"""

import os
import subprocess
import sys


def main(argv):
    if len(argv) < 3:
        sys.exit(__doc__)
    ninja, out_dir, targets = argv[0], argv[1], argv[2:]
    listing = subprocess.run(
        [ninja, '-C', out_dir, '-t', 'inputs', *targets],
        check=True, capture_output=True, text=True).stdout
    missing = sorted({
        path for path in listing.splitlines()
        if path.startswith('../../')
        and not os.path.exists(os.path.join(out_dir, path))
    })
    for path in missing:
        print(f'missing source: {path[len("../../"):]}', file=sys.stderr)
    if missing:
        print(f'check_sources.py: {len(missing)} source file(s) missing',
              file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
