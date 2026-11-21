#include "../adapters/ahc073.hpp"
#include <fstream>
#include <iomanip>
int main(int argc,char** argv) {
    if(argc<3) return 2;
    std::ifstream in(argv[1]); ahc::AHC073 p(in);
    std::mt19937_64 rng(std::stoull(argv[2]));
    auto x=p.initial(rng);
    if(argc>3) for(auto b:p.schema().blocks)
        for(int j=b.begin;j<b.end;++j) x[j]=ahc::randint(rng,b.lo,b.hi);
    auto e=p.evaluate(x);
    std::cerr<<std::setprecision(17)<<e.score<<' '<<e.feasible<<'\n';
    p.write_solution(x,std::cout);
}
