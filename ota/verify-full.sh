#!/bin/bash
# Verify an existing signed full ZIP without access to private keys.
set -euo pipefail
umask 077
[[ $# == 3 && $1 =~ ^r[0-9][a-z0-9.-]*$ ]]
root=$(dirname "$(realpath "$0")")
raw=$(realpath -e "$2")
zip=$(realpath -e "$3")
export T811M_SIGN_TOOLS=/dev/null OTADIR=/dev/null
export PYTHONPATH="$root/src${PYTHONPATH:+:$PYTHONPATH}"
unset PYTHONOPTIMIZE
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
cd "$scratch"
mkdir work dist
ln -s "$root/src" src
ln -s "$raw" "work/$1"
ln -s "$zip" "dist/T811M-full-$1.zip"
python3 -B src/fullverify.py full "$1"
