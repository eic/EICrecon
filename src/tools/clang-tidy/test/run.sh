#!/bin/bash
# SPDX-License-Identifier: LGPL-3.0-or-later
# Usage: run.sh <clang-tidy> <path to libEICreconTidy.so> [compiler flags]
# 1. Compares the diagnosed lines of unit_consistency.cc with its "// warn" markers.
# 2. Applies all fixes to a copy of unit_fixes.cc and compares it with unit_fixes.expected.cc.
set -euo pipefail
tidy=$1
plugin=$2
shift 2
dir=$(cd "$(dirname "$0")" && pwd)
expected=$(grep -n '// warn$' "$dir/unit_consistency.cc" | cut -d: -f1 | sort -un)
output=$("$tidy" -load "$plugin" -checks='-*,eicrecon-unit-consistency' --config='' \
  "$dir/unit_consistency.cc" -- -std=c++20 "$@" 2>&1 || true)
if echo "$output" | grep -q ' error: '; then
  echo "FAIL: compilation errors"
  echo "$output"
  exit 1
fi
actual=$(echo "$output" |
  grep -E 'unit_consistency\.cc:[0-9]+:[0-9]+: warning: .*\[eicrecon-unit-consistency\]' |
  sed -E 's/.*unit_consistency\.cc:([0-9]+):.*/\1/' | sort -un)
if [ "$expected" = "$actual" ]; then
  echo "PASS diagnostics ($(echo "$expected" | wc -l) diagnosed lines)"
else
  echo "FAIL: expected (<) and diagnosed (>) lines differ"
  diff <(echo "$expected") <(echo "$actual") || true
  echo "$output"
  exit 1
fi

# fixes: whitespace and the leading comment are not compared (the files are formatted separately)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp "$dir/unit_fixes.cc" "$tmp/unit_fixes.cc"
"$tidy" -load "$plugin" -checks='-*,eicrecon-unit-consistency' \
  --config='{CheckOptions: {eicrecon-unit-consistency.FixValueChanging: true}}' \
  -fix "$tmp/unit_fixes.cc" -- -std=c++20 "$@" > "$tmp/log" 2>&1 || true
normalize() { grep -v '^//' "$1" | tr -d ' \n'; }
if [ "$(normalize "$tmp/unit_fixes.cc")" = "$(normalize "$dir/unit_fixes.expected.cc")" ]; then
  echo "PASS fixes"
else
  echo "FAIL: fixed file differs from unit_fixes.expected.cc"
  diff -w "$dir/unit_fixes.expected.cc" "$tmp/unit_fixes.cc" || true
  cat "$tmp/log"
  exit 1
fi
