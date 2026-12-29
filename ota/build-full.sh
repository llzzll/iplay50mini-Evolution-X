#!/bin/bash
# Build a T811M system ZIP, preserving the existing matched firmware and boot chain.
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
[[ $# == 3 && $1 =~ ^r[0-9][a-z0-9.-]*$ ]]
target=$(realpath -e "$2")
out=$(realpath -m "$3")
[[ ! -e "$out" && $out == *.zip ]]
(cd "$target";grep -E '  (vendor|vendor_dlkm|odm_dlkm|boot)\.img$' "$root/records/target.sha256" |sha256sum --strict -c -)
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
cd "$scratch";mkdir work dist
ln -s "$root/src" src
ln -s "$target" "work/$1"
ln -s "$target" work/release
python3 src/checkfull.py "$1"
python3 src/full.py "$1"
python3 src/fullverify.py full "$1"
cp --update=none "dist/T811M-full-$1.zip" "$out"
cmp "dist/T811M-full-$1.zip" "$out"
sha256sum "$out"
