"""Independent AHC041 parent-array validator and exact official score.

Based on the public statement and official tools' parse_output/compute_score.
It validates output structure directly; it does not use the C++ greedy decoder.
"""
from __future__ import annotations
import argparse
import json
from pathlib import Path


def check(input_text: str, output_text: str) -> dict:
    try:
        data=list(map(int,input_text.split()))
        if len(data)<3:
            raise ValueError('missing input dimensions')
        n,m,h=data[:3]
        if n<1 or m<0 or h<0 or len(data)!=3+n+2*m+2*n:
            raise ValueError('invalid input length/dimensions')
        beauty=data[3:3+n]
        if any(a<1 for a in beauty):
            raise ValueError('invalid beauty')
        edges=set()
        for offset in range(3+n,3+n+2*m,2):
            u,v=data[offset:offset+2]
            if not (0<=u<n and 0<=v<n and u!=v):
                raise ValueError('invalid input edge')
            edges.add((min(u,v),max(u,v)))
        outputs=list(map(int,output_text.split()))
        if not outputs or len(outputs)%n:
            raise ValueError('output must contain one or more complete parent arrays')
        if any(p < -1 or p >= n for p in outputs):
            raise ValueError('parent index outside -1..N-1')
        parents=outputs[-n:]
        children=[[] for _ in range(n)]
        roots=[]
        for v,p in enumerate(parents):
            if p==-1:
                roots.append(v)
            elif (min(v,p),max(v,p)) not in edges:
                raise ValueError(f'parent edge ({v},{p}) not in graph')
            else:
                children[p].append(v)
        depth=[-1]*n
        stack=[(v,0) for v in roots]
        while stack:
            v,d=stack.pop()
            if depth[v]>=0:
                raise ValueError('cycle/repeated vertex')
            if d>h:
                raise ValueError(f'height exceeds H at vertex {v}')
            depth[v]=d
            stack.extend((u,d+1) for u in children[v])
        if any(d<0 for d in depth):
            raise ValueError('a component is not a rooted tree (cycle)')
        score=1+sum((d+1)*a for d,a in zip(depth,beauty))
        return {'valid':True,'score':score,'roots':len(roots),
                'max_depth':max(depth),'mean_depth':sum(depth)/n,
                'all_root_score':1+sum(beauty),
                'loose_upper_bound':1+(h+1)*sum(beauty)}
    except (ValueError,IndexError) as exc:
        return {'valid':False,'score':0,'error':str(exc)}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--input',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    args=p.parse_args()
    print(json.dumps(check(args.input.read_text(),args.output.read_text())))
