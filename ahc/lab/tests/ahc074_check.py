#!/usr/bin/env python3
import importlib.util
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('ahc074_tools',ROOT/'tools/ahc074.py')
tools=importlib.util.module_from_spec(spec);spec.loader.exec_module(tools)

def main():
    for seed in range(5):
        text=tools.generate(seed);data=tools.parse(text)
        output=tools.solve_local(text,'bitflip');result=tools.validate_and_score(text,output)
        patterns=data['patterns'];requests=data['requests']
        expected=patterns[requests[0]].count('1')+sum(
            sum(a!=b for a,b in zip(patterns[previous],patterns[current]))
            for previous,current in zip(requests,requests[1:]))
        assert result['valid'] and result['mistakes']==0,result
        assert result['score']==result['operations']==expected,(result,expected)
    # The small official illustrative transcript must replay exactly.
    text='4 3 4 3\n1001\n1100\n0011\n0110\n0\n1\n2\n'
    output='10.1\n1100\n0.1.\n0\n1\n0 2\n1\n1 2\n'
    assert tools.validate_and_score(text,output)==dict(valid=True,score=2,mistakes=0,operations=2,requests=3)
    # First design paper1 is hidden at every window under paper0: reject it.
    invalid='10.1\n1100\n0.1.\n1\n2 0\n0\n0\n'
    assert not tools.validate_and_score(text,invalid)['valid']
    # Causality: equal public input and equal request prefix => same transcript prefix.
    data=tools.parse(tools.generate(13))
    policy_a=tools.BitFlipPolicy(data['n'],data['k'],data['patterns'])
    policy_b=tools.BitFlipPolicy(data['n'],data['k'],data['patterns'])
    assert policy_a.design==policy_b.design
    for request in data['requests'][:80]:assert policy_a.act(request)==policy_b.act(request)
    print('AHC074: 5 full bitflip replays, official small transcript, visibility rejection, causal-prefix checks passed.')

if __name__=='__main__':main()
