import sys,time,json,subprocess
from pathlib import Path
sys.path.insert(0,str(Path.cwd()))
from tools.ahc042 import check
runs=[]
for width in [400,600,900]:
 scores=[]
 for case in range(10):
  text=Path(f'data/ahc042/{case:04d}.txt').read_text();st=time.monotonic()
  p=subprocess.run(['taskset','-c','1','/tmp/ahc042-v2','--width',str(width)],input=text,text=True,capture_output=True)
  c=check(text,p.stdout);row={'case':case,'width':width,'check':c,'stats':json.loads(p.stderr),'wall':time.monotonic()-st};runs.append(row);scores.append(c['operations'] if c['solved'] else 9999)
 print(width,sum(scores)/len(scores),scores,flush=True)
Path('results/top100/dev042/portfolio_sweep.json').write_text(json.dumps(runs,indent=2))
