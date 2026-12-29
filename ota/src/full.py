import os,sys,hashlib,base64,lzma,struct,subprocess as sp,zipfile,collections,concurrent.futures as cf
from pathlib import Path as P
import update_metadata_pb2 as u
from standard import standard
targetdir=P('work')/sys.argv[1]
stamp=int((targetdir/'stamp').read_text())
out=P('dist')/('T811M-full-'+sys.argv[1]+'.zip')
assert not out.exists() and __debug__
key=P(os.environ['OTADIR'])/'release.pem'
assert sp.check_output(['openssl','pkey','-in',key,'-pubout'])==P('src/release.pub').read_bytes()
def H(x):return hashlib.sha256(x).digest()
def b64(x):return base64.b64encode(H(x)).decode()
def sig(*paths):
 with sp.Popen(['openssl','dgst','-sha256','-sign',key],stdin=sp.PIPE,stdout=sp.PIPE) as signer:
  for p in paths:
   with p.open('rb') as f:
    while x:=f.read(1<<22):signer.stdin.write(x)
  raw=signer.communicate()[0];assert not signer.returncode and len(raw)==512
 s=u.Signatures();s.signatures.add(data=raw,unpadded_signature_size=512);return s.SerializeToString()
names='system product system_ext vendor vendor_dlkm odm_dlkm boot'.split()
versions=dict(system=str(stamp),product=str(stamp),system_ext=str(stamp),vendor='1698895640',vendor_dlkm='1772423807',odm_dlkm='1772423807',boot='1693366672')
manifest=u.DeltaArchiveManifest(block_size=4096,minor_version=7,partial_update=True,max_timestamp=stamp,security_patch_level='2026-12-01')
dm=manifest.dynamic_partition_metadata;dm.snapshot_enabled=True;dm.vabc_enabled=False
dm.groups.add(name='main',size=9659482112).partition_names.extend(names[:-1])
op=u.InstallOperation
data=P('work/data');meta=P('work/meta')
with data.open('wb') as dst,cf.ThreadPoolExecutor(10) as pool:
 for name in names:
  p=manifest.partitions.add(partition_name=name,version=versions[name])
  img=targetdir/(name+'.img')
  assert img.stat().st_size%4096==0
  pos=0;h=hashlib.sha256();jobs=collections.deque()
  def write():
   a,x,job=jobs.popleft()
   if job:
    b=job.result()
    if len(b)>=len(x):a.type=op.REPLACE;b=x
    a.data_offset=dst.tell();a.data_length=len(b);a.data_sha256_hash=H(b);dst.write(b)
  def queue(x):
   global pos
   a=p.operations.add(type=op.ZERO if zero else op.REPLACE_XZ)
   a.dst_extents.add(start_block=pos//4096,num_blocks=len(x)//4096)
   pos+=len(x)
   jobs.append((a,x,None if zero else pool.submit(lzma.compress,x,check=lzma.CHECK_CRC32,preset=1)))
   if len(jobs)>35:write()
  with img.open('rb') as f:
   buf=bytearray();zero=False;z=bytes(4096)
   while x:=f.read(4096):
    h.update(x)
    if buf and ((x==z)!=zero or len(buf)==1<<20):queue(bytes(buf));buf.clear()
    zero=x==z;buf.extend(x)
   if buf:queue(bytes(buf))
  while jobs:write()
  assert pos==img.stat().st_size
  p.new_partition_info.hash=h.digest();p.new_partition_info.size=pos
  print(name,pos,h.hexdigest(),dst.tell(),flush=True)
manifest.signatures_offset=data.stat().st_size
n=len(sig());manifest.signatures_size=n
m=manifest.SerializeToString()
meta.write_bytes(struct.pack('>4sQQI',b'CrAU',2,len(m),n)+m)
s1=sig(meta);s2=sig(meta,data);assert len(s1)==len(s2)==n
payload=meta.read_bytes()+s1+data.read_bytes()+s2
values=dict(FILE_SIZE=str(len(payload)),FILE_HASH=b64(payload),METADATA_SIZE=str(meta.stat().st_size),METADATA_HASH=b64(meta.read_bytes()))
standard(out,payload,values,stamp,0)
print('PASS',out,out.stat().st_size,flush=True)
