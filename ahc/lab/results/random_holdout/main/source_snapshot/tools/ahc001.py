"""Independent AHC001 output validator and synthetic (non-Rust-seed-equivalent) generator."""
import math
import random

def generate(seed: int) -> str:
    r = random.Random(seed)
    n = int(50 * 4 ** r.random() + .5)
    points = r.sample(range(10000 * 10000), n)
    cuts = [0] + sorted(r.sample(range(1, 100000000), n-1)) + [100000000]
    return str(n) + '\n' + ''.join(f'{p//10000} {p%10000} {cuts[i+1]-cuts[i]}\n' for i,p in enumerate(points))

def check(input_text: str, output_text: str) -> dict:
    try:
        a = list(map(int, input_text.split())); n=a[0]
        if len(a) != 1+3*n: raise ValueError('input size')
        p = [a[1+3*i:4+3*i] for i in range(n)]
        v = list(map(int, output_text.split()))
        if len(v) != 4*n: raise ValueError('expected exactly 4*n rectangle coordinates')
        rs = [v[4*i:4*i+4] for i in range(n)]
        sat = 0.
        for i,(left,bottom,right,top) in enumerate(rs):
            if not(0<=left<right<=10000 and 0<=bottom<top<=10000): raise ValueError('rectangle bounds')
            for l,b,r,t in rs[:i]:
                if max(left,l)<min(right,r) and max(bottom,b)<min(top,t): raise ValueError('overlapping rectangles')
            x,y,desired=p[i]
            if left<=x<right and bottom<=y<top:
                area=(right-left)*(top-bottom)
                ratio=min(area,desired)/max(area,desired)
                sat+=1-(1-ratio)**2
        return {'valid':True, 'score':math.floor(1e9*sat/n+.5), 'satisfaction':sat/n}
    except (ValueError,IndexError) as e:
        return {'valid':False,'score':0,'error':str(e)}

validate_and_score = check
