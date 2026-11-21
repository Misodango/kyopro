#include "../include/search.hpp"
#include "../adapters/ahc001.hpp"
#include "../adapters/ahc004.hpp"
#include "../adapters/ahc004_order.hpp"
#include "../adapters/ahc006.hpp"
#include "../adapters/ahc012.hpp"
#include "../adapters/ahc073.hpp"
#include "../adapters/ahc028.hpp"
#include "../adapters/ahc042.hpp"
#include "../adapters/ahc051.hpp"
#if __has_include("../adapters/ahc009.hpp")
#include "../adapters/ahc009.hpp"
#define HAVE_AHC009 1
#endif
#if __has_include("../adapters/ahc041.hpp")
#include "../adapters/ahc041.hpp"
#define HAVE_AHC041 1
#endif
#include <fstream>
#include <sstream>

#ifndef AHC_DEFAULT_PROBLEM
#define AHC_DEFAULT_PROBLEM ""
#endif
#ifndef AHC_DEFAULT_SECONDS
#define AHC_DEFAULT_SECONDS 1.85
#endif
int main(int argc,char** argv) {
    using namespace ahc;
    std::ios::sync_with_stdio(false);std::cin.tie(nullptr);
    auto started=Clock::now();
    Options options;options.seconds=AHC_DEFAULT_SECONDS;
    std::string problem=AHC_DEFAULT_PROBLEM,stats_file,genome_file;
    try {
        for(int i=1;i<argc;++i) {
            std::string key=argv[i];
            if(key=="--help") {
                std::cerr<<"ahc-solve --problem ahc001|ahc004|ahc004_order|ahc006|ahc009|ahc012|ahc028|ahc041|ahc042|ahc051|ahc073 [--method baseline|hc|sa|adaptive|portfolio] [--seconds 1.85] [--seed 0] [--iterations N] [--stats path] [--genome-out path]\n";
                return 0;
            }
            if(i+1>=argc)throw std::runtime_error("missing option value");
            std::string value=argv[++i];
            if(key=="--problem")problem=value;
            else if(key=="--method")options.method=value;
            else if(key=="--seconds")options.seconds=std::stod(value);
            else if(key=="--seed")options.seed=std::stoull(value);
            else if(key=="--iterations"){
                if(value.empty()||value[0]=='-')throw std::runtime_error("iterations must be nonnegative");
                options.iterations=std::stoull(value);
            }
            else if(key=="--stats")stats_file=value;
            else if(key=="--genome-out")genome_file=value;
            else throw std::runtime_error("unknown option "+key);
        }
        std::unique_ptr<Problem> p;
        if(problem=="ahc001")p=std::make_unique<AHC001>(std::cin);
        else if(problem=="ahc004")p=std::make_unique<AHC004>(std::cin);
        else if(problem=="ahc004_order")p=std::make_unique<AHC004Order>(std::cin);
        else if(problem=="ahc006")p=std::make_unique<AHC006>(std::cin);
        else if(problem=="ahc012")p=std::make_unique<AHC012>(std::cin);
        else if(problem=="ahc073")p=std::make_unique<AHC073>(std::cin);
        else if(problem=="ahc028")p=std::make_unique<AHC028>(std::cin);
        else if(problem=="ahc042")p=std::make_unique<AHC042>(std::cin);
        else if(problem=="ahc051")p=std::make_unique<AHC051>(std::cin);
#ifdef HAVE_AHC009
        else if(problem=="ahc009")p=std::make_unique<AHC009>(std::cin);
#endif
#ifdef HAVE_AHC041
        else if(problem=="ahc041")p=std::make_unique<AHC041>(std::cin);
#endif
        else throw std::runtime_error("unknown/uncompiled problem: "+problem);
        Result result=solve(*p,options,started);
        p->write_solution(result.genome,std::cout);
        if(stats_file.empty())write_stats(*p,options,result,std::cerr);
        else {std::ofstream out(stats_file);if(!out)throw std::runtime_error("cannot open stats file");write_stats(*p,options,result,out);}
        if(!genome_file.empty()){
            std::ofstream out(genome_file);
            for(int v:result.genome)out<<v<<' ';
            out<<'\n';
        }
    }catch(const std::exception& e){std::cerr<<"ERROR: "<<e.what()<<'\n';return 2;}
    return 0;
}
