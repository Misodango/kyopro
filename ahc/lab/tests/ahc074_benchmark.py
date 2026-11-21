#!/usr/bin/env python3
"""Compare two causal baseline policies on official bundled AHC074 instances."""
import argparse
import importlib.util
import json
import statistics
import time
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('ahc074_tools',ROOT/'tools/ahc074.py')
tools=importlib.util.module_from_spec(spec);spec.loader.exec_module(tools)

def main():
    parser=argparse.ArgumentParser();parser.add_argument('--input-dir',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True);args=parser.parse_args()
    records=[]
    for source in sorted(args.input_dir.glob('*.txt')):
        text=source.read_text()
        for name in ('sample','bitflip'):
            begin=time.perf_counter();output=tools.solve_local(text,name)
            elapsed=time.perf_counter()-begin
            result=tools.validate_and_score(text,output)
            assert result['valid'],(source.name,name,result)
            records.append(dict(instance=source.stem,method=name,seconds=elapsed,**result))
    methods={}
    for name in ('sample','bitflip'):
        rows=[row for row in records if row['method']==name]
        methods[name]=dict(cases=len(rows),mean_score=statistics.mean(r['score'] for r in rows),
                           mean_mistakes=statistics.mean(r['mistakes'] for r in rows),
                           mean_operations=statistics.mean(r['operations'] for r in rows),
                           mean_seconds=statistics.mean(r['seconds'] for r in rows),
                           all_valid=all(r['valid'] for r in rows))
    result=dict(problem='ahc074',data='official tools archive bundled input files',
                archive='https://img.atcoder.jp/ahc074/YAAu43G9.zip',
                archive_sha256='ddd4c54f24cc393cf20d90cdac3fd0cadad91daa29320c032c40f9b9ead6a780',
                note='Causal rule-based policy comparison; no generic optimization and no rank claims.',
                methods=methods,records=records)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(methods,indent=2))

if __name__=='__main__':main()
