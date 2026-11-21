#!/usr/bin/env python3
"""Evaluate unchanged adapters on the original 150-case AHC028/042 test sets."""
from pathlib import Path
from types import SimpleNamespace
import datetime,json,sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'scripts'))
from benchmark import run_one,sha

def main():
    out=ROOT/'results/random_holdout/original150'
    if (out/'runs.jsonl').exists():raise SystemExit('Refusing to overwrite existing results.')
    primary=json.loads((ROOT/'results/random_holdout/main/manifest.json').read_text())
    expected=primary['source_sha256']
    if any(sha(ROOT/f)!=h for f,h in expected.items()):raise SystemExit('Solver sources changed since initial holdout.')
    if sha(ROOT/'bin/ahc-solve')!=primary['binary_sha256']:raise SystemExit('Solver binary changed.')
    problems=['ahc028','ahc042'];methods=['baseline','portfolio']
    inputs={p:sorted((ROOT/'data/original_contest'/p).glob('*.txt')) for p in problems}
    if any(len(a)!=150 for a in inputs.values()):raise SystemExit('Expected150inputs/problem.')
    out.mkdir(parents=True,exist_ok=True)
    manifest={'created_utc':datetime.datetime.now(datetime.timezone.utc).isoformat(),'seconds':1.8,'official_limit_seconds':2.0,'workers':1,'solver_seed':0,'methods':methods,'problems':problems,'expected_runs':600,'source_sha256':expected,'binary_sha256':primary['binary_sha256'],'script_sha256':sha(Path(__file__)),'inputs':{p:[{'case':f.stem,'path':str(f.relative_to(ROOT)),'sha256':sha(f)} for f in a] for p,a in inputs.items()},'purpose':'Original contest cases, added after discovering officially supplied private seeds; no solver changes or score tuning.'}
    (out/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    opts=SimpleNamespace(out=out,binary=ROOT/'bin/ahc-solve',seconds=1.8,iterations=0)
    done=nbad=timed=0
    with (out/'runs.jsonl').open('w') as log:
        for p in problems:
            for f in inputs[p]:
                for method in methods:
                    row=run_one((p,f,method,0,opts));row['input_path']=str(f.relative_to(ROOT));row['official_limit_seconds']=2.0
                    row['local_process_within_official_limit']=row['process_wall_seconds']<=2.0
                    log.write(json.dumps(row)+'\n');log.flush();done+=1
                    nbad+=not row.get('valid',False);timed+=not row['local_process_within_official_limit']
                    if not row.get('valid',False):print('INVALID',json.dumps(row),flush=True)
                    if done%20==0:print(f'{done}/600 original-case runs; invalid={nbad}; over2s={timed}',flush=True)
    changes=[f for f,h in expected.items() if sha(ROOT/f)!=h]
    audit={'runs':done,'invalid':nbad,'over_official_local_time':timed,'changed_sources':changes,'completed_utc':datetime.datetime.now(datetime.timezone.utc).isoformat()}
    (out/'source_audit.json').write_text(json.dumps(audit,indent=2)+'\n');print(json.dumps(audit),flush=True)
    return bool(nbad or changes)
if __name__=='__main__':raise SystemExit(main())
