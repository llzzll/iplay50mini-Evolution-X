#!/usr/bin/env python3
from pathlib import Path
import subprocess as sp, os, concurrent.futures,xml.etree.ElementTree as ET, re, json,sys
os.chdir(Path(__file__).resolve().parent)
projects=ET.parse("gki/manifest.xml").findall("project")
pin=json.load(open("gki-base.json"))
assert next(p for p in projects if p.get('path')=='common').get('revision')==pin['ack_commit']
ws=Path('kleaf').resolve();ws.mkdir(exist_ok=True)
def fetch(p):
 name,rev,path=[p.get(k) for k in ('name','revision','path')]
 assert re.fullmatch('[0-9a-f]{40}',rev)
 assert all(re.fullmatch(r'[a-zA-Z0-9/._+-]+',k) and not k.startswith('/') and '..' not in k for k in (name,path))
 d=ws/path;d.mkdir(parents=True,exist_ok=True)
 log=Path('logs')/(path.replace('/','-')+'.gitlog')
 with log.open('a') as f:
  def git(*args):
   return sp.run(['git','-c','http.version=HTTP/1.1','-C',str(d),*args],stdout=f,stderr=f,timeout=1400).returncode
  if not (d/'.git').exists():
   assert git('init','-q')==0
   assert git('remote','add','origin','https://android.googlesource.com/'+name)==0
  if git('cat-file','-e',rev+'^{commit}') and git('fetch','-q','--depth=1','--no-tags','origin',rev):
   raise RuntimeError('Failed to fetch '+path)
  if git('checkout','-q','--detach',rev):
   raise RuntimeError('Failed to check out '+path)
  for l in p.findall('linkfile'):
   link=ws/l.get('dest');target=d/l.get('src')
   assert target.is_file() and link.parent.resolve().is_relative_to(ws)
   link.parent.mkdir(parents=True,exist_ok=True)
   if not link.exists():link.symlink_to(os.path.relpath(target,link.parent))
  print('OK',path,flush=True)
sel=[p for p in projects if p.get('groups','').startswith('ddk') and (len(sys.argv)==1 or p.get('path') in sys.argv[1:])]
with concurrent.futures.ThreadPoolExecutor(5) as pool:list(pool.map(fetch,sel))
