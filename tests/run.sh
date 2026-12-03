#!/bin/sh
# Host tests for endless-edit (quiet: prints failures and "ok"). Scratch binaries go to $TMPDIR, not the repo.
# Optional filter: tests/run.sh seq | screen | store
set -e
here=$(cd "$(dirname "$0")" && pwd)
for t in seq screen store; do
    case "${1:-$t}" in "$t") ;; *) continue ;; esac
    bin=$(mktemp "${TMPDIR:-/tmp}/ee_test.XXXXXX")
    c++ -std=c++11 -Wall -Werror -o "$bin" "$here/test_$t.cpp"
    echo "$t: $("$bin")"
    rm -f "$bin"
done
