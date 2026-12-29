"""Limit this partial payload builder to the T811M r20 branch."""
from pathlib import Path as P
import subprocess as sp, sys, os,hashlib
def read(img,name):
 return sp.check_output(['debugfs','-R','cat '+name,img],stderr=sp.DEVNULL)
def check(img,n):
 assert img.stat().st_size==n,img
 sp.run(['avbtool','verify_image','--image',img],check=True)
def props(img,path):
 return dict(x.split('=',1) for x in read(img,path).decode().splitlines() if x.startswith('ro.') and '=' in x)
def validate(tag):
 d=P('work')/tag
 stamp=int((d/'stamp').read_text())
 assert 1797897294<stamp<2147483647
 for part,size in [('system',1062113280),('product',1352757248)]:
  img=d/(part+'.img')
  check(img,size)
  a=props(img,'/system/build.prop' if part=='system' else '/etc/build.prop')
  assert a['ro.build.date.utc']==a['ro.'+part+'.build.date.utc']==str(stamp)
  assert a['ro.build.fingerprint']=='Alldocube/lineage_T811M/T811M:17/CP2A.260605.016/eng.androi:user/test-keys'
  assert a['ro.build.version.incremental']=='1797897294'
  assert a['ro.build.version.sdk']=='37' and a['ro.build.version.security_patch']=='2026-12-01'
  if part=='system':
   assert a['ro.build.t811m.release']==tag
   assert hashlib.sha256(read(img,'/system/etc/security/otacerts.zip')).hexdigest()=='afffb59b320c55637ad244ac5f04440f534822f4b2dbe4dc9fa19181fa8efb30'
   assert hashlib.sha256(read(img,'/system/bin/update_engine')).hexdigest()=='bafab063bdf156b8456265ed4ed7922b35718dbfd882789fb34b3f1d8677d50c'
  else:assert a['ro.evolution.display.version'].endswith('-'+tag)
 ext=d/'system_ext.img'
 check(ext,1006153728)
 version=int(props(ext,'/etc/build.prop')['ro.system_ext.build.date.utc'])
 digest=hashlib.sha256(read(ext,'/priv-app/Updater/Updater.apk')).hexdigest()
 if tag=='r29':
  assert version==1797897294 and digest=='abf8272dc1a4539093ed29a245d9204aecdb6d79e8c98e4a19098975cf413a59'
 else:
  assert version==stamp and digest=='0ad505d0ffbb9f6230996b1c02b095c781ed6744cf74ab721b8d014f0bbea68b'
 return stamp
assert __debug__
assert validate(sys.argv[1])<validate(sys.argv[2])
check(P('work/release/boot.img'),67108864)
assert sp.check_output(['openssl','x509','-in','src/security/t811m.x509.pem','-noout','-pubkey'])==P('src/release.pub').read_bytes()
assert '4096 bit' in sp.check_output(['openssl','pkey','-pubin','-in','src/release.pub','-text','-noout']).decode()
