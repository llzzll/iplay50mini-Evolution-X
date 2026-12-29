"""Create and independently check a signed Android OTA ZIP for the original Evolution X Updater."""
from pathlib import Path as P
import ast,io,os,subprocess as sp,zipfile,struct,base64,hashlib
from google.protobuf import descriptor_pool, message_factory
host=P(os.environ["T811M_SIGN_TOOLS"])
py=P(__file__).with_name("ota_metadata_pb2.py")
tree=ast.parse(py.read_text())
raw=next(k.value for k in ast.walk(tree) if isinstance(k,ast.keyword) and k.arg=='serialized_pb')
raw=ast.literal_eval(raw.args[0] if isinstance(raw,ast.Call) else raw)
if isinstance(raw,str):raw=raw.encode('latin1')
schema=descriptor_pool.DescriptorPool().AddSerializedFile(raw)
Metadata=message_factory.GetMessageClass(schema.message_types_by_name['OtaMetadata'])
KEY=P(os.environ['OTADIR'])/'release.pk8'
CERT=P('src/security/t811m.x509.pem')
def signapk(z,dst):
 sp.run(['java','-Djava.library.path='+str(host/'lib64'),'-jar',host/'framework/signapk.jar','-w',CERT,KEY,z,dst],check=True)
def coords(z,meta_len):
 with zipfile.ZipFile(z) as f:
  def get(name):
   obj=f.getinfo(name)
   assert obj.compress_type==0
   f.fp.seek(obj.header_offset+26)
   a,b=struct.unpack('<HH',f.fp.read(4))
   return obj.header_offset+30+a+b,obj.file_size
  entries=['payload.bin','payload_properties.txt','META-INF/com/android/metadata','META-INF/com/android/metadata.pb']
  fields=','.join('%s:%d:%d'%(P(n).name,*get(n)) for n in entries)
  return {'ota-streaming-property-files':fields,'ota-property-files':'payload_metadata.bin:%d:%d,'%(get('payload.bin')[0],meta_len)+fields}
def verify_outer(dst):
 b=dst.read_bytes()
 n,magic,c=struct.unpack('<HHH',b[-6:])
 assert magic==65535 and 6<n<=c and b[-(c+22):-(c+18)]==b'PK\x05\x06'
 P('work/content').write_bytes(b[:-c-2]);P('work/sig.der').write_bytes(b[-n:-6])
 sp.run(['openssl','cms','-verify','-noverify','-binary','-inform','DER','-in','work/sig.der','-content','work/content','-nointern','-certfile',CERT,'-out',os.devnull],check=True)
def standard(dst,payload,values,stamp,old):
 assert stamp>old
 fp='Alldocube/lineage_T811M/T811M:17/CP2A.260605.016/eng.androi:user/test-keys'
 md=Metadata(type=Metadata.AB)
 for info,v in [(md.precondition,old),(md.postcondition,stamp)]:
  info.device.append('T811M');info.build.append(fp);info.timestamp=v
  info.build_incremental='1797897294';info.sdk_level='37';info.security_patch_level='2026-12-01'
 props=''.join(k+'='+values[k]+'\n' for k in ['FILE_HASH','FILE_SIZE','METADATA_HASH','METADATA_SIZE'])
 text={'ota-type':'AB','ota-required-cache':'0','pre-device':'T811M','pre-build':fp,
      'pre-build-incremental':'1797897294','post-build':fp,'post-build-incremental':'1797897294',
      'post-sdk-level':'37','post-security-patch-level':'2026-12-01','post-timestamp':str(stamp)}
 if not old:
  md.precondition.Clear();md.precondition.device.append('T811M');text.pop('pre-build');text.pop('pre-build-incremental')
 msize=24+sum(struct.unpack('>QI',payload[12:24]))
 assert msize>int(values['METADATA_SIZE'])
 keys={'ota-streaming-property-files':'','ota-property-files':''}
 for iteration in range(3):
  for k,v in keys.items():
   assert len(v)<256
   md.property_files[k]=text[k]=v.ljust(256)
  with zipfile.ZipFile('work/unsigned.zip','w',compression=zipfile.ZIP_STORED) as z:
   z.writestr('META-INF/com/android/metadata',''.join(k+'='+v+'\n' for k,v in sorted(text.items())))
   z.writestr('META-INF/com/android/metadata.pb',md.SerializeToString(deterministic=True))
   z.writestr('payload.bin',payload)
   z.writestr('payload_properties.txt',props)
  signapk('work/unsigned.zip',dst)
  got=coords(dst,msize)
  if keys==got:break
  keys=got
 else:raise ValueError('unstable OTA property offsets')
 verify_outer(dst)
 with zipfile.ZipFile(dst) as f:
  assert f.read('payload.bin')==payload
  assert Metadata.FromString(f.read('META-INF/com/android/metadata.pb'))==md
  javaOffset=0
  for e in f.infolist():
   javaOffset+=30+len(e.filename)+len(e.extra)
   if e.filename=='payload.bin':break
   javaOffset+=e.compress_size
  assert dst.read_bytes()[javaOffset:javaOffset+4]==b'CrAU',javaOffset
 print('verified Android whole-file CMS, AB metadata, streaming offsets',got)
