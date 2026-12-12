#!/bin/sh
set -eu
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
"$1" "$dir/session" > "$dir/output"
cat "$dir/output"
grep -Eq '^next=148 requests=[1-9][0-9]* peak_buffered=[1-9][0-9]*$' "$dir/output"
"$1" "$dir/session" | grep -x 'next=148 requests=0 peak_buffered=0'
