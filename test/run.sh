#!/usr/bin/env bash
set -euo pipefail

# usage: run.sh [soc_logic | test_soc_logic]

cd "$(dirname "${BASH_SOURCE[0]}")/.."

filter="${1:-}"

CXX="${CXX:-g++}"
OUT_DIR="$(mktemp -d)"
trap 'rm -rf "$OUT_DIR"' EXIT

status=0
matched=0

for test_src in test/test_*.cpp; do
  name="$(basename "$test_src" .cpp)"

  if [[ -n "$filter" && "$filter" != "$name" && "$filter" != "${name#test_}" ]]; then
    continue
  fi
  matched=$((matched + 1))

  bin="$OUT_DIR/$name"
  "$CXX" -std=c++17 -Wall -Wextra -DT4_DEFAULTS -Itest/fakes "$test_src" -o "$bin"
  echo "== $name =="
  if ! "$bin"; then
    status=1
  fi
done

if [[ -n "$filter" && $matched -eq 0 ]]; then
  echo "no test matched '$filter'" >&2
  exit 1
fi

exit $status
