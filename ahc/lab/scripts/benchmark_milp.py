#!/usr/bin/env python3
"""Reproduce the supplementary finite-candidate AHC001 MILP experiment."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import time
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from tools.milp001 import solve

def main():
    ap=argparse.ArgumentParser();ap.add_argument('--start',type=int,default=30);ap.add_argument('--cases',type=int,default=20)
    ap.add_argument('--seconds',type=float,default=1.);ap.add_argument('--candidates',type=int,default=24)
    ap.add_argument('--out',type=Path,default=ROOT/'results/milp')
    a=ap.parse_args();a.out.mkdir(parents=True,exist_ok=True)
    with (a.out/'runs.jsonl').open('w') as f:
        for i in range(a.start,a.start+a.cases):
            path=ROOT/'data/ahc001'/f'{i:04d}.txt';text=path.read_text()
            start=time.perf_counter()
            r=subprocess.run([str(ROOT/'bin/ahc-solve'),'--problem','ahc001','--method','baseline'],input=text,text=True,capture_output=True,check=True)
            baseline_seconds=time.perf_counter()-start
            output,report=solve(text,r.stdout,a.seconds,a.candidates,0)
            report.update(case=path.stem,baseline_process_seconds=baseline_seconds)
            (a.out/f'{path.stem}.txt').write_text(output)
            f.write(json.dumps(report)+'\n');f.flush()
            if (i-a.start+1)%5==0:print(f'MILP {i-a.start+1}/{a.cases} done',flush=True)

if __name__=='__main__':main()
