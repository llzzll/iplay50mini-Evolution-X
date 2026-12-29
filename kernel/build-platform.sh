#!/bin/bash
set -eu
cd "$(dirname "$0")"
test -f kleaf/common/t811m_extra/BUILD.bazel
mapfile -t targets < <(python3 - <<'PY'
from pathlib import Path
import re
common=Path("kleaf/common/mindone/modules/BUILD.bazel").read_text().split('name = "mindone_modules",',1)[1].split(']',1)[0]
for label in re.findall(r'":([^"]+)"',common):
 if label not in ('hynitron_touch','mtk_charger_framework','snd_soc_aw87xxx','mtk_vcodec_dec_v1','mtk_vcodec_enc_v1'):
  print('//common/mindone/modules:'+label)
PY
)
test "${#targets[@]}" -ge 50
bash build-ddk.sh "${targets[@]}" //common/t811m:tablet_modules //common/t811m_extra:all
