#include "../adapters/ahc004_order.hpp"
#include <chrono>
#include <fstream>
#include <iomanip>
#include <sstream>

int main(int argc,char** argv) {
    if(argc!=5)return 2;
    std::ifstream a(argv[1]),b(argv[1]);
    ahc::AHC004 raw(a);ahc::AHC004Order order(b);
    int mode=std::stoi(argv[2]);std::mt19937_64 rng(12345);
    auto raw_x=raw.initial(rng),x=order.initial(rng);
    std::ostringstream raw_initial,order_initial;
    raw.write_solution(raw_x,raw_initial);order.write_solution(x,order_initial);
    if(raw_initial.str()!=order_initial.str())return 3;
    if(raw.evaluate(raw_x).score!=order.evaluate(x).score)return 4;
    if(mode==1)std::shuffle(x.begin(),x.end(),rng);
    if(mode==2)for(int i=0;i<10;++i)std::swap(x[ahc::randint(rng,0,x.size()-1)],x[ahc::randint(rng,0,x.size()-1)]);
    int repeats=std::stoi(argv[3]);
    auto started=std::chrono::steady_clock::now();
    ahc::Evaluation ev;
    for(int i=0;i<repeats;++i)ev=order.evaluate(x);
    double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
    std::ofstream out(argv[4]);order.write_solution(x,out);
    std::cout<<std::setprecision(17)<<ev.score<<' '<<ev.feasible<<' '<<elapsed/repeats<<'\n';
}
