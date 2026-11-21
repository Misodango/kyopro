#include "../include/search.hpp"
#include "../adapters/ahc028_v2.hpp"
#include <iomanip>

int main(int argc,char** argv){
    using namespace ahc;
    std::ios::sync_with_stdio(false);std::cin.tie(nullptr);
    auto started=Clock::now();Options o;o.seconds=1.8;o.seed=0;o.method="portfolio";
    try{
        for(int i=1;i<argc;++i){std::string key=argv[i];if(i+1==argc)throw std::runtime_error("missing option");std::string value=argv[++i];if(key=="--seconds")o.seconds=std::stod(value);else if(key=="--seed")o.seed=std::stoull(value);else if(key=="--method")o.method=value;else if(key=="--iterations")o.iterations=std::stoull(value);else throw std::runtime_error("unknown option");}
        AHC028V2 p(std::cin);auto result=solve(p,o,started);
        auto refined=p.refine_fixed_order(result.genome);p.emit_route(refined.second,std::cout);
        std::cerr<<"{\"problem\":\"ahc028\",\"method\":\""<<o.method<<"\",\"score\":"<<std::max(10000-refined.first,1001)<<",\"cost\":"<<refined.first<<",\"decoder_cost\":"<<-p.evaluate(result.genome).utility<<",\"operations\":"<<refined.second.size()<<",\"seconds\":"<<std::chrono::duration<double>(Clock::now()-started).count()<<"}\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}
