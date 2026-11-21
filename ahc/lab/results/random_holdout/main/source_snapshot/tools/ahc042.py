"""AHC042 independent full-move replay checker.

Matches the official task and tools' parse_output/compute_score_details.
Losing Fuku or leaving Oni is a scored incomplete solution, not illegal syntax.
"""
from __future__ import annotations
import argparse
import json
from pathlib import Path


def check(input_text: str, output_text: str) -> dict:
    try:
        tokens=input_text.split()
        if not tokens:
            raise ValueError('empty input')
        n=int(tokens[0])
        if n<1 or len(tokens)!=n+1 or any(len(s)!=n for s in tokens[1:]):
            raise ValueError('invalid board dimensions')
        if any(c not in '.xo' for row in tokens[1:] for c in row):
            raise ValueError('invalid board character')
        board=[list(s) for s in tokens[1:]]
        if sum(row.count('x') for row in board)!=2*n or sum(row.count('o') for row in board)!=2*n:
            raise ValueError('expected exactly 2N Oni and 2N Fuku')
        out=output_text.split()
        if len(out)%2:
            raise ValueError('incomplete operation')
        count=len(out)//2
        if count>4*n*n:
            raise ValueError('too many operations')
        for offset in range(0,len(out),2):
            direction=out[offset];line=int(out[offset+1])
            if direction not in ['L','R','U','D'] or not 0<=line<n:
                raise ValueError('invalid direction or line index')
            if direction=='L':
                board[line]=board[line][1:]+['.']
            elif direction=='R':
                board[line]=['.']+board[line][:-1]
            elif direction=='U':
                for r in range(n-1):board[r][line]=board[r+1][line]
                board[-1][line]='.'
            else:
                for r in range(n-1,0,-1):board[r][line]=board[r-1][line]
                board[0][line]='.'
        remaining=sum(row.count('x') for row in board)
        lost=2*n-sum(row.count('o') for row in board)
        solved=remaining==0 and lost==0
        score=8*n*n-count if solved else 4*n*n-n*(remaining+lost)
        return {'valid':True,'score':score,'operations':count,'remaining_oni':remaining,
                'removed_fuku':lost,'solved':solved}
    except (ValueError,IndexError) as exc:
        return {'valid':False,'score':0,'error':str(exc)}


validate_and_score=check


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--input',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    print(json.dumps(check(args.input.read_text(),args.output.read_text())))
