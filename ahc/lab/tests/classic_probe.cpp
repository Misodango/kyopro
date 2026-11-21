#include "../adapters/ahc004.hpp"
#include "../adapters/ahc006.hpp"
#include "../adapters/ahc009.hpp"
#include "../adapters/ahc012.hpp"
#include <fstream>
#include <iomanip>

// Scorer differential-test helper; not used by the optimization engine.
int main(int argc,char** argv) {
    if(argc!=6) return 2;
    std::string contest=argv[1];std::ifstream in(argv[2]);
    std::unique_ptr<ahc::Problem> p;
    if(contest=="ahc004")p=std::make_unique<ahc::AHC004>(in);
    else if(contest=="ahc006")p=std::make_unique<ahc::AHC006>(in);
    else if(contest=="ahc009")p=std::make_unique<ahc::AHC009>(in);
    else if(contest=="ahc012")p=std::make_unique<ahc::AHC012>(in);
    else return 3;
    int mode=std::stoi(argv[3]);std::mt19937_64 rng(std::stoull(argv[4]));
    auto genome=p->initial(rng);
    for(const auto& b:p->schema().blocks) {
        if(mode==1) {
            if(b.kind==ahc::Kind::Permutation)std::shuffle(genome.begin()+b.begin,genome.begin()+b.end,rng);
            else for(int i=b.begin;i<b.end;++i)genome[i]=ahc::randint(rng,b.lo,b.hi);
        } else if(mode==2) {
            for(int k=0;k<15;++k) {
                int a=ahc::randint(rng,b.begin,b.end-1);
                if(b.kind==ahc::Kind::Permutation)std::swap(genome[a],genome[ahc::randint(rng,b.begin,b.end-1)]);
                else genome[a]=ahc::randint(rng,b.lo,b.hi);
            }
        }
    }
    auto ev=p->evaluate(genome);
    std::ofstream out(argv[5]);p->write_solution(genome,out);
    std::cout<<std::setprecision(17)<<ev.score<<" "<<ev.feasible<<"\n";
}
