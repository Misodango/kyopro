#!/usr/bin/env python3
"""Independent complete-output validator for AHC051.

Checks the general legal DAG, not just the adapter's restricted binary tree.
Rules: https://atcoder.jp/contests/ahc051/tasks/ahc051_a
"""
from __future__ import annotations
import argparse
from collections import deque
import json
import math
from pathlib import Path


def parse(input_text: str) -> dict:
    values=input_text.split()
    if len(values)<3:raise ValueError('truncated input')
    n,m,k=map(int,values[:3]);expected=3+2*(n+m)+k*n
    if n<1 or m<0 or k<1 or len(values)!=expected:raise ValueError('wrong input size')
    coordinates=[tuple(map(int,values[3+2*i:5+2*i])) for i in range(n+m)]
    if any(not(0<=x<=10000 and 0<=y<=10000) for x,y in coordinates):
        raise ValueError('input coordinates outside board')
    if len(set(coordinates+[(0,5000)]))!=n+m+1:raise ValueError('duplicate input coordinates')
    start=3+2*(n+m)
    probabilities=[list(map(float,values[start+n*i:start+n*(i+1)])) for i in range(k)]
    if any(not math.isfinite(p) or not 0<=p<=1 for row in probabilities for p in row):
        raise ValueError('invalid probability')
    return dict(n=n,m=m,k=k,coordinates=coordinates,probabilities=probabilities)


def _cross(a,b,c):
    return (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])


def _segments_meet(a,b,c,d):
    if max(a[0],b[0])<min(c[0],d[0]) or max(c[0],d[0])<min(a[0],b[0]):return False
    if max(a[1],b[1])<min(c[1],d[1]) or max(c[1],d[1])<min(a[1],b[1]):return False
    return _cross(a,b,c)*_cross(a,b,d)<=0 and _cross(c,d,a)*_cross(c,d,b)<=0


def validate_and_score(input_text: str, output_text: str) -> dict:
    """Reconstruct geometry and probability flow directly from the output."""
    try:
        data=parse(input_text);n,m,k=(data[x] for x in ('n','m','k'))
        tokens=list(map(int,output_text.split()));index=0
        if len(tokens)<n+1+m:raise ValueError('truncated output')
        assignment=tokens[:n];index=n
        if sorted(assignment)!=list(range(n)):raise ValueError('processor assignment is not a permutation')
        root=tokens[index];index+=1
        if not 0<=root<n+m:raise ValueError('entry destination out of range')
        sorters=[]
        for site in range(m):
            if index>=len(tokens):raise ValueError('missing sorter record')
            kind=tokens[index];index+=1
            if kind==-1:sorters.append(None);continue
            if not 0<=kind<k:raise ValueError('sorter type out of range')
            if index+2>len(tokens):raise ValueError('missing sorter outputs')
            a,b=tokens[index:index+2];index+=2
            if not(0<=a<n+m and 0<=b<n+m):raise ValueError('sorter destination out of range')
            sorters.append((kind,a,b))
        if index!=len(tokens):raise ValueError('extra output tokens')
        if root>=n and sorters[root-n] is None:raise ValueError('entry references an uninstalled sorter')
        graph=[[] for _ in range(n+m)];indegree=[0]*(n+m)
        entry=n+m;coordinates=data['coordinates']+[(0,5000)]
        edges=[(entry,root)]
        for site,record in enumerate(sorters):
            if record is None:continue
            _,a,b=record;u=n+site
            for v in (a,b):
                if v>=n and sorters[v-n] is None:raise ValueError('edge references an uninstalled sorter')
                graph[u].append(v);indegree[v]+=1;edges.append((u,v))
        # Verify all installed components, including ones unreachable from entry.
        queue=deque(i for i,degree in enumerate(indegree) if degree==0);order=[]
        while queue:
            u=queue.popleft();order.append(u)
            for v in graph[u]:
                indegree[v]-=1
                if indegree[v]==0:queue.append(v)
        if len(order)!=n+m:raise ValueError('directed graph contains a cycle')
        for i,(u,v) in enumerate(edges):
            for a,b in edges[:i]:
                if len({u,v,a,b})<4:continue
                if _segments_meet(coordinates[u],coordinates[v],coordinates[a],coordinates[b]):
                    raise ValueError(f'nonincident conveyor segments intersect: {u}->{v} and {a}->{b}')
        flow=[[0.]*n for _ in range(n+m)];flow[root]=[1.]*n
        for u in order:
            if u<n or sorters[u-n] is None:continue
            kind,a,b=sorters[u-n]
            for waste in range(n):
                mass=flow[u][waste];p=data['probabilities'][kind][waste]
                flow[a][waste]+=mass*p
                flow[b][waste]+=mass*(1-p)
        q=[flow[i][assignment[i]] for i in range(n)]
        error=sum(1-p for p in q)/n
        terminal_mass=[sum(flow[i][j] for i in range(n)) for j in range(n)]
        if any(abs(p-1)>1e-8 for p in terminal_mass):raise ValueError('terminal probability mass is not conserved')
        return dict(valid=True,score=math.floor(1e9*error+.5),score_direction='min',
                    mean_correct_probability=1-error,installed_sorters=sum(x is not None for x in sorters),
                    conveyors=len(edges),reachable_processors=sum(any(p>0 for p in row) for row in flow[:n]),
                    correct_probability_by_processor=q)
    except (ValueError,IndexError,OverflowError) as exc:
        return dict(valid=False,score=0,error=str(exc),score_direction='min')


check=validate_and_score


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input',type=Path);parser.add_argument('output',type=Path)
    args=parser.parse_args()
    result=validate_and_score(args.input.read_text(),args.output.read_text())
    print(json.dumps(result));raise SystemExit(0 if result['valid'] else 1)


if __name__=='__main__':main()
