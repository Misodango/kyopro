import sys,time,json,subprocess,hashlib
from pathlib import Path
sys.path.insert(0,str(Path.cwd()))
from tools.ahc042 import check
out=Path('results/top100/dev042/final');out.mkdir(exist_ok=True)
runs=[]
for case in range(30):
 text=Path(f'data/ahc042/{case:04d}.txt').read_text();st=time.monotonic()
 p=subprocess.run(['taskset','-c','1','/tmp/ahc042-v2'],input=text,text=True,capture_output=True)
 c=check(text,p.stdout);row={'case':case,'check':c,'stats':json.loads(p.stderr),'wall':time.monotonic()-st};runs.append(row)
 (out/f'{case:04d}.txt').write_text(p.stdout)
 if (case+1)%5==0: print(case+1,round(sum(x['check']['operations'] for x in runs)/len(runs),3),[x['check']['operations'] for x in runs[-5:]],flush=True)
Path('results/top100/dev042/final_dev.json').write_text(json.dumps({'runs':runs,'sources':{p:hashlib.sha256(Path(p).read_bytes()).hexdigest() for p in ['specialized/ahc042.cpp','include/beam_search.hpp']}},indent=2))
