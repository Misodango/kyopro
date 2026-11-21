#!/usr/bin/env python3
"""Cross-check every emitted operation with an independent Python simulator."""
import importlib.util
import subprocess
import tempfile
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('ahc073_tools',ROOT/'tools/ahc073.py')
tools=importlib.util.module_from_spec(spec);spec.loader.exec_module(tools)

def main():
    with tempfile.TemporaryDirectory() as temp:
        temp=Path(temp); exe=temp/'check073'
        subprocess.run(['g++','-std=c++17','-O2',str(ROOT/'tests/ahc073_harness.cpp'),'-o',str(exe)],check=True)
        count=0
        for seed in range(20):
            data=tools.generate(seed); f=temp/'in.txt';f.write_text(data)
            for random_genome in (False,True):
                cmd=[str(exe),str(f),str(seed)]
                if random_genome:cmd.append('random')
                result=subprocess.run(cmd,text=True,capture_output=True,check=True)
                predicted,feasible=result.stderr.split()
                actual=tools.validate_and_score(data,result.stdout)
                assert actual['valid'] and actual['all_visited'],actual
                assert feasible=='1' and float(predicted)==actual['score'],(predicted,actual)
                count+=1
        # A departure clamped to the reflection-feasible interval minimizes the
        # two Manhattan walks for a single jump. Check all 1D small coordinates.
        for n in range(2,10):
            for p in range(n):
                for g in range(n):
                    for c in range(n):
                        lo=max(0,2*c-n+1);hi=min(n-1,2*c)
                        q=max(lo,min(hi,p))
                        cost=abs(p-q)+abs(2*c-q-g)
                        optimum=min(abs(p-x)+abs(2*c-x-g) for x in range(lo,hi+1))
                        assert cost==optimum,(n,p,g,c,cost,optimum)
        print(f'AHC073: {count} full output replays matched; one-jump formula exhaustive n=2..9 passed.')

if __name__=='__main__':main()
