#!/usr/bin/env python3
"""Causal AHC074 policies and independent legal-move replay.

This is an ONLINE baseline, not a generic offline optimizer. Policies receive
the public pattern catalogue and only the current request. The hidden request
sequence is retained by the tester, never passed into a policy constructor.
Official rules: https://atcoder.jp/contests/ahc074/tasks/ahc074_a
"""
from __future__ import annotations
import argparse
import json
import random
import sys
from pathlib import Path


def generate(seed: int) -> str:
    """Distribution-faithful Python generator; not official seed compatibility."""
    rng=random.Random(seed); patterns=[];seen=set()
    while len(patterns)<256:
        ones=set(rng.sample(range(64),32))
        s=''.join('1' if j in ones else '0' for j in range(64))
        if s not in seen: patterns.append(s);seen.add(s)
    requests=[rng.randrange(256)]
    for _ in range(1023):
        a=rng.randrange(255);requests.append(a+(a>=requests[-1]))
    return '64 192 256 1024\n'+'\n'.join(patterns)+'\n'+'\n'.join(map(str,requests))+'\n'


def parse(text: str) -> dict:
    parts=text.split();n,k,p,r=map(int,parts[:4])
    if len(parts)!=4+p+r: raise ValueError('wrong tester input length')
    patterns=parts[4:4+p];requests=list(map(int,parts[4+p:]))
    if any(len(s)!=n or set(s)-{'0','1'} for s in patterns):
        raise ValueError('invalid barcode')
    if any(a<0 or a>=p for a in requests):raise ValueError('request out of range')
    return dict(n=n,k=k,p=p,r=r,patterns=patterns,requests=requests)


class BitFlipPolicy:
    """Two single-window papers per bit; move exposed old bit to the bottom."""
    def __init__(self,n:int,k:int,patterns:list[str]):
        if k<2*n:raise ValueError('bit-flip construction needs K >= 2N')
        self.n=n;self.k=k;self.patterns=tuple(patterns)
        self.bits=['0']*n;self.visible=[2*j for j in range(n)]
        self.design=[]
        for j in range(n):
            self.design.append('.'*j+'0'+'.'*(n-j-1))
            self.design.append('.'*j+'1'+'.'*(n-j-1))
        self.design+=['.'*n]*(k-2*n)
    def act(self,request:int)->list[tuple[int,int]]:
        target=self.patterns[request];ops=[]
        for j in range(self.n):
            if self.bits[j]!=target[j]:
                ops.append((self.visible[j],self.k-1));self.visible[j]^=1
                self.bits[j]=target[j]
        return ops


class SamplePolicy:
    """The official sample's full-barcode cyclic rotation baseline."""
    def __init__(self,n:int,k:int,patterns:list[str]):
        if len(patterns)<k:raise ValueError('sample construction needs P >= K')
        self.n=n;self.k=k;self.patterns=tuple(patterns)
        self.design=list(patterns[:k]);self.top=0
    def act(self,request:int)->list[tuple[int,int]]:
        count=(request-self.top)%self.k if request<self.k else 0
        ops=[]
        for _ in range(count):
            ops.append((self.top,self.k-1));self.top=(self.top+1)%self.k
        return ops


POLICIES={'bitflip':BitFlipPolicy,'sample':SamplePolicy}


def solve_local(input_text:str,policy_name:str='bitflip')->str:
    """Local tester orchestration. Future requests are not exposed to policy."""
    data=parse(input_text)
    policy=POLICIES[policy_name](data['n'],data['k'],data['patterns'])
    lines=list(policy.design)
    for request in data['requests']:
        ops=policy.act(request);lines.append(str(len(ops)))
        lines.extend(f'{k} {d}' for k,d in ops)
    return '\n'.join(lines)+'\n'


def validate_and_score(input_text:str,output_text:str)->dict:
    """Replay visibility, order insertion, outputs, and the exact 2KE+T score."""
    data=parse(input_text);n,k,r=(data[x] for x in ('n','k','r'))
    tokens=output_text.split();index=0
    try:
        if len(tokens)<k:raise ValueError('missing paper designs')
        designs=tokens[:k];index=k;opaque=[];black=[]
        for s in designs:
            if len(s)!=n or set(s)-{'0','1','.'}:raise ValueError('invalid paper design')
            opaque.append(sum((ch!='.')<<j for j,ch in enumerate(s)))
            black.append(sum((ch=='1')<<j for j,ch in enumerate(s)))
        order=list(range(k));mistakes=0;total=0;mask=(1<<n)-1
        for round_id,request in enumerate(data['requests']):
            if index>=len(tokens):raise ValueError('missing request response')
            moves=int(tokens[index]);index+=1
            if moves<0 or moves>2*k:raise ValueError('per-request move limit exceeded')
            total+=moves
            for _ in range(moves):
                if index+2>len(tokens):raise ValueError('truncated operation')
                paper,depth=map(int,tokens[index:index+2]);index+=2
                if not(0<=paper<k and 0<=depth<k):raise ValueError('invalid move index')
                covered=0;position=0
                for position,other in enumerate(order):
                    if other==paper:break
                    covered|=opaque[other]
                if not(opaque[paper]&(~covered)&mask):
                    raise ValueError(f'round {round_id}: moved invisible paper {paper}')
                order.pop(position);order.insert(depth,paper)
            covered=0;display=0
            for paper in order:
                display|=black[paper]&~covered
                covered|=opaque[paper]
                if covered==mask:break
            expected=sum((ch=='1')<<j for j,ch in enumerate(data['patterns'][request]))
            mistakes+=display!=expected
        if index!=len(tokens):raise ValueError('extra output after final request')
        return dict(valid=True,score=2*k*mistakes+total,mistakes=mistakes,
                    operations=total,requests=r)
    except (ValueError,IndexError) as e:
        return dict(valid=False,score=None,error=str(e))


def interactive(policy_name:str='bitflip')->None:
    """Actual reactive protocol: reads one order only after previous flush."""
    header=sys.stdin.readline()
    if not header:return
    n,k,p,r=map(int,header.split())
    patterns=[sys.stdin.readline().strip() for _ in range(p)]
    policy=POLICIES[policy_name](n,k,patterns)
    print('\n'.join(policy.design),flush=True)
    for _ in range(r):
        line=sys.stdin.readline()
        if not line:return
        request=int(line)
        if request==-1:return
        ops=policy.act(request)
        print(len(ops))
        for paper,depth in ops:print(paper,depth)
        sys.stdout.flush()


def main()->None:
    parser=argparse.ArgumentParser(description=__doc__)
    sub=parser.add_subparsers(dest='command',required=True)
    gen=sub.add_parser('generate');gen.add_argument('--seed',type=int,default=0)
    solve=sub.add_parser('solve');solve.add_argument('--policy',choices=POLICIES,default='bitflip')
    local=sub.add_parser('local');local.add_argument('input',type=Path)
    local.add_argument('--policy',choices=POLICIES,default='bitflip')
    check=sub.add_parser('check');check.add_argument('input',type=Path);check.add_argument('output',type=Path)
    args=parser.parse_args()
    if args.command=='generate':print(generate(args.seed),end='')
    elif args.command=='solve':interactive(args.policy)
    elif args.command=='local':print(solve_local(args.input.read_text(),args.policy),end='')
    else:
        result=validate_and_score(args.input.read_text(),args.output.read_text())
        print(json.dumps(result));raise SystemExit(0 if result['valid'] else 1)

if __name__=='__main__':main()
