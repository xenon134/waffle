#!/usr/bin/env python3
"""Checks an strace log for writes outside the test temp root.

Usage:
  strace -f -e trace=file -o /tmp/trace.log ./tests/tst_actions
  tools/check_hermetic.py /tmp/trace.log /tmp/waffle-test-XXXXXX

Only write-type operations count (opens for writing/creating, unlink, rename,
mkdir, chmod, ...). Reads of system files are unavoidable and ignored.
"""

import re
import sys

WRITE_FLAGS = ("O_WRONLY", "O_RDWR", "O_CREAT", "O_TRUNC", "O_APPEND")
WRITE_CALLS = {
    "creat", "unlink", "unlinkat", "rename", "renameat", "renameat2", "mkdir", "mkdirat",
    "rmdir", "chmod", "fchmodat", "truncate", "link", "linkat", "symlink", "symlinkat",
    "utimensat", "utimes", "mknod", "mknodat",
}
ALLOWED_PREFIXES = ("/dev/null", "/dev/zero", "/dev/urandom", "/dev/tty", "/proc/self/")
CALL_RE = re.compile(r"^\d+\s+(\w+)\((.*)\)\s+=\s+")
PATH_RE = re.compile(r'"((?:[^"\\]|\\.)*)"')


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    log_path, temp_root = sys.argv[1], sys.argv[2].rstrip("/")
    violations = []
    checked = 0
    with open(log_path, encoding="utf-8", errors="replace") as log:
        for line in log:
            match = CALL_RE.match(line)
            if not match:
                continue
            call, args = match.group(1), match.group(2)
            if call not in WRITE_CALLS and not (
                call.startswith("open") and any(flag in args for flag in WRITE_FLAGS)
            ):
                continue
            paths = PATH_RE.findall(args)
            if not paths:
                continue
            path = paths[0]
            if not path.startswith("/"):
                continue
            checked += 1
            if path == temp_root or path.startswith(temp_root + "/"):
                continue
            if path.startswith(ALLOWED_PREFIXES):
                continue
            violations.append(f"{call}: {path}")

    print(f"write-type file operations checked: {checked}")
    if violations:
        print(f"OUTSIDE THE TEMP ROOT ({len(violations)}):")
        for violation in violations:
            print("  " + violation)
        return 1
    print("OK: no writes outside the temp root")
    return 0


if __name__ == "__main__":
    sys.exit(main())
