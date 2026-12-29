from pathlib import Path
import shutil,json
templates = {
 't811m_port':('port',['t811m_port.c']),
 't811m_supply':('supply',['t811m_supply.c']),
 't811m_renderfreq':('renderfreq',['t811m_renderfreq.c']),
 't811m_himax':('hx-google',['himax_common.c','himax_ic_HX83102.c','himax_ic_incell_core.c','himax_platform.c']),
 't811m_panel':('panel84',['t811m_panel.c']),
}
dest=Path('kleaf/common/t811m')
dest.mkdir(exist_ok=True)
build=['# SPDX-License-Identifier: GPL-2.0','load("//build/kernel/kleaf:kernel.bzl", "ddk_module", "kernel_module_group")','package(default_visibility = ["//visibility:public"])','']
for name,(sub,files) in templates.items():
 src=Path('board')/sub
 files=files+sorted(str(f.relative_to(src)) for f in src.rglob('*.h'))
 for file in files:
  o=dest/sub/file
  o.parent.mkdir(parents=True,exist_ok=True)
  shutil.copyfile(src/file,o)
 args=dict(name=name,out=name+'.ko',kernel_build='//common/mindone:mindone',
    srcs=[sub+'/'+s for s in files if s.endswith('.c')],hdrs=[sub+'/'+s for s in files if s.endswith('.h')],includes=[sub])
 if sub=='hx-google':
  args['deps']=['//common/mindone/modules:mindone_headers','//common/mindone/modules:mindone_batch_l0_4']
  args['local_defines']=['__HIMAX_MOD__','CONFIG_TOUCHSCREEN_HIMAX_INCELL','CONFIG_TOUCHSCREEN_HIMAX_IC_HX83102','__HIMAX_HX83102_MOD__']
 if sub=='panel84':
  args['deps']=['//common/mindone/modules:mindone_headers','//common/mindone/modules:mindone_batch_l0_5']
 build+=['ddk_module(']+['    '+k+' = '+json.dumps(v)+',' for k,v in args.items() if v]+[')','']
build+=['kernel_module_group(','    name = "tablet_modules",','    srcs = '+json.dumps([':'+name for name in templates])+',',')']
(dest/'BUILD.bazel').write_text('\n'.join(build)+'\n')
