#!/bin/sh
set -eu
cd "$(dirname "$0")"
if ! xcode-select -p >/dev/null 2>&1; then
    echo 'Run xcode-select --install and retry after installation.' >&2
    exit 1
fi
python3 verify.py
python3 -m unittest -v
python3 build.py
python3 solve.py examples.jsonl -o demo.jsonl
python3 verify.py demo.jsonl --inputs examples.jsonl
