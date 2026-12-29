#!/bin/bash
set -euo pipefail
umask 077
export TMPDIR="${TMPDIR:-/tmp}"
test -w "$TMPDIR"
root=$(dirname "$(realpath "$0")")
OTADIR=$(realpath -e "${OTADIR:?set external signing directory}")
T811M_SIGN_TOOLS=$(realpath -e "${T811M_SIGN_TOOLS:?set Android host tools directory}")
export OTADIR T811M_SIGN_TOOLS
test -f "$OTADIR/release.pk8" && test -f "$OTADIR/release.pem" || exit 1
test -f "$T811M_SIGN_TOOLS/framework/signapk.jar"
export PATH=$T811M_SIGN_TOOLS/bin:/usr/sbin:$PATH
export PYTHONPATH=$root/src:$T811M_SIGN_TOOLS/pb
unset PYTHONOPTIMIZE
export PYTHONDONTWRITEBYTECODE=1
[[ $# == 5 && $1 =~ ^r[0-9][a-z0-9.-]*$ && $3 =~ ^r[0-9][a-z0-9.-]*$ && $1 != "$3" ]]
base=$(realpath -e "$2")
target=$(realpath -e "$4")
out=$(realpath -m "$5")
[[ ! -e "$out" && $out == *.zip ]]
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
cd "$scratch"
mkdir work dist
ln -s "$root/src" src
ln -s "$base" "work/$1"
ln -s "$target" "work/$3"
ln -s "$target" work/release
python3 src/preflight.py "$1" "$3"
python3 src/local.py "$1" "$3"
python3 src/verify.py "$1" "$3"
cp --update=none "dist/T811M-$1-to-$3.zip" "$out"
cmp "dist/T811M-$1-to-$3.zip" "$out"
sha256sum "$out"
