"""Validate the T811M Virtual A/B r31b LP layout."""
from pathlib import Path
import struct, hashlib, shutil, sys

def h(b):return hashlib.sha256(b).digest()
def readmap(f):
 f.seek(4096)
 geom=f.read(4096)
 assert geom==f.read(4096)
 assert struct.unpack_from('<II',geom)==(0x616c4467,52)
 assert struct.unpack_from('<III',geom,40)==(65536,3,4096)
 assert h(geom[:8]+bytes(32)+geom[40:52])==geom[8:40]
 data=f.read(65536)
 for i in range(5):assert data==f.read(65536),'LP copy mismatch'
 assert struct.unpack_from('<IHHI',data)==(0x414c5030,10,2,256)
 assert h(data[:12]+bytes(32)+data[44:256])==data[12:44]
 tables=data[256:256+struct.unpack_from('<I',data,44)[0]]
 assert h(tables)==data[48:80] and struct.unpack_from('<I',data,128)==(1,)
 def rows(i):
  off,n,size=struct.unpack_from('<III',data,80+i*12)
  return [tables[off+j*size:off+(j+1)*size] for j in range(n)]
 def name(b):return b[:36].split(b'\x00')[0].decode()
 ext=rows(1)
 assert [name(g) for g in rows(2)]==['default','main_a','main_b']
 assert [struct.unpack_from('<Q',g,40)[0] for g in rows(2)]==[0,9659482112,9659482112]
 assert len(rows(3))==1 and struct.unpack_from('<Q',rows(3)[0],16)==(9663676416,)
 result={};end=1048576
 for part in rows(0):
  attr,i,num,group=struct.unpack_from('<IIII',part,36)
  assert (attr,num,group)==(1,1,1)
  size,typ,off,src=struct.unpack('<QIQI',ext[i])
  assert typ==src==0 and off*512>=end and size%8==0
  end=(off+size)*512
  result[name(part)]=(off*512,size*512)
 assert end<=9663676416 and list(result)==['system_a','product_a','system_ext_a','vendor_a','vendor_dlkm_a','odm_dlkm_a']
 return result
