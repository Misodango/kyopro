#!/usr/bin/env python3
"""Frozen-engine unseen-problem experiment, one worker and a priori fixed settings."""
from pathlib import Path
from types import SimpleNamespace
import argparse
import datetime
import hashlib
import json
import os
import platform
import sys

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'scripts'))
from benchmark import run_one,sha

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('--out',type=Path,default=ROOT/'results/random_holdout/main')
    ap.add_argument('--binary',type=Path,default=ROOT/'bin/ahc-solve')
    args=ap.parse_args();args.out=args.out.resolve();args.binary=args.binary.resolve()
    if (args.out/'runs.jsonl').exists():raise SystemExit('Refusing to overwrite an existing experiment.')
    frozen=json.loads((ROOT/'results/random_holdout/selection.json').read_text())
    for rel,h in frozen['engine_files'].items():
        if sha(ROOT/rel)!=h:raise SystemExit(f'Frozen engine changed: {rel}')
    problems=['ahc028','ahc042','ahc051'];methods=['baseline','portfolio']
    files={p:sorted((ROOT/'data'/p).glob('*.txt'))[3:100] for p in problems[:2]}
    files['ahc051']=sorted((ROOT/'data/ahc051-system').glob('*.txt'))
    if [len(files[p]) for p in problems]!=[97,97,100]:raise SystemExit('Incorrect precommitted input counts.')
    args.out.mkdir(parents=True,exist_ok=True)
    sources={str(p.relative_to(ROOT)):sha(p) for folder in ['include','adapters','src','tools'] for p in (ROOT/folder).glob('*') if p.suffix in ['.hpp','.cpp','.py']}
    for rel in sources:
        dst=args.out/'source_snapshot'/rel;dst.parent.mkdir(parents=True,exist_ok=True);dst.write_bytes((ROOT/rel).read_bytes())
    cpu='unknown'
    if Path('/proc/cpuinfo').exists():
        for line in Path('/proc/cpuinfo').read_text().splitlines():
            if line.startswith('model name'):cpu=line.split(':',1)[1].strip();break
    manifest={'created_utc':datetime.datetime.now(datetime.timezone.utc).isoformat(),'python':sys.version,'platform':platform.platform(),'cpu_model':cpu,'cpu_count':os.cpu_count(),'workers':1,'seconds':1.8,'official_limit_seconds':2.0,'solver_seed':0,'methods':methods,'problems':problems,'expected_runs':2*sum(map(len,files.values())),'binary_sha256':sha(args.binary),'source_sha256':sources,'inputs':{p:[{'case':f.stem,'path':str(f.relative_to(ROOT)),'sha256':sha(f)} for f in a] for p,a in files.items()},'ranking_data_not_used_for_solver_tuning':True}
    (args.out/'manifest.json').write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+'\n')
    opts=SimpleNamespace(out=args.out,binary=args.binary,seconds=1.8,iterations=0)
    nbad=0;timed=0;done=0
    with (args.out/'runs.jsonl').open('w') as log:
        for problem in problems:
            for f in files[problem]:
                for method in methods:
                    row=run_one((problem,f,method,0,opts))
                    row['input_path']=str(f.relative_to(ROOT));row['official_limit_seconds']=2.0
                    row['local_process_within_official_limit']=row['process_wall_seconds']<=2.0
                    log.write(json.dumps(row,ensure_ascii=False)+'\n');log.flush();done+=1
                    nbad+=not row.get('valid',False);timed+=not row['local_process_within_official_limit']
                    if not row.get('valid',False):print('INVALID',json.dumps(row),flush=True)
                    if done%20==0:print(f'{done}/{manifest["expected_runs"]} finished; invalid={nbad}; over2s={timed}',flush=True)
    changes=[p for p,h in sources.items() if sha(ROOT/p)!=h]
    audit={'source_files_checked':len(sources),'changed':changes,'engine_unchanged':all(sha(ROOT/p)==h for p,h in frozen['engine_files'].items()),'runs':done,'invalid':nbad,'over_official_local_time':timed,'completed_utc':datetime.datetime.now(datetime.timezone.utc).isoformat()}
    (args.out/'source_audit.json').write_text(json.dumps(audit,indent=2)+'\n');print(json.dumps(audit),flush=True)
    return bool(nbad or changes)

if __name__=='__main__':raise SystemExit(main())
