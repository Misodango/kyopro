#!/usr/bin/env python3
"""Finite-candidate MILP backend for AHC001, using SciPy/HiGHS.

This is an exact formulation of the *given candidate pool*, not of the full AHC
search space. Pool construction and MILP time are measured separately. All
outputs are independently checked, and the supplied baseline is retained.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import random
import subprocess
import sys
import time

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from tools.ahc001 import check

def build_pool(points, baseline, count, seed):
    rng=random.Random(seed)
    pool=[]; owners=[]; values=[]; counts=[]
    for i,((x,y,desired),base) in enumerate(zip(points,baseline)):
        options={tuple(base),(x,y,x+1,y+1)}
        def add(r):
            l,b,rr,t=r
            if not(0<=l<=x<rr<=10000 and 0<=b<=y<t<=10000):return
            # Another mandatory anchor inside this rectangle implies infeasibility.
            if any(j!=i and l<=xx<rr and b<=yy<t for j,(xx,yy,_) in enumerate(points)):return
            options.add(tuple(r))
        # Alter the baseline's extents; these are candidate generation, not SA moves.
        for side in range(4):
            r=list(base);orth=(r[3]-r[1]) if side%2==0 else (r[2]-r[0])
            desired_dim=max(1,desired//orth)
            if side==0:r[0]=r[2]-desired_dim
            elif side==1:r[1]=r[3]-desired_dim
            elif side==2:r[2]=r[0]+desired_dim
            else:r[3]=r[1]+desired_dim
            add(r)
        for _ in range(count*40):
            if len(options)>=count:break
            target=desired*rng.choice([.35,.5,.65,.8,1.,1.])
            ratio=math.exp(rng.uniform(-1.5,1.5))
            w=max(1,min(10000,int(math.sqrt(target*ratio))))
            h=max(1,min(10000,int(target/w)))
            left=max(0,min(10000-w,x-int(rng.random()*w)))
            bottom=max(0,min(10000-h,y-int(rng.random()*h)))
            add((left,bottom,left+w,bottom+h))
        # Stable ordering ensures reproducibility regardless of Python hash seed.
        options=sorted(options)
        counts.append(len(options))
        for r in options:
            area=(r[2]-r[0])*(r[3]-r[1]);q=min(area,desired)/max(area,desired)
            pool.append(r);owners.append(i);values.append(1-(1-q)**2)
    return pool,owners,values,counts

def solve(input_text, baseline_text, seconds=2., candidates=24, seed=0):
    import numpy as np
    from scipy.optimize import Bounds, LinearConstraint, milp
    from scipy.sparse import coo_matrix
    started=time.perf_counter()
    tokens=list(map(int,input_text.split()));n=tokens[0]
    points=[tokens[1+3*i:4+3*i] for i in range(n)]
    ints=list(map(int,baseline_text.split()));baseline=[ints[4*i:4*i+4] for i in range(n)]
    baseline_check=check(input_text,baseline_text)
    if not baseline_check['valid']:raise ValueError('invalid supplied baseline')
    if any(not(left<=x<right and bottom<=y<top)
           for (x,y,_),(left,bottom,right,top) in zip(points,baseline)):
        raise ValueError('baseline must include each own anchor for this candidate representation')
    pool,owners,values,counts=build_pool(points,baseline,candidates,seed)
    r=np.asarray(pool,dtype=np.int64);who=np.asarray(owners);v=np.asarray(values);k=len(pool)
    row=list(owners);col=list(range(k));coef=[1.]*k
    lower=[1.]*n;upper=[1.]*n;num_rows=n
    for a in range(k):
        overlap=(who>who[a]) & (r[:,0]<r[a,2]) & (r[:,2]>r[a,0]) & (r[:,1]<r[a,3]) & (r[:,3]>r[a,1])
        for b in np.flatnonzero(overlap):
            row.extend([num_rows,num_rows]);col.extend([a,int(b)]);coef.extend([1.,1.])
            lower.append(-np.inf);upper.append(1.);num_rows+=1
    matrix=coo_matrix((coef,(row,col)),shape=(num_rows,k)).tocsc()
    build_seconds=time.perf_counter()-started
    solve_started=time.perf_counter()
    result=milp(-v,integrality=np.ones(k),bounds=Bounds(np.zeros(k),np.ones(k)),
                constraints=LinearConstraint(matrix,np.asarray(lower),np.asarray(upper)),
                options={'time_limit':seconds,'mip_rel_gap':1e-5})
    solve_seconds=time.perf_counter()-solve_started
    text=baseline_text;verification=baseline_check;used_incumbent=False
    if result.x is not None:
        selected=[None]*n
        for j,value in enumerate(result.x):
            if value>.5:selected[owners[j]]=pool[j]
        if all(x is not None for x in selected):
            trial=''.join(' '.join(map(str,x))+'\n' for x in selected)
            found=check(input_text,trial)
            if found['valid'] and found['score']>=verification['score']:
                text=trial;verification=found;used_incumbent=True
    def finite(name):
        x=getattr(result,name,None)
        return float(x) if x is not None and math.isfinite(x) else None
    report={'problem':'ahc001','method':'finite_candidate_milp','score':verification['score'],
            'initial_score':baseline_check['score'],'valid':verification['valid'],
            'candidate_count':k,'conflict_constraints':num_rows-n,'pool_per_item_min':min(counts),
            'pool_per_item_max':max(counts),'construction_seconds':build_seconds,
            'solver_seconds':solve_seconds,'total_seconds':time.perf_counter()-started,
            'solver_budget_seconds':seconds,'status':int(result.status),'message':str(result.message),
            'mip_gap':finite('mip_gap'),'mip_dual_bound':finite('mip_dual_bound'),
            'used_solver_incumbent':used_incumbent,'pool_only_optimal':bool(result.status==0),
            'full_AHC_optimality_proven':False,'input_sha256':hashlib.sha256(input_text.encode()).hexdigest()}
    return text,report

def main():
    ap=argparse.ArgumentParser();ap.add_argument('input',type=Path);ap.add_argument('--baseline',type=Path)
    ap.add_argument('--seconds',type=float,default=2.);ap.add_argument('--candidates',type=int,default=24)
    ap.add_argument('--seed',type=int,default=0);ap.add_argument('--output',type=Path,required=True);ap.add_argument('--report',type=Path)
    a=ap.parse_args();input_text=a.input.read_text();baseline_seconds=0.
    if a.baseline:baseline=a.baseline.read_text()
    else:
        start=time.perf_counter()
        r=subprocess.run([str(ROOT/'bin/ahc-solve'),'--problem','ahc001','--method','baseline'],input=input_text,text=True,capture_output=True,check=True)
        baseline=r.stdout;baseline_seconds=time.perf_counter()-start
    out,stats=solve(input_text,baseline,a.seconds,a.candidates,a.seed);stats['baseline_process_seconds']=baseline_seconds
    a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text(out)
    if a.report:a.report.write_text(json.dumps(stats,indent=2))
    print(json.dumps(stats))

if __name__=='__main__':main()
