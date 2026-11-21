#!/usr/bin/env python3
"""Replay correctness checks, restricted to official development inputs 0000-0002."""
from pathlib import Path
import importlib.util
import json
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('ahc042',ROOT/'tools/ahc042.py')
checker=importlib.util.module_from_spec(spec);spec.loader.exec_module(checker)

HARNESS=r'''
#include "ADAPTER"
#include "SEARCH"
#include <fstream>
#include <iomanip>
int main(int argc,char** argv) {
    if(argc!=5)return 2;
    std::ifstream input(argv[1]);ahc::AHC042 problem(input);
    std::mt19937_64 rng(std::stoull(argv[3]));auto x=problem.initial(rng);
    std::string mode=argv[2];
    if(mode=="random")for(auto b:problem.schema().blocks) {
        if(b.kind==ahc::Kind::Permutation)std::shuffle(x.begin()+b.begin,x.begin()+b.end,rng);
        else for(int j=b.begin;j<b.end;++j)x[j]=ahc::randint(rng,b.lo,b.hi);
    }
    else if(mode=="mutated")for(int k=0;k<100;++k)ahc::mutate(x,problem.schema(),k%5,rng);
    else if(mode=="portfolio") {
        ahc::Options options;options.method="portfolio";options.iterations=2000;
        options.seed=std::stoull(argv[3]);x=ahc::solve(problem,options).genome;
    }
    else if(mode=="malformed")x[1]=x[0];
    auto e=problem.evaluate(x);
    if(e.feasible){std::ofstream output(argv[4]);problem.write_solution(x,output);}
    std::cout<<std::setprecision(17)<<e.score<<" "<<e.feasible<<"\n";
}
'''


def main():
    toy='4\nxxxx\nxxxx\noooo\noooo\n'
    for text,score,solved,lost in [('',32,False,0),('L 0\n',36,False,0),
                                   ('U 0\n',36,False,0),('R 0\n',36,False,0),
                                   ('D 0\n',28,False,1),
                                   ('L 0\n'*4+'L 1\n'*4,120,True,0)]:
        result=checker.check(toy,text)
        assert result['valid'] and result['score']==score and result['solved']==solved and result['removed_fuku']==lost,result
    for invalid in ['Q 0','L 4','L -1','L','L 0.5','L 0\n'*65]:
        assert not checker.check(toy,invalid)['valid'],invalid
    with tempfile.TemporaryDirectory(prefix='ahc042-check-') as directory:
        tmp=Path(directory);source=tmp/'probe.cpp';binary=tmp/'probe';output=tmp/'solution.txt'
        source.write_text(HARNESS.replace('ADAPTER',str(ROOT/'adapters/ahc042.hpp')).replace('SEARCH',str(ROOT/'include/search.hpp')))
        subprocess.run(['g++','-std=c++17','-O2',str(source),'-o',str(binary)],check=True)
        checked=0
        for case in range(3):
            path=ROOT/'data/ahc042'/f'{case:04d}.txt'
            for mode,seeds in [('initial',[0]),('random',range(10)),('mutated',range(10)),('portfolio',[0])]:
                for seed in seeds:
                    internal=subprocess.check_output([str(binary),str(path),mode,str(seed),str(output)],text=True).split()
                    replay=checker.check(path.read_text(),output.read_text())
                    assert replay['valid'] and replay['solved'],replay
                    assert replay['removed_fuku']==0 and replay['remaining_oni']==0
                    assert int(float(internal[0]))==replay['score'],(internal,replay)
                    assert internal[1]=='1'
                    checked+=1
            malformed=subprocess.check_output([str(binary),str(path),'malformed','0',str(output)],text=True).split()
            assert malformed[1]=='0'
    print(json.dumps({'toy_cases':12,'official_cases':['0000','0001','0002'],
                      'full_replay_score_checks':checked,'malformed_genomes_rejected':3,
                      'holdout_cases_read':0}))


if __name__=='__main__':main()
