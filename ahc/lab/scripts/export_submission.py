#!/usr/bin/env python3
"""Produce one C++17 file with the generic engine and the requested adapter."""
import argparse
from pathlib import Path
import re

root=Path(__file__).resolve().parents[1]

def expand(path,seen):
    path=path.resolve()
    if path in seen:return ''
    seen.add(path)
    text=path.read_text()
    text=re.sub(r'^#pragma once\s*\n','',text,flags=re.M)
    return re.sub(r'^#include "([^"]+)"\s*$',lambda m:expand(path.parent/m[1],seen),text,flags=re.M)

def main():
    ap=argparse.ArgumentParser();ap.add_argument('problem');ap.add_argument('--seconds',type=float,default=1.85)
    ap.add_argument('--method',choices=['hc','sa','adaptive','portfolio'],default='portfolio');ap.add_argument('--out',type=Path,required=True)
    a=ap.parse_args();p=root/'adapters'/f'{a.problem}.hpp'
    if not p.exists():raise SystemExit('unsupported problem')
    seen=set();source=expand(root/'include/search.hpp',seen)+'\n'+expand(p,seen)
    class_name='AHC004Order' if a.problem=='ahc004_order' else a.problem.upper()
    source+=f'''\nint main() {{
    std::ios::sync_with_stdio(false); std::cin.tie(nullptr);
    auto started=ahc::Clock::now();
    ahc::{class_name} problem(std::cin);
    ahc::Options options; options.method="{a.method}"; options.seconds={a.seconds};
    auto result=ahc::solve(problem,options,started);
    problem.write_solution(result.genome,std::cout);
}}\n'''
    a.out.parent.mkdir(parents=True,exist_ok=True);a.out.write_text(source)
    print(a.out)

if __name__=='__main__':main()
