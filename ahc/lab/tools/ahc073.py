#!/usr/bin/env python3
"""AHC073 distribution-faithful generator and independent operation checker.

The Python PRNG is not the official Rust PRNG; seeds are not interchangeable.
Source: https://atcoder.jp/contests/ahc073/tasks/ahc073_a
"""
from __future__ import annotations
import argparse
import collections
import json
import random
from pathlib import Path


def generate(seed: int, n: int = 128, m: int = 150, k: int = 3) -> str:
    rng = random.Random(seed)
    points = [(v // n, v % n) for v in rng.sample(range(n*n), m+1)]
    t = sum(abs(a[0]-b[0])+abs(a[1]-b[1]) for a,b in zip(points,points[1:]))
    return f"{n} {m} {k} {t}\n" + "".join(f"{r} {c}\n" for r,c in points)


def parse(text: str) -> dict:
    values = list(map(int,text.split()))
    if len(values)<6: raise ValueError("truncated header")
    n,m,k,t = values[:4]
    if len(values)!=4+2*(m+1): raise ValueError("wrong input length")
    points = list(zip(values[4::2],values[5::2]))
    if any(not (0<=r<n and 0<=c<n) for r,c in points):
        raise ValueError("input point outside board")
    return dict(n=n,m=m,k=k,t=t,start=points[0],goals=points[1:])


def validate_and_score(input_text: str, output_text: str) -> dict:
    """Execute the submitted moves; never trust the adapter's scalar objective."""
    data=parse(input_text); n,m,k,t=(data[z] for z in ('n','m','k','t'))
    lines=[line.split() for line in output_text.splitlines() if line.strip()]
    if len(lines)<k: return dict(valid=False,error="missing initial circles",score=0)
    circles=collections.Counter()
    try:
        for line in lines[:k]:
            if len(line)!=2: raise ValueError("invalid circle line")
            q=tuple(map(int,line))
            if any(v<0 or v>=n for v in q): raise ValueError("circle outside board")
            circles[q]+=1
        p=data['start']; visited=0; operations=0
        for line in lines[k:]:
            operations+=1
            if operations>t: raise ValueError("operation limit exceeded")
            if len(line)==1 and line[0] in ('U','D','L','R'):
                dr,dc={'U':(-1,0),'D':(1,0),'L':(0,-1),'R':(0,1)}[line[0]]
                p=(p[0]+dr,p[1]+dc)
            elif len(line)==3 and line[0]=='J':
                c=(int(line[1]),int(line[2]))
                if circles[c]<=0: raise ValueError("used absent circle")
                circles[c]-=1; circles[p]+=1
                p=(2*c[0]-p[0],2*c[1]-p[1])
            else: raise ValueError("invalid operation")
            if any(v<0 or v>=n for v in p): raise ValueError("move outside board")
            if visited<m and p==data['goals'][visited]: visited+=1
        score=m+t-operations+1 if visited==m else visited+1
        return dict(valid=True,score=score,operations=operations,visited=visited,
                    all_visited=visited==m,walking_cost=t)
    except (ValueError,IndexError) as e:
        return dict(valid=False,error=str(e),score=0)


def main() -> None:
    parser=argparse.ArgumentParser(description=__doc__)
    sub=parser.add_subparsers(dest='command',required=True)
    gen=sub.add_parser('generate'); gen.add_argument('--seed',type=int,default=0)
    gen.add_argument('--output',type=Path)
    check=sub.add_parser('check');check.add_argument('input',type=Path);check.add_argument('output',type=Path)
    args=parser.parse_args()
    if args.command=='generate':
        text=generate(args.seed)
        if args.output: args.output.write_text(text)
        else: print(text,end='')
    else:
        result=validate_and_score(args.input.read_text(),args.output.read_text())
        print(json.dumps(result));raise SystemExit(0 if result['valid'] else 1)

if __name__=='__main__': main()
