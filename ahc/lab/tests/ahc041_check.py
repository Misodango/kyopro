#!/usr/bin/env python3
"""Meaningful legality/scorer checks for the AHC041 representation."""
from pathlib import Path
import importlib.util
import json
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('ahc041',ROOT/'tools/ahc041.py')
module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
check=module.check


def main():
    toy='4 3 2\n1 2 3 4\n0 1\n1 2\n2 3\n0 0\n1 0\n2 0\n3 0\n'
    assert check(toy,'-1 0 1 -1')['score']==19
    assert check(toy,'-1 -1 -1 -1')['score']==11
    assert check(toy,'-1 -1 -1 -1\n-1 0 1 -1')['score']==19
    for invalid in ['1 0 -1 -1','-1 0 1 2','-1 0 0 -1','-1 0 1','-1 0 1 4','']:
        assert not check(toy,invalid)['valid'],invalid
    with tempfile.TemporaryDirectory(prefix='ahc041-check-') as tmp:
        tmp=Path(tmp);binary=tmp/'probe'
        subprocess.run(['g++','-std=c++17','-O2',str(ROOT/'tests/ahc041_probe.cpp'),'-o',str(binary)],check=True)
        count=0
        for path in sorted((ROOT/'data/ahc041').glob('*.txt'))[:10]:
            for mode in ['initial','random','mutated','hc']:
                output=tmp/'output.txt'
                result=subprocess.check_output([str(binary),str(path),mode,'41',str(output)],text=True).split()
                external=check(path.read_text(),output.read_text())
                assert external['valid'],external
                assert int(float(result[0]))==external['score'],(result,external)
                assert result[1]=='1'
                count+=1
        malformed=subprocess.check_output([str(binary),str(path),'malformed','41',str(output)],text=True).split()
        assert malformed[1]=='0'
    print(json.dumps({'toy_legality_cases':9,'official_differential_checks':count,'malformed_genome_rejected':True}))


if __name__=='__main__':
    main()
