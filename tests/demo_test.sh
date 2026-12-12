#!/bin/sh
set -eu

demo=$1
expected='100 -> ABC
101 -> ABCDEFGHIJKL'
test "$("$demo")" = "$expected"

# Capture stdout separately to catch any update printed before the packet was rejected.
output=$(mktemp)
errors=$(mktemp)
trap 'rm -f "$output" "$errors"' EXIT
status=0
"$demo" --truncated >"$output" 2>"$errors" || status=$?
test "$status" -eq 1
test ! -s "$output"
test "$(cat "$errors")" = 'Rejected packet: update 101 declares 12 bytes, but only 5 remain'
printf '%s\n' 'Both loopback UDP cases passed'
