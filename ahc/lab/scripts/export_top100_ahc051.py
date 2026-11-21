#!/usr/bin/env python3
"""Expand the reusable assignment header into one AtCoder submission file."""
from pathlib import Path
import argparse
ROOT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--out',type=Path,default=ROOT/'submissions/top100_ahc051.cpp')
a=p.parse_args()
s=(ROOT/'specialized/ahc051.cpp').read_text()
marker='#include "../include/assignment.hpp"'
if s.count(marker)!=1:raise SystemExit('Expected exactly one assignment include')
header=(ROOT/'include/assignment.hpp').read_text().replace('#pragma once\n','')
s=s.replace(marker,'// BEGIN reusable assignment.hpp\n'+header+'// END reusable assignment.hpp')
a.out.parent.mkdir(parents=True,exist_ok=True)
a.out.write_text(s)
print(a.out.resolve())
