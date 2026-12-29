#!/bin/bash
set -euo pipefail
umask 077
[[ $# == 5 && $1 =~ ^r[0-9][a-z0-9.-]*$ && $3 =~ ^r[0-9][a-z0-9.-]*$ && $1 != "$3" ]]
root=$(dirname "$(realpath "$0")")
base=$(realpath -e "$2")
raw=$(realpath -e "$4")
zip=$(realpath -e "$5")
export T811M_SIGN_TOOLS=/dev/null OTADIR=/dev/null
export PYTHONPATH="$root/src${PYTHONPATH:+:$PYTHONPATH}"
unset PYTHONOPTIMIZE
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
cd "$scratch"
mkdir work dist
ln -s "$root/src" src
ln -s "$base" "work/$1"
ln -s "$raw" "work/$3"
ln -s "$zip" "dist/T811M-$1-to-$3.zip"
python3 -B src/verify.py "$1" "$3"
