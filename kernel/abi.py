import collections,sys,os,hashlib,re,subprocess as sp
from pathlib import Path as P
assert __debug__
k=P(__file__).resolve().parent
root=P(sys.argv[1])
exp={}
for line in (k/'gki/vmlinux.symvers').read_text().splitlines():
 crc,sym,owner,*_=line.split()
 if owner=='vmlinux':exp[sym]=(int(crc,16),owner)
order=re.findall(r'^"/six/(.+?\.ko)",',(k/'boot-init/order.h').read_text(),re.M)+['zsmalloc.ko','zram.ko','t811m_ddr.ko','mtk_dvfsrc_start.ko']
assert len(order)==len(set(order))==184 and set(order)=={p.name for p in root.glob('*.ko')}
def syms(flag,f):
 if flag=="--show-exports" and b"__ksymtab" not in sp.check_output(["readelf","-SW",str(f)]):return
 for row in sp.check_output(['modprobe',flag,str(f)],text=True).splitlines():
  a,b=row.split()[:2]
  yield b,int(a,16)
def mod(f,field):
 return sp.check_output(['modinfo','-F',field,str(f)],text=True).strip()
ver=collections.Counter()
bad=[]
total=0
for n in order:
 f=root/n
 ver[mod(f,'vermagic')]+=1
 for name,crc in syms('--show-modversions',f):
  total+=1
  if name not in exp or exp[name][0]!=crc:bad.append((n,name,hex(crc),exp.get(name)))
 for name,crc in syms('--show-exports',f):
  exp[name]=(crc,n)
print('modules',len(order),'symbol imports',total,'mismatches',len(bad))
print('vermagic',dict(ver))
for row in bad[:7]:print(row)
assert not bad
