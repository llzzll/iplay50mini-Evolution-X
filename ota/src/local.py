import os,sys,hashlib,base64,lzma,struct,subprocess as sp,zipfile,io,collections
from pathlib import Path as P
import update_metadata_pb2 as u
op=u.InstallOperation
src,tag=sys.argv[1:]
targetdir=P('work')/tag
stamp=int((targetdir/'stamp').read_text())
assert tag.replace('-','').replace('.','').isalnum() and src.replace('-','').replace('.','').isalnum()
base=P('work')/src/'system.img'
boot=P('work/release/boot.img')
secret=P(os.environ['OTADIR'])/'release.pem'
key=secret
target=P('dist')/('T811M-'+src+'-to-'+tag+'.zip')
def H(x):return hashlib.sha256(x).digest()
def b64(x):return base64.b64encode(H(x)).decode()
def sign(k,x):return sp.check_output(['openssl','dgst','-sha256','-sign',str(k)],input=x)
def sig(raw):
 s=u.Signatures()
 s.signatures.add(data=raw,unpadded_signature_size=len(raw))
 return s.SerializeToString()
manifest=u.DeltaArchiveManifest(block_size=4096,minor_version=7,partial_update=True,
    max_timestamp=stamp,security_patch_level='2026-12-01')
dm=manifest.dynamic_partition_metadata
dm.snapshot_enabled=True
dm.vabc_enabled=False
group=dm.groups.add(name='main',size=9659482112)
group.partition_names.append('system')
group.partition_names.append('product')
group.partition_names.append('system_ext')
data=bytearray()
def partition(name,image,old=None):
 p=manifest.partitions.add(partition_name=name,version=str(stamp) if name!='boot' else '1693366672')
 n=image.stat().st_size
 assert n%4096==0
 p.new_partition_info.size=n
 if old:
  p.old_partition_info.size=n
  assert old.stat().st_size==n
 h=hashlib.sha256();h0=hashlib.sha256()
 prev=None;buf=bytearray();pos=0;counts=collections.Counter()
 def flush():
  nonlocal pos
  if not buf:return
  a=p.operations.add(type=prev)
  a.dst_extents.add(start_block=pos//4096,num_blocks=len(buf)//4096)
  counts[prev]+=len(buf)
  if prev==op.SOURCE_COPY:
   a.src_extents.add(start_block=pos//4096,num_blocks=len(buf)//4096)
   a.src_sha256_hash=H(buf)
  elif prev==op.REPLACE_XZ:
   blob=lzma.compress(buf,check=lzma.CHECK_CRC32,preset=1)
   if len(blob)>=len(buf):a.type=op.REPLACE;blob=bytes(buf)
   a.data_offset=len(data);a.data_length=len(blob);a.data_sha256_hash=H(blob)
   data.extend(blob)
  pos+=len(buf);buf.clear()
 zero=bytes(4096)
 with image.open('rb') as f, (old.open('rb') if old else io.BytesIO()) as g:
  for i in range(n//4096):
   x=f.read(4096);y=g.read(4096)
   h.update(x);h0.update(y)
   typ=op.ZERO if x==zero else op.SOURCE_COPY if x==y else op.REPLACE_XZ
   if prev!=typ or len(buf)>=2**20:flush()
   buf.extend(x);prev=typ
  flush()
 assert pos==n
 p.new_partition_info.hash=h.digest()
 if old:p.old_partition_info.hash=h0.digest()
 print(name,h.hexdigest(),len(p.operations),counts,flush=True)
partition('system',targetdir/'system.img',base)
partition('product',targetdir/'product.img',base.parent/'product.img')
partition('system_ext',targetdir/'system_ext.img',base.parent/'system_ext.img')
partition('boot',boot)
manifest.signatures_offset=len(data)
n=len(sig(sign(key,b'size')))
manifest.signatures_size=n
m=manifest.SerializeToString()
meta=struct.pack('>4sQQI',b'CrAU',2,len(m),n)+m
sig1=sig(sign(key,meta));sig2=sig(sign(key,meta+data))
assert len(sig1)==len(sig2)==n
payload=meta+sig1+data+sig2
values=dict(FILE_SIZE=str(len(payload)),FILE_HASH=b64(payload),METADATA_SIZE=str(len(meta)),METADATA_HASH=b64(meta))
assert sp.check_output(['openssl','pkey','-in',secret,'-pubout'])==P('src/release.pub').read_bytes()
from standard import standard
standard(target,payload,values,stamp,int((base.parent/'stamp').read_text()))
print(target,target.stat().st_size,len(meta),H(target.read_bytes()).hex())
