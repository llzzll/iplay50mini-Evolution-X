#!/usr/bin/env python3
import struct, sys, os, re

GEOM_OFF=4096
META_OFF=4096+8192

def parse(path, outdir=None, only=None, list_only=False):
    f=open(path,'rb')
    f.seek(GEOM_OFF); g=f.read(64)
    magic,struct_size,checksum,meta_max,slot_count,lb = struct.unpack('<II32sIII', g[:52])
    assert magic==0x616c4467, hex(magic)
    print(f'geometry: struct_size={struct_size} metadata_max_size={meta_max} slots={slot_count} logical_block_size={lb}')
    f.seek(META_OFF); hdr=f.read(256)
    magic,maj,minor,hsize,hcrc,tsize,tcrc = struct.unpack('<IHH I 32s I 32s', hdr[:80])
    assert magic==0x414c5030, hex(magic)
    desc=[struct.unpack('<III', hdr[80+12*i:92+12*i]) for i in range(4)]
    parts_d,exts_d,groups_d,bdevs_d=desc
    tables_off=META_OFF+hsize
    print(f'metadata: v{maj}.{minor} header_size={hsize} tables_size={tsize} descriptors={desc}')
    f.seek(tables_off)
    tables=f.read(tsize)
    def entries(d):
        off,num,esz=d
        out=[]
        for i in range(num):
            b=tables[off+i*esz:off+(i+1)*esz]
            yield b,esz,off+i*esz
    parts=[]
    for b,esz,o in entries(parts_d):
        name=b[:36].split(b'\0')[0].decode()
        attrs,first,num,grp=struct.unpack('<IIII', b[36:52])
        parts.append(dict(name=name,attrs=attrs,first=first,num=num,group=grp))
    exts=[]
    for b,esz,o in entries(exts_d):
        num,ttype,tdata,tsrc=struct.unpack('<QIQI', b[:24])
        exts.append(dict(num_sectors=num,target_type=ttype,target_data=tdata,target_source=tsrc))
    groups=[]
    for b,esz,o in entries(groups_d):
        name=b[:36].split(b'\0')[0].decode()
        flags,maxsz=struct.unpack('<IQ', b[36:48])
        groups.append(dict(name=name,flags=flags,maximum_size=maxsz))
    bdevs=[]
    for b,esz,o in entries(bdevs_d):
        first,align,align_off,size=struct.unpack('<QIIQ', b[:24])
        name=b[24:60].split(b'\0')[0].decode()
        flags=struct.unpack('<I', b[60:64])[0] if esz>=64 else 0
        bdevs.append(dict(name=name,first_sector=first,size=size,flags=flags))
    print('groups:', groups)
    print('block_devices:', bdevs)
    print(f'{len(parts)} partitions:')
    total=0
    for p in parts:
        pe=exts[p['first']:p['first']+p['num']]
        sz=sum(e['num_sectors']*512 for e in pe)
        total+=sz
        print(f"  {p['name']:24s} size={sz:>13,d} ({sz/1024/1024:8.1f} MiB) sectors={sz//512:>10d} extents={len(pe)} attrs={p['attrs']:#x} group={groups[p['group']]['name'] if p['group']<len(groups) else p['group']}")
    print(f'total logical: {total:,d} bytes ({total/1024/1024/1024:.2f} GiB)')
    if list_only: return
    if outdir is None: outdir=os.path.dirname(os.path.abspath(path))
    os.makedirs(outdir, exist_ok=True)
    for p in parts:
        if only and p['name'] not in only: continue
        pe=exts[p['first']:p['first']+p['num']]
        if not re.fullmatch(r"[A-Za-z0-9_]+",p["name"]): raise ValueError("Invalid partition name")
        outpath=os.path.join(outdir, p['name']+'.img')
        with open(outpath,'xb') as out:
            for e in pe:
                n=e['num_sectors']*512
                if e['target_type']==0:
                    f.seek(e['target_data']*512)
                    left=n
                    while left>0:
                        chunk=f.read(min(left, 8*1024*1024))
                        if not chunk: raise IOError('eof')
                        out.write(chunk); left-=len(chunk)
                elif e['target_type']==1:
                    out.write(b'\0'*n)
                else:
                    raise ValueError(f"unsupported target_type {e['target_type']} in {p['name']}")
        print('wrote', outpath, os.path.getsize(outpath))

if __name__=='__main__':
    import argparse
    ap=argparse.ArgumentParser()
    ap.add_argument('superimg')
    ap.add_argument('outdir', nargs='?')
    ap.add_argument('--list', action='store_true')
    ap.add_argument('--only', default=None, help='comma-separated partition names')
    a=ap.parse_args()
    parse(a.superimg, a.outdir, set(a.only.split(',')) if a.only else None, a.list)
