#!/usr/bin/env python3
"""Exact tiny-pool enumeration versus both public HiGHS cold/warm APIs."""
from pathlib import Path
import sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from tools.milp_warmstart import prepare_model,solve

def main():
    text='2\n10 10 100\n25 25 100\n';baseline='10 10 11 11\n25 25 26 26\n'
    model=prepare_model(text,baseline,8,0);best=-1.
    groups=[[j for j,i in enumerate(model['owners']) if i==owner] for owner in range(2)]
    combinations=0
    for i in groups[0]:
        for j in groups[1]:
            a,b=model['pool'][i],model['pool'][j]
            overlap=max(a[0],b[0])<min(a[2],b[2]) and max(a[1],b[1])<min(a[3],b[3])
            if not overlap:best=max(best,float(model['values'][i]+model['values'][j]))
            combinations+=1
    for warm in [False,True]:
        _,report=solve(text,baseline,1.,8,0,warm,1)
        assert report['valid'] and report['solver_output_valid'],report
        assert report['pool_optimal_within_gap_tolerance'],report
        assert abs(-report['selected_binary_objective']-best)<1e-7,report
    try:prepare_model(text,'0 0 1 1\n25 25 26 26\n',8,0)
    except ValueError:pass
    else:raise AssertionError('omitted-anchor baseline must be rejected')
    print(f'MILP exact enumeration: {combinations} candidate pairs; cold/warm match optimum; unsupported baseline rejected.')

if __name__=='__main__':main()
