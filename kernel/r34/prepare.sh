#!/usr/bin/env bash
# Stage exactly the tested sources without mutating r31b or the Kleaf checkout.
set -euo pipefail
[[ $# == 1 ]] || { echo "Usage: bash prepare.sh NEW_OUTPUT_DIRECTORY" >&2; exit 2; }
here=$(dirname "$(realpath "$0")")
kernel=$(dirname "$here")
mod="$kernel/kleaf/common/mindone/modules"
dest=$(realpath -m "$1")
mkdir "$dest"
mkdir "$dest/candidate"
cp "$here"/{test.py,gauge-test.py,loop-test.py} "$dest/"
cd "$dest/candidate"
cp "$kernel/board/supply/t811m_supply.c" "$mod/mt6358_battery/mtk_battery.c" \
   "$mod/charger_cooling/charger_cooling.c" .
sha256sum --strict -c "$here/base.sha256"
patch --batch --fuzz=0 -p1 <"$here/r34.patch"
sha256sum --strict -c "$here/source.sha256"
cd "$dest"
python3 -IB test.py
python3 -IB gauge-test.py
python3 -IB loop-test.py
