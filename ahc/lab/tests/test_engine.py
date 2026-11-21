#!/usr/bin/env python3
"""Independent invariants and regression checks for the shared search engine.

Exercises domain safety, feasibility fallback, deterministic iteration budgets,
best-utility retention, soft wall-time semantics, and malformed CLI budgets.
The test harness is compiled under tests/_build and is not a deliverable binary.
"""
from __future__ import annotations
import json
import subprocess
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
BUILD=ROOT/'tests/_build'
HARNESS=r'''
#include "../../include/search.hpp"
#include <cassert>
#include <climits>
#include <thread>
using namespace ahc;

void valid(const Genome& x,const Schema& s) {
    assert(x.size()==static_cast<size_t>(s.size()));
    for(auto b:s.blocks) {
        for(int j=b.begin;j<b.end;++j) assert(x[j]>=b.lo && x[j]<=b.hi);
        if(b.kind==Kind::Permutation) {
            std::vector<int> values(x.begin()+b.begin,x.begin()+b.end);
            std::sort(values.begin(),values.end());
            for(int j=0;j<b.end-b.begin;++j) assert(values[j]==b.lo+j);
        }
    }
}

class Toy:public Problem {
public:
    std::string name()const override{return "toy";}
    Schema schema()const override{return {{{0,4,Kind::Integer,-7,7,"integer"},
        {4,7,Kind::Categorical,0,4,"category"},{7,15,Kind::Permutation,0,7,"permutation",3}}};}
    Genome initial(std::mt19937_64&)const override{return {-7,7,-7,7,4,3,2,7,6,5,4,3,2,1,0};}
    Evaluation evaluate(const Genome& x)const override {
        valid(x,schema());
        // An explicit hard constraint: parity of the first four genes is even.
        if((x[0]+x[1]+x[2]+x[3])%2) return {};
        double score=1000;
        for(int j=0;j<4;++j)score-=std::abs(x[j]-j);
        for(int j=4;j<7;++j)score-=3*x[j];
        for(int j=7;j<15;++j)score-=std::abs(x[j]-(j-7));
        return {score,score,true};
    }
    void write_solution(const Genome&,std::ostream&)const override{}
};

class SlowInit:public Toy {
public:
    Genome initial(std::mt19937_64& rng)const override{
        std::this_thread::sleep_for(std::chrono::milliseconds(8));return Toy::initial(rng);
    }
};

class Surrogate:public Problem {
public:
    std::string name()const override{return "surrogate";}
    Schema schema()const override{return {{{0,1,Kind::Categorical,0,1,"x"}}};}
    Genome initial(std::mt19937_64&)const override{return {0};}
    Evaluation evaluate(const Genome& x)const override{return {double(x[0]),100.-x[0],true};}
    void write_solution(const Genome&,std::ostream&)const override{}
};

class MinimizeOfficial:public Problem {
public:
    std::string name()const override{return "minimize";}
    bool score_is_maximized()const override{return false;}
    Schema schema()const override{return {{{0,1,Kind::Categorical,0,9,"x"}}};}
    Genome initial(std::mt19937_64&)const override{return {9};}
    Evaluation evaluate(const Genome& x)const override{return {-double(x[0]),double(x[0]),true};}
    void write_solution(const Genome&,std::ostream&)const override{}
};

class RejectEveryChange:public Toy {
public:
    Evaluation evaluate(const Genome& x)const override {
        std::mt19937_64 dummy(0);
        if(x!=Toy::initial(dummy))return {};
        return {1,1,true};
    }
};

int main(int argc,char**argv) {
    std::string mode=argc>1?argv[1]:"normal";
    if(mode=="large-domain") {
        Schema s{{{0,5,Kind::Integer,-2000000000,2000000000,"wide"}}};
        Genome x(5),elite(5,1234567);std::mt19937_64 rng(11);
        for(int i=0;i<20000;++i) {mutate(x,s,i%6,rng,&elite);valid(x,s);}
        std::cout<<"large signed integer ranges preserved\n";return 0;
    }
    if(mode=="soft-deadline") {
        SlowInit p;Options o;o.seconds=0.00001;o.method="adaptive";
        auto r=solve(p,o);assert(r.evaluation.feasible);assert(r.stats.elapsed>=0.007);
        assert(r.stats.proposals==0);
        std::cout<<"soft deadline: initialization took "<<r.stats.elapsed<<" seconds for "<<o.seconds<<" second budget\n";
        return 0;
    }
    if(mode=="surrogate") {
        Surrogate p;Options o;o.method="hc";o.iterations=100;
        auto r=solve(p,o);assert(r.evaluation.score==100.);
        assert(r.evaluation.utility==0.);
        std::cout<<"surrogate: utility "<<r.evaluation.utility<<", official score "<<r.evaluation.score<<", initial 100\n";
        return 0;
    }
    Toy p;std::mt19937_64 rng(123);auto s=p.schema();auto x=p.initial(rng),elite=x;
    for(int i=0;i<120000;++i) {
        mutate(x,s,i%6,rng,&elite);valid(x,s);
        if(i%17==0)elite=x;
    }
    Schema singleton{{{0,1,Kind::Integer,4,4,"constant"},
        {1,2,Kind::Categorical,8,8,"constant_cat"},{2,3,Kind::Permutation,0,0,"single",1}}};
    Genome one{4,8,0};
    for(int i=0;i<600;++i){mutate(one,singleton,i%6,rng,&one);valid(one,singleton);}
    for(auto method:{"hc","sa","adaptive","portfolio"})for(int seed=0;seed<5;++seed) {
        Options o;o.method=method;o.seed=seed;o.iterations=2000;
        auto a=solve(p,o),b=solve(p,o);auto start=p.initial(rng);auto base=p.evaluate(start);
        valid(a.genome,s);assert(a.evaluation.feasible);
        assert(a.evaluation.utility>=base.utility);assert(a.evaluation.score>=base.score);
        assert(a.genome==b.genome);assert(a.evaluation.utility==b.evaluation.utility);
        assert(a.stats.proposals==2000);assert(a.stats.evaluations==b.stats.evaluations);
        assert(a.stats.operator_trials==b.stats.operator_trials);
        assert(a.stats.operator_wins==b.stats.operator_wins);
    }
    RejectEveryChange reject;
    for(auto method:{"hc","sa","adaptive","portfolio"}) {
        Options o;o.method=method;o.iterations=1000;
        auto r=solve(reject,o);assert(r.evaluation.feasible);assert(r.evaluation.score==1.);
        assert(r.genome==reject.initial(rng));
    }
    MinimizeOfficial minimizing;
    for(auto method:{"hc","sa","adaptive","portfolio"}) {
        Options o;o.method=method;o.iterations=1000;
        auto r=solve(minimizing,o);assert(r.evaluation.feasible);
        assert(r.evaluation.score==0.);assert(r.evaluation.utility==0.);
    }
    std::cout<<"120000 mixed-domain and 600 singleton mutations; 20 deterministic/nonregression runs; 4 rejection fallbacks; 4 minimization runs passed\n";
}
'''


