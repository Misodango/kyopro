import sys,time,json,subprocess
from pathlib import Path
sys.path.insert(0,str(Path.cwd()))
from tools.ahc042 import check
runs=[]
for power,width in [(0.5,1200),(0.65,1200),(0.8,1200),(1.0,1200),(0.65,2400),(0.8,2400)]:
 scores=[]
 for case in range(5):
  text=Path(f'data/ahc042/{case:04d}.txt').read_text();st=time.monotonic()
  p=subprocess.run(['/tmp/ahc042-v2','--width',str(width),'--power',str(power)],input=text,text=True,capture_output=True)
  c=check(text,p.stdout);row={'case':case,'width':width,'power':power,'check':c,'stats':json.loads(p.stderr),'wall':time.monotonic()-st};runs.append(row);scores.append(c['operations'] if c['solved'] else 9999)
 print(power,width,sum(scores)/len(scores),scores,flush=True)
Path('results/top100/dev042/sweep.json').write_text(json.dumps(runs,indent=2))
