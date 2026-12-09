#!/bin/sh
#
# Regression test: bolding a keyword must stay inside the text column.
#
# TextMain() keeps "column" inside the column width only while it is wrapping
# lines, so with "wrap=off" the counter grows with the length of the line.  The
# keyword bolding loop used to index the page row with it, writing past the end
# of the row buffer: within the page it corrupted the following rows, past the
# page it faulted.  A 40000 character line followed by " if" was enough to take
# the filter down with SIGSEGV.
#
# Usage: sh filter/test-texttopdf-keyword-overflow.sh [path-to-texttopdf]
#

topdf=${1:-./texttopdf}
tmpdir=${TMPDIR:-/tmp}/texttopdf-keyword-$$
mkdir -p "$tmpdir" || exit 1
trap 'rm -rf "$tmpdir"' EXIT

awk 'BEGIN { for (i = 0; i < 40000; i ++) printf "x"; printf " if\n" }' \
    > "$tmpdir/long-line.in" || exit 1

CONTENT_TYPE=application/x-csource "$topdf" 1 u t 1 "prettyprint=on wrap=off" \
    "$tmpdir/long-line.in" > "$tmpdir/out.pdf" 2> "$tmpdir/err.txt"
status=$?

if [ "$status" -ge 128 ]; then
    echo "FAIL: texttopdf died on signal $((status - 128)) while bolding a keyword past the end of the line" >&2
    exit 1
fi

echo "PASS: texttopdf survived a 40000 character line with prettyprint=on wrap=off"
exit 0
