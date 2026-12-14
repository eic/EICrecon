#!/bin/bash
# SPDX-License-Identifier: LGPL-3.0-or-later
# Usage: run.sh <clang-tidy> <path to libEICreconTidy.so> [compiler flags]
# Compares the diagnosed lines of unit_consistency.cc with its "// warn" markers.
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
  echo "PASS ($(echo "$expected" | wc -l) diagnosed lines)"
else
  echo "FAIL: expected (<) and diagnosed (>) lines differ"
  diff <(echo "$expected") <(echo "$actual") || true
  echo "$output"
  exit 1
fi
