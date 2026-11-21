#!/usr/bin/env python3
"""Paired cold/warm start experiment on an identical finite-candidate model.

Each solve has a fresh Python process, so process_wall_seconds includes imports.
Run after the C++ timing experiment, never concurrently with it.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import time

ROOT=Path(__file__).resolve().parents[1]

def main():
    ap=argparse.ArgumentParser();ap.add_argument('--start',type=int,default=30)
    ap.add_argument('--cases',type=int,default=20);ap.add_argument('--budgets',type=float,nargs='+',default=[1.,5.])
    ap.add_argument('--long-cases',type=int,default=5);ap.add_argument('--candidates',type=int,default=24)
    ap.add_argument('--out',type=Path,default=ROOT/'results/highspy')
    ap.add_argument('--highspy-path',type=Path,help='Optional local installation directory; normally use pip-installed highspy.')
    a=ap.parse_args();a.out.mkdir(parents=True,exist_ok=True)
    env=os.environ.copy()
    if a.highspy_path:env['PYTHONPATH']=str(a.highspy_path.resolve())+os.pathsep+env.get('PYTHONPATH','')
    manifest={'command':sys.argv,'start':a.start,'cases':a.cases,'budgets':a.budgets,'long_cases':a.long_cases,
              'candidates':a.candidates,'threads':1,'note':'Paired identical models, separate processes; supplementary to C++ benchmark.',
              'backend_sha256':hashlib.sha256((ROOT/'tools/milp_warmstart.py').read_bytes()).hexdigest(),
              'candidate_generator_sha256':hashlib.sha256((ROOT/'tools/milp001.py').read_bytes()).hexdigest()}
    (a.out/'manifest.json').write_text(json.dumps(manifest,indent=2))
    count=0
    with (a.out/'runs.jsonl').open('w') as f:
        for budget in a.budgets:
            cases=a.cases if budget==min(a.budgets) else min(a.cases,a.long_cases)
            for case_index in range(a.start,a.start+cases):
                case=f'{case_index:04d}';input_path=ROOT/'data/ahc001'/f'{case}.txt'
                baseline=ROOT/'results/main/outputs/ahc001/baseline'/f'{case}-r0.txt'
                if not baseline.exists():raise SystemExit(f'missing paired baseline: {baseline}')
                paired=[]
                # Alternate ordering across cases to avoid always measuring warm second.
                modes=['cold','warm'] if case_index%2==0 else ['warm','cold']
                for mode in modes:
                    stem=f'{case}-{mode}-{budget:g}s';report=a.out/(stem+'.json')
                    cmd=[sys.executable,str(ROOT/'tools/milp_warmstart.py'),str(input_path),'--baseline',str(baseline),
                         '--seconds',str(budget),'--candidates',str(a.candidates),'--seed','0','--threads','1',
                         '--output',str(a.out/(stem+'.txt')),'--report',str(report),'--solver-log',str(a.out/(stem+'.log'))]
                    if mode=='cold':cmd.append('--cold-start')
                    started=time.perf_counter()
                    process=subprocess.run(cmd,text=True,capture_output=True,env=env,timeout=30+budget*3)
                    elapsed=time.perf_counter()-started
                    if process.returncode:raise RuntimeError(f'{stem}: {process.stderr} {process.stdout}')
                    row=json.loads(report.read_text());row.update(case=case,process_wall_seconds=elapsed)
                    if not row['valid']:raise RuntimeError(f'{stem}: invalid retained output')
                    if row['score']<row['initial_score']:raise RuntimeError(f'{stem}: baseline regression')
                    f.write(json.dumps(row,allow_nan=False)+'\n');f.flush();paired.append(row);count+=1
                for field in ['candidate_pool_sha256','candidate_count','model_num_rows','model_num_nonzeros','baseline_sha256']:
                    if paired[0][field]!=paired[1][field]:raise RuntimeError(f'{case}: unpaired {field}')
                if count%10==0:print(f'HiGHS {count} runs complete',flush=True)
    print(json.dumps({'runs':count,'all_pairs_identical_models':True,'path':str(a.out/'runs.jsonl')}))

if __name__=='__main__':main()
