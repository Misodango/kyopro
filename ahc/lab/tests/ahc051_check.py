#!/usr/bin/env python3
"""AHC051 correctness-only development checks, restricted to inputs0000..0002."""
import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('ahc051_tools',ROOT/'tools/ahc051.py')
tool=importlib.util.module_from_spec(spec);spec.loader.exec_module(tool)

HARNESS=r'''
#include "ROOT/include/search.hpp"
#include "ROOT/adapters/ahc051.hpp"
#include <fstream>
int main(int argc,char**argv) {
    if(argc<3)return 2;
    auto started=ahc::Clock::now();
    std::ifstream in(argv[1]);ahc::AHC051 p(in);
    ahc::Options o;o.method=argv[2];o.seed=0;o.iterations=1000;
    if(o.method=="mutated") {
        std::mt19937_64 rng(20261121);
        auto x=p.initial(rng),elite=x;
        for(int i=0;i<100;++i)ahc::mutate(x,p.schema(),i%6,rng,&elite);
        auto e=p.evaluate(x);
        std::cerr<<"{\"score\":"<<std::fixed<<std::setprecision(0)<<e.score
                 <<",\"valid\":"<<(e.feasible?"true":"false")<<"}\n";
        p.write_solution(x,std::cout);
    } else {
        auto result=ahc::solve(p,o,started);
        ahc::write_stats(p,o,result,std::cerr);
        p.write_solution(result.genome,std::cout);
    }
}
'''.replace('ROOT',str(ROOT))


def expect(text,output,valid,score=None,reason=None):
    result=tool.validate_and_score(text,output)
    assert result['valid']==valid,result
    if score is not None:assert result['score']==score,result
    if reason is not None:assert reason in result.get('error',''),result


def test_checker():
    simple='2 1 1\n10000 2500\n10000 7500\n5000 5000\n0.8 0.2\n'
    expect(simple,'0 1\n2\n0 0 1\n',True,200000000)
    expect(simple,'1 0\n2\n0 0 1\n',True,800000000)
    expect(simple,'0 1\n2\n0 0 0\n',True,500000000)
    expect(simple,'0 1\n0\n-1\n',True,500000000)
    expect(simple,'0 0\n2\n0 0 1\n',False,reason='permutation')
    expect(simple,'0 1\n2\n-1\n',False,reason='uninstalled')
    expect(simple,'0 1\n2\n0 2 1\n',False,reason='cycle')
    expect(simple,'0 1\n2\n1 0 1\n',False,reason='type')
    expect(simple,'0 1\n2\n0 0 1\n42\n',False,reason='extra')
    disconnected='2 2 1\n10000 2500\n10000 7500\n5000 2500\n5000 7500\n0.8 0.2\n'
    expect(disconnected,'0 1\n0\n0 3 3\n0 2 2\n',False,reason='cycle')
    crossing='2 2 1\n2000 8000\n8000 8000\n2000 2000\n8000 2000\n0.8 0.2\n'
    expect(crossing,'0 1\n2\n0 1 3\n0 0 0\n',False,reason='intersect')
    touching='2 2 1\n9000 5000\n6000 8000\n3000 5000\n6000 5000\n0.8 0.2\n'
    expect(touching,'0 1\n2\n0 0 3\n0 1 1\n',False,reason='intersect')
    shared='2 1 1\n10000 5000\n8000 5000\n5000 5000\n0.8 0.2\n'
    expect(shared,'0 1\n2\n0 0 1\n',True,200000000)
    diamond='2 3 1\n8000 5000\n10000 5000\n3000 5000\n5000 7000\n5000 3000\n0.8 0.2\n'
    expect(diamond,'0 1\n2\n0 3 4\n0 0 1\n0 0 1\n',True,200000000)
    return 14


def main():
    units=test_checker();rows=[]
    with tempfile.TemporaryDirectory() as directory:
        directory=Path(directory);source=directory/'probe.cpp';exe=directory/'probe'
        source.write_text(HARNESS)
        subprocess.run(['g++','-std=c++17','-O2',str(source),'-o',str(exe)],check=True)
        for case in range(3):
            path=ROOT/'data/ahc051'/f'{case:04d}.txt';text=path.read_text()
            for method in ('baseline','mutated','portfolio'):
                proc=subprocess.run([str(exe),str(path),method],capture_output=True,text=True,check=True,timeout=15)
                stats=json.loads(proc.stderr)
                actual=tool.validate_and_score(text,proc.stdout)
                assert actual['valid'] and stats['valid'],(path,method,actual,stats)
                assert stats['score']==actual['score'],(path,method,actual,stats)
                rows.append(dict(case=case,method=method,score=actual['score'],
                                 installed_sorters=actual['installed_sorters'],
                                 reachable_processors=actual['reachable_processors'],
                                 elapsed=stats.get('elapsed')))
    print(json.dumps(dict(checker_unit_cases=units,development_replays=len(rows),
                         heldout_inputs_read=False,results=rows),indent=2))


if __name__=='__main__':main()
