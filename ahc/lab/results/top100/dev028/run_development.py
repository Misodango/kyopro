"""AHC028 local development benchmark; intentionally excludes original cases."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import time

ROOT=Path(__file__).resolve().parents[3]
sys.path.insert(0,str(ROOT))
from tools.ahc028 import validate_and_score

out=Path(__file__).resolve().parent
rows=[]
for i in range(30):
    inp=ROOT/f'data/ahc028/{i:04d}.txt'
    for method in ['baseline','portfolio']:
        started=time.monotonic()
        result=subprocess.run([str(ROOT/'bin/ahc028-top100'),'--method',method,'--seconds','1.8','--seed','0'],input=inp.read_text(),text=True,capture_output=True,timeout=2.5)
        wall=time.monotonic()-started
        scored=validate_and_score(inp.read_text(),result.stdout)
        if result.returncode or not scored['valid'] or scored['covered']!=200:
            raise RuntimeError((i,method,result.returncode,result.stderr,scored))
        stats=json.loads(result.stderr)
        if stats['score']!=scored['score'] or stats['cost']!=scored['cost']:
            raise RuntimeError((i,method,stats,scored))
        dest=out/f'{method}/{i:04d}.txt';dest.parent.mkdir(exist_ok=True);dest.write_text(result.stdout)
        rows.append({'case':i,'method':method,'input':str(inp.relative_to(ROOT)),'score':scored['score'],'cost':scored['cost'],'decoder_cost':stats['decoder_cost'],'operations':scored['operations'],'process_seconds':wall,'stats':stats})
    if i%5==4:print(json.dumps({'completed_cases':i+1}),flush=True)
(out/'runs.jsonl').write_text(''.join(json.dumps(x)+'\n' for x in rows))
summary={'cases':30,'solver_seed':0,'seconds':1.8,'input_scope':'official local0000-0029 only; no original contest inputs','valid':len(rows),'runs':len(rows),'source_sha256':{name:hashlib.sha256((ROOT/name).read_bytes()).hexdigest() for name in ['adapters/ahc028_v2.hpp','specialized/ahc028.cpp','include/search.hpp','include/problem.hpp']}}
for method in ['baseline','portfolio']:
    rs=[r for r in rows if r['method']==method]
    summary[method]={'mean_score':sum(r['score'] for r in rs)/len(rs),'mean_cost':sum(r['cost'] for r in rs)/len(rs),'mean_decoder_cost':sum(r['decoder_cost'] for r in rs)/len(rs),'max_process_seconds':max(r['process_seconds'] for r in rs)}
(out/'summary.json').write_text(json.dumps(summary,indent=2)+'\n')
print(json.dumps(summary),flush=True)
