#!/usr/bin/env python3
"""Run paired official-input comparisons and independently replay every output.

No cross-problem score averaging. Every wall-time run starts from the same
problem-provided initial solution. Use --iterations for deterministic reruns.
"""
import argparse
import concurrent.futures
import datetime
import hashlib
import importlib
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))

def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()

def run_one(task):
    problem,path,method,seed,args = task
    case=path.stem
    dest=args.out/'outputs'/problem/method/f'{case}-r{seed}.txt'
    dest.parent.mkdir(parents=True,exist_ok=True)
    text=path.read_text()
    cmd=[str(args.binary),'--problem',problem,'--method',method,'--seconds',str(args.seconds),'--seed',str(seed)]
    if args.iterations: cmd+=['--iterations',str(args.iterations)]
    started=time.perf_counter()
    r=subprocess.run(cmd,input=text,text=True,capture_output=True,timeout=max(60,args.seconds*10))
    wall=time.perf_counter()-started
    row={'problem':problem,'case':case,'method':method,'solver_seed':seed,'input_sha256':sha(path),
         'budget_seconds':args.seconds,'budget_iterations':args.iterations,'process_wall_seconds':wall,
         'returncode':r.returncode,'output_path':str(dest.relative_to(args.out))}
    if r.returncode:
        row.update(valid=False,error=r.stderr[-3000:]);return row
    dest.write_text(r.stdout)
    try:
        stats=json.loads(r.stderr.strip().splitlines()[-1])
        module=importlib.import_module('tools.'+problem)
        checker=getattr(module,'check',None) or module.validate_and_score
        verification=checker(text,r.stdout)
        row.update(stats)
        row['checker']=verification
        row['score_agrees']=abs(float(verification.get('score',-1))-float(stats['score']))<=1e-6
        row['valid']=bool(verification['valid'] and row['score_agrees'])
    except Exception as e:
        row.update(valid=False,error=repr(e),stderr=r.stderr[-1000:])
    return row

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('--problems',nargs='+',default=['ahc001','ahc004','ahc006','ahc012','ahc073'])
    ap.add_argument('--methods',nargs='+',default=['baseline','hc','sa','adaptive','portfolio'])
    ap.add_argument('--cases',type=int,default=20)
    ap.add_argument('--start',type=int,default=0)
    ap.add_argument('--solver-seeds',nargs='+',type=int,default=[0])
    ap.add_argument('--seconds',type=float,default=1.0)
    ap.add_argument('--iterations',type=int,default=0)
    ap.add_argument('--workers',type=int,default=1,help='Use1 for clean wall-time comparisons; >1 is a throughput experiment.')
    ap.add_argument('--out',type=Path,default=ROOT/'results/main')
    ap.add_argument('--binary',type=Path,default=ROOT/'bin/ahc-solve')
    args=ap.parse_args();args.out=args.out.resolve();args.binary=args.binary.resolve()
    args.out.mkdir(parents=True,exist_ok=True)
    manifest={'created_utc':datetime.datetime.now(datetime.timezone.utc).isoformat(),
              'python':sys.version,'platform':platform.platform(),'cpu_count':os.cpu_count(),
              'workers':args.workers,'binary_sha256':sha(args.binary),
              'problems':args.problems,'methods':args.methods,'cases':args.cases,'start':args.start,
              'solver_seeds':args.solver_seeds,'seconds':args.seconds,'iterations':args.iterations,
              'expected_runs':len(args.problems)*len(args.methods)*args.cases*len(args.solver_seeds),
              'command':sys.argv,'source_sha256':{str(p.relative_to(ROOT)):sha(p) for folder in ['include','adapters','src','tools'] for p in (ROOT/folder).glob('*') if p.suffix in ['.hpp','.cpp','.py']}}
    (args.out/'manifest.json').write_text(json.dumps(manifest,indent=2,ensure_ascii=False))
    tasks=[]
    for problem in args.problems:
        data_problem='ahc004' if problem=='ahc004_order' else problem
        cases=sorted((ROOT/'data'/data_problem).glob('*.txt'))[args.start:args.start+args.cases]
        if len(cases)!=args.cases:raise SystemExit(f'{problem}: expected {args.cases} inputs; found {len(cases)}')
        for path in cases:
            for seed in args.solver_seeds:
                for method in args.methods:tasks.append((problem,path,method,seed,args))
    nbad=0
    with (args.out/'runs.jsonl').open('w') as f, concurrent.futures.ThreadPoolExecutor(max_workers=args.workers) as pool:
        for i,row in enumerate(pool.map(run_one,tasks),1):
            f.write(json.dumps(row,ensure_ascii=False)+'\n');f.flush()
            if not row['valid']:nbad+=1;print('INVALID',json.dumps(row),flush=True)
            if i%20==0 or i==len(tasks):print(f'{i}/{len(tasks)} finished; invalid={nbad}',flush=True)
    print(json.dumps({'runs':len(tasks),'invalid':nbad,'result':str(args.out/'runs.jsonl')}))
    return bool(nbad)

if __name__=='__main__':sys.exit(main())
