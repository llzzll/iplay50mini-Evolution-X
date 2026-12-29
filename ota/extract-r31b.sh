#!/bin/bash
set -euo pipefail
umask 077
export TMPDIR="${TMPDIR:-/tmp}"
test -w "$TMPDIR"
root=$(dirname "$(realpath "$0")")
[[ $# == 2 ]]
input=$(realpath -e "$1")
out=$(realpath -m "$2")
mkdir "$out"
cd "$input"
sha256sum --strict -c "$root/images.sha256"
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
simg2img images/super.img "$scratch/super.raw"
unset PYTHONOPTIMIZE
PYTHONPATH=$root/src python3 -B - "$scratch/super.raw" "$out" "$root" <<'PY'
from map83 import *
dst=Path(sys.argv[2])
with open(sys.argv[1],'rb') as f:
 parts=readmap(f)
 for p in ['system','product','system_ext','vendor','vendor_dlkm','odm_dlkm']:
  off,n=parts[p+'_a'];f.seek(off)
  with open(dst/(p+'.img'),'xb') as g:
   while n:
    b=f.read(min(4<<20,n));assert b;g.write(b);n-=len(b)
shutil.copyfile('images/boot.img',dst/'boot.img')
shutil.copyfile(Path(sys.argv[3])/'records/stamp',dst/'stamp')
PY
(cd "$out";sha256sum --strict -c "$root/records/target.sha256")
