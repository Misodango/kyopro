#include "../adapters/ahc041.hpp"
#include "../include/search.hpp"
#include <fstream>

int main(int argc,char** argv) {
    if(argc<5)return 2;
    std::ifstream input(argv[1]);ahc::AHC041 problem(input);
    std::mt19937_64 rng(std::stoull(argv[3]));
    auto genome=problem.initial(rng);
    std::string mode=argv[2];
    if(mode=="random")std::shuffle(genome.begin(),genome.end(),rng);
    else if(mode=="mutated")for(int i=0;i<50;++i)
        ahc::mutate(genome,problem.schema(),i%5,rng);
    else if(mode=="malformed")genome[1]=genome[0];
    else if(mode!="initial") {
        ahc::Options options;options.method=mode;options.iterations=5000;
        options.seed=std::stoull(argv[3]);
        auto result=ahc::solve(problem,options);
        genome=std::move(result.genome);
    }
    auto evaluation=problem.evaluate(genome);
    if(evaluation.feasible) {
        std::ofstream output(argv[4]);problem.write_solution(genome,output);
    }
    std::cout<<evaluation.score<<" "<<evaluation.feasible<<'\n';
}
