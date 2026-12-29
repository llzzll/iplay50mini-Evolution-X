import sys,os,zipfile,hashlib,base64,lzma,struct,subprocess as sp,io
from pathlib import Path as P
import update_metadata_pb2 as u
def h(x):return hashlib.sha256(x).digest()
def b64(x):return base64.b64encode(h(x)).decode()
def verify(key,x,s):
 P('work/test.key').write_bytes(key);P('work/test.sig').write_bytes(s)
 sp.run(['openssl','dgst','-sha256','-verify','work/test.key','-signature','work/test.sig'],input=x,check=True)
src,tag=sys.argv[1:]
assert src.replace('-','').replace('.','').isalnum() and tag.replace('-','').replace('.','').isalnum()
from standard import verify_outer,Metadata,coords
file=P('dist')/('T811M-'+src+'-to-'+tag+'.zip')
verify_outer(file)
with zipfile.ZipFile(file) as z:
 assert z.testzip()==None
 desc=z.read('payload_properties.txt')
 md=Metadata.FromString(z.read('META-INF/com/android/metadata.pb'))
 assert md.type==Metadata.AB and list(md.precondition.device)==['T811M']
 assert not md.wipe and not md.downgrade and md.postcondition.timestamp==int((P('work')/tag/'stamp').read_text())
 p=dict(l.split('=',1) for l in desc.decode().splitlines())
 b=z.read('payload.bin')
assert int(p['FILE_SIZE'])==len(b) and p['FILE_HASH']==b64(b)
magic,ver,n,l=struct.unpack('>4sQQI',b[:24])
assert magic==b'CrAU' and ver==2
meta=b[:24+n];assert p['METADATA_HASH']==b64(meta) and int(p['METADATA_SIZE'])==len(meta)
m=u.DeltaArchiveManifest.FromString(meta[24:])
assert m.partial_update and m.minor_version==7 and m.block_size==4096 and m.dynamic_partition_metadata.snapshot_enabled and not m.dynamic_partition_metadata.vabc_enabled
a=24+n+l;end=a+m.signatures_offset
data=b[a:end]
assert len(b)==end+m.signatures_size
pub=P('src/release.pub').read_bytes()
assert {k:v.strip() for k,v in md.property_files.items()}==coords(file,a)
for raw,portion in [(b[24+n:a],meta),(b[end:],meta+data)]:
 s=u.Signatures.FromString(raw)
 assert len(s.signatures)==1
 verify(pub,portion,s.signatures[0].data)
assert md.precondition.timestamp==int((P('work')/src/'stamp').read_text()) < md.postcondition.timestamp
assert m.max_timestamp==md.postcondition.timestamp
oldsys=P('work')/src/'system.img'
assert [p.partition_name for p in m.partitions]==['system','product','system_ext','boot']
group,=m.dynamic_partition_metadata.groups
assert group.name=='main' and group.size==9659482112 and list(group.partition_names)==['system','product','system_ext']
off=0
for part in m.partitions:
 name=part.partition_name
 old=oldsys
 if name!='boot': old=oldsys.parent/(name+'.img')
 assert part.version==('1693366672' if name=='boot' else str(md.postcondition.timestamp))
 dest=P('work')/tag/(name+'.img')
 if name!='boot':
  with old.open('rb') as stream:assert part.old_partition_info.hash==hashlib.file_digest(stream,'sha256').digest()
  assert part.old_partition_info.size==old.stat().st_size
 else:assert not part.HasField('old_partition_info')
 g=hashlib.sha256();pos=0
 with old.open('rb') as f,dest.open('rb') as out:
  for op in part.operations:
   assert len(op.dst_extents)==1 and op.dst_extents[0].start_block==pos//4096
   n=op.dst_extents[0].num_blocks*4096
   if op.type==op.SOURCE_COPY:
    assert name in ['system','product','system_ext'] and op.dst_extents==op.src_extents
    f.seek(pos);x=f.read(n);assert h(x)==op.src_sha256_hash
   elif op.type==op.ZERO:x=bytes(n)
   else:
    assert op.type in [op.REPLACE_XZ,op.REPLACE] and off==op.data_offset
    x=data[off:off+op.data_length];off+=len(x);assert h(x)==op.data_sha256_hash
    if op.type==op.REPLACE_XZ:x=lzma.decompress(x)
   assert n==len(x) and out.read(n)==x
   pos+=n;g.update(x)
  assert pos==part.new_partition_info.size==dest.stat().st_size and part.new_partition_info.hash==g.digest()
 print('PASS reconstructed',name,pos,g.hexdigest())
assert off==len(data)
