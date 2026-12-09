#!/bin/bash
# usage: cmp.sh prog clip...
set -euo pipefail

if [ "$#" -lt 2 ]; then
    echo "usage: $0 prog clip..." >&2
    exit 2
fi

prog=$1
shift
repo_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
tmpdir=$(mktemp -d)
trap 'rm -rf "$tmpdir"' EXIT

for f in "$@"; do
    if [[ "$f" == *.ivf ]]; then
        clip=$f
    else
        clip="$repo_root/clips/$f.ivf"
    fi

    if [[ ! -f "$clip" ]]; then
        echo "clip not found: $clip" >&2
        exit 2
    fi

    "$prog" "$clip" >"$tmpdir/mine.txt" 2>&1
    ffmpeg -v error -i "$clip" -f framemd5 - 2>/dev/null |
        grep -v '^#' |
        awk -F', ' '{print NR-1" "$6}' >"$tmpdir/ff.txt"
    if cmp -s "$tmpdir/mine.txt" "$tmpdir/ff.txt"; then
        echo "MATCH ${f%.ivf}"
    else
        echo "DIFF  ${f%.ivf}"
        paste -d'|' "$tmpdir/mine.txt" "$tmpdir/ff.txt" | head -2
    fi
done
