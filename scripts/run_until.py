# Copyright 2026 The Haze Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file.
"""Runs a command until a deadline, then interrupts it so it can resume later.

  python3 -I scripts/run_until.py DEADLINE -- COMMAND [ARG ...]

DEADLINE is a Unix time. The CI builds Chromium over several jobs, each with a
time limit, and ninja picks up where it stopped as long as it was interrupted
the way a user would interrupt it: with Ctrl-C, which it answers by stopping
its compilers, keeping finished outputs and writing .ninja_log and
.ninja_deps. Killing it instead would leave half-written outputs and lose
those logs.

Exits with the command's status, or 75 (EX_TEMPFAIL) when the deadline cut it
short.
"""

import os
import signal
import subprocess
import sys
import time

EXIT_DEADLINE = 75
# How long ninja gets to stop its compilers and write its logs.
GRACE_SECONDS = 300


def main(argv):
    if len(argv) < 3 or argv[1] != '--':
        sys.exit(__doc__)
    deadline = int(argv[0])
    command = argv[2:]

    if os.name == 'nt':
        # Ctrl-Break is the only console event that can be sent to one process
        # group, and that needs a group of its own. ninja handles it like Ctrl-C.
        proc = subprocess.Popen(
            command, creationflags=subprocess.CREATE_NEW_PROCESS_GROUP)
        interrupt = signal.CTRL_BREAK_EVENT
    else:
        proc = subprocess.Popen(command)
        interrupt = signal.SIGINT

    try:
        return proc.wait(timeout=max(0, deadline - time.time()))
    except subprocess.TimeoutExpired:
        pass

    print(f'run_until.py: deadline reached, interrupting {command[0]}',
          file=sys.stderr, flush=True)
    proc.send_signal(interrupt)
    try:
        proc.wait(timeout=GRACE_SECONDS)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait()
    return EXIT_DEADLINE


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
