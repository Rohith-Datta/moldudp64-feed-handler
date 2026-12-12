#!/bin/sh
set -eu

temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
demo=$1

status=0
"$demo" crash "$temp/crash.log" >"$temp/crash.out" || status=$?
test "$status" -eq 42

"$demo" resume "$temp/crash.log" >"$temp/resume.out"
expected='Next sequence: 102
Removed partial tail: yes
Committed 102
Committed 103'
test "$(cat "$temp/resume.out")" = "$expected"

"$demo" resume "$temp/crash.log" >"$temp/reopen.out"
expected='Next sequence: 104
Removed partial tail: no'
test "$(cat "$temp/reopen.out")" = "$expected"

# A complete record with a bad checksum has a different failure policy.
cp "$temp/crash.log" "$temp/corrupt.log"
python3 - "$temp/corrupt.log" <<'PYCRC'
from pathlib import Path
import sys
path = Path(sys.argv[1])
wire = bytearray(path.read_bytes())
wire[-1] ^= 1
path.write_bytes(wire)
PYCRC
status=0
"$demo" resume "$temp/corrupt.log" >"$temp/corrupt.out" 2>"$temp/corrupt.err" || status=$?
test "$status" -eq 1
grep -qx 'journal checksum mismatch' "$temp/corrupt.err"
printf '%s\n' 'Journal crash, resume, and corruption cases passed'