def run_checked(command:list[str],expected_nonzero:bool=False,timeout:float=10)->dict:
    try:
        p=subprocess.run(command,input='',text=True,capture_output=True,timeout=timeout)
        okay=p.returncode!=0 if expected_nonzero else p.returncode==0
        return dict(ok=okay,returncode=p.returncode,stdout=p.stdout.strip(),stderr=p.stderr.strip())
    except subprocess.TimeoutExpired:
        return dict(ok=False,error=f'timed out after {timeout}s')


def main()->None:
    BUILD.mkdir(parents=True,exist_ok=True)
    harness=BUILD/'engine_check.cpp';harness.write_text(HARNESS)
    executable=BUILD/'engine_check';cli=BUILD/'ahc-solve-review'
    subprocess.run(['g++','-std=c++17','-O2',str(harness),'-o',str(executable)],check=True)
    subprocess.run(['g++','-std=c++17','-O2',str(ROOT/'src/main.cpp'),'-o',str(cli)],check=True)
    results={}
    for name in ('normal','large-domain','soft-deadline','surrogate'):
        results[name]=run_checked([str(executable),name])
    # A real input is required before solve() can inspect malformed budgets.
    case=ROOT/'data/ahc073/0000.txt'
    if case.exists():
        for value in ('nan','inf'):
            try:
                r=subprocess.run([str(cli),'--problem','ahc073','--seconds',value],
                    input=case.read_text(),text=True,capture_output=True,timeout=1)
                results['reject-seconds-'+value]=dict(ok=r.returncode!=0,returncode=r.returncode,stderr=r.stderr.strip())
            except subprocess.TimeoutExpired:
                results['reject-seconds-'+value]=dict(ok=False,error='non-finite budget hangs')
        try:
            r=subprocess.run([str(cli),'--problem','ahc073','--iterations','-1'],
                input=case.read_text(),text=True,capture_output=True,timeout=1)
            results['reject-negative-iterations']=dict(ok=r.returncode!=0,returncode=r.returncode,stderr=r.stderr.strip())
        except subprocess.TimeoutExpired:
            results['reject-negative-iterations']=dict(ok=False,error='negative iteration budget hangs')
    else:
        results['cli-budget-tests']=dict(ok=False,error='missing data/ahc073/0000.txt')
    for name,result in results.items():print(name,json.dumps(result),flush=True)
    (BUILD/'engine-review-results.json').write_text(json.dumps(results,indent=2)+'\n')
    raise SystemExit(0 if all(result['ok'] for result in results.values()) else 1)


if __name__=='__main__':main()
