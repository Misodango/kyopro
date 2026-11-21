#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace ahc {
using Genome = std::vector<int>;
enum class Kind { Integer, Categorical, Permutation };
struct Block {
    int begin, end; // half-open coordinates in the genome
    Kind kind;
    int lo, hi; // inclusive; permutation normally 0..(end-begin-1)
    std::string name;
    int active_prefix = -1; // optional subset prefix in a full permutation
};
struct Schema {
    std::vector<Block> blocks;
    int size() const { return blocks.empty() ? 0 : blocks.back().end; }
};
struct Evaluation {
    double utility = -1e100; // maximized search objective; not necessarily official score
    double score = 0;       // official score; direction declared by the problem
    bool feasible = false;
};
class Problem {
public:
    virtual ~Problem() = default;
    virtual std::string name() const = 0;
    virtual bool score_is_maximized() const { return true; }
    virtual Schema schema() const = 0;
    virtual Genome initial(std::mt19937_64& rng) const = 0;
    virtual Evaluation evaluate(const Genome& x) const = 0;
    virtual void write_solution(const Genome& x, std::ostream& out) const = 0;
};
inline int randint(std::mt19937_64& rng, int lo, int hi) {
    return std::uniform_int_distribution<int>(lo, hi)(rng);
}
inline double uniform01(std::mt19937_64& rng) {
    return std::generate_canonical<double,53>(rng);
}
} // namespace ahc

#include <array>
#include <chrono>
#include <iomanip>
#include <limits>

namespace ahc {
using Clock = std::chrono::steady_clock;
struct Options {
    std::string method = "adaptive";
    double seconds = 1.0;
    uint64_t seed = 0;
    uint64_t iterations = 0; // zero => wall-time budget
};
struct Stats {
    uint64_t evaluations = 0, proposals = 0, feasible = 0, accepted = 0, improvements = 0;
    std::array<uint64_t,6> operator_trials{}, operator_wins{};
    double elapsed = 0, initial_score = 0, initial_utility = 0, temperature = 0;
};
struct Result { Genome genome; Evaluation evaluation; Stats stats; };

inline int choose_block(const Schema& schema, std::mt19937_64& rng) {
    int total = 0;
    for (const auto& b : schema.blocks) total += (b.active_prefix > 0 ? b.active_prefix : b.end-b.begin);
    int v = randint(rng, 0, total-1);
    for (int i=0;i<(int)schema.blocks.size();++i) {
        const auto& b=schema.blocks[i];
        v -= b.active_prefix > 0 ? b.active_prefix : b.end-b.begin;
        if(v<0) return i;
    }
    return (int)schema.blocks.size()-1;
}

// Every operator depends only on variable types and bounds, never on an AHC ID.
// 0: local change/swap; 1: reset/insert; 2: pair swap; 3: reverse;
// 4: short block perturbation; 5: crossover with an elite.
inline void mutate(Genome& x, const Schema& schema, int op, std::mt19937_64& rng,
                   const Genome* elite=nullptr) {
    const auto& b = schema.blocks[choose_block(schema,rng)];
    int n=b.end-b.begin;
    int active=b.active_prefix>0 ? std::min(n,b.active_prefix) : n;
    int i=b.begin+randint(rng,0,active-1);
    int j=b.begin+randint(rng,0,n-1);
    if (b.kind==Kind::Permutation) {
        if (n<2) return;
        if(i==j) j=b.begin+(j-b.begin+1)%n;
        if(op==0 || op==2) {std::swap(x[i],x[j]); return;}
        if(op==1) {
            if(i<j) std::rotate(x.begin()+i,x.begin()+j,x.begin()+j+1);
            else std::rotate(x.begin()+j,x.begin()+j+1,x.begin()+i+1);
            return;
        }
        if(op==3) {if(i>j)std::swap(i,j);std::reverse(x.begin()+i,x.begin()+j+1);return;}
        if(op==5 && elite) {
            // Position based permutation crossover, preserving exactly the same set.
            int len=std::min(n,randint(rng,1,std::min(n,8)));
            for(int k=0;k<len;++k) {
                int p=b.begin+randint(rng,0,active-1), wanted=(*elite)[p];
                auto q=std::find(x.begin()+b.begin,x.begin()+b.end,wanted);
                if(q!=x.begin()+b.end) std::iter_swap(x.begin()+p,q);
            }
            return;
        }
        int count=randint(rng,2,6);
        for(int k=0;k<count;++k) std::swap(x[b.begin+randint(rng,0,active-1)],x[b.begin+randint(rng,0,n-1)]);
        return;
    }
    if (op==2 && n>1) {std::swap(x[i],x[j]);return;}
    if (op==3 && n>1) {if(i>j)std::swap(i,j);std::reverse(x.begin()+i,x.begin()+j+1);return;}
    if (op==5 && elite) {
        int count=randint(rng,1,std::min(8,n));
        for(int k=0;k<count;++k) {int p=b.begin+randint(rng,0,n-1);x[p]=(*elite)[p];}
        return;
    }
    auto change=[&](int p,bool reset) {
        if(b.hi<=b.lo) return;
        if(reset || b.kind==Kind::Categorical) {
            int value=randint(rng,b.lo,b.hi-1);
            if(value>=x[p])++value;
            x[p]=value;
        } else {
            long long span=(long long)b.hi-b.lo;
            int exponent=randint(rng,0,std::max(0,(int)std::floor(std::log2((double)span))));
            long long radius=1LL<<exponent;
            long long delta=std::uniform_int_distribution<long long>(1,std::min(span,radius))(rng);
            if(randint(rng,0,1)) delta=-delta;
            long long candidate=std::clamp((long long)x[p]+delta,(long long)b.lo,(long long)b.hi);
            if(candidate==x[p])candidate=std::clamp((long long)x[p]-delta,(long long)b.lo,(long long)b.hi);
            x[p]=(int)candidate;
        }
    };
    if(op==4) {
        int count=randint(rng,2,std::max(2,std::min(n,8)));
        for(int k=0;k<count;++k) change(b.begin+randint(rng,0,n-1),true);
    } else change(i,op==1);
}

inline Result solve(const Problem& problem,const Options& options,
                    Clock::time_point started=Clock::now()) {
    if(!std::isfinite(options.seconds))throw std::runtime_error("seconds must be finite");
    if(options.seconds<=0 && options.iterations==0 && options.method!="baseline")
        throw std::runtime_error("positive seconds or iterations required");
    if(options.method!="baseline" && options.method!="hc" && options.method!="sa" && options.method!="adaptive" && options.method!="portfolio")
        throw std::runtime_error("method must be baseline, hc, sa, adaptive, or portfolio");
    std::mt19937_64 rng(options.seed);
    auto schema=problem.schema();
    Genome current=problem.initial(rng);
    if(current.size()!=(size_t)schema.size())throw std::runtime_error("initial genome size differs from schema");
    Evaluation cur=problem.evaluate(current);
    if(!cur.feasible || !std::isfinite(cur.utility) || !std::isfinite(cur.score)) throw std::runtime_error("initial solution is infeasible or non-finite");
    const bool maximize_score=problem.score_is_maximized();
    Result out{current,cur,{}};
    out.stats.evaluations=1;out.stats.initial_score=cur.score;out.stats.initial_utility=cur.utility;
    auto elapsed=[&](){return std::chrono::duration<double>(Clock::now()-started).count();};
    if(options.method=="baseline") {out.stats.elapsed=elapsed();return out;}
    auto progress=[&](){
        if(options.iterations) return std::min(1.,double(out.stats.proposals)/options.iterations);
        return std::min(1.,elapsed()/options.seconds);
    };
    auto done=[&](){
        if(options.iterations)return out.stats.proposals>=options.iterations;
        return elapsed()>=options.seconds;
    };
    std::vector<double> losses;
    std::vector<Genome> elites{current};
    std::array<double,6> weights;weights.fill(1.0);
    double scale=std::max(1e-9,std::abs(cur.utility)*0.001);
    double t0=scale;
    int old_phase=0;
    while(!done()) {
        double frac=progress();
        int phase=options.method=="portfolio" ? (frac<0.2?0:(frac<0.8?1:2)) : (int)(frac*4);
        if((options.method=="adaptive" || options.method=="portfolio") && phase>old_phase) {
            current=out.genome;cur=out.evaluation;old_phase=phase;
        }
        int op=0;
        double probability=1./6;
        if((options.method=="adaptive" || options.method=="portfolio") && out.stats.proposals>=64) {
            double total=std::accumulate(weights.begin(),weights.end(),0.0);
            std::array<double,6> probabilities;
            for(int k=0;k<6;++k)probabilities[k]=0.8*weights[k]/total+0.2/6;
            double u=uniform01(rng);op=5;
            for(int k=0;k<6;++k) {u-=probabilities[k];if(u<=0){op=k;break;}}
            probability=probabilities[op];
        } else op=randint(rng,0,5);
        const Genome* elite=&elites[randint(rng,0,(int)elites.size()-1)];
        Genome proposal=current;
        mutate(proposal,schema,op,rng,elite);
        ++out.stats.proposals;++out.stats.operator_trials[op];
        if(proposal==current) continue;
        Evaluation candidate=problem.evaluate(proposal);++out.stats.evaluations;
        if(!candidate.feasible || !std::isfinite(candidate.utility) || !std::isfinite(candidate.score)) continue;
        ++out.stats.feasible;
        double delta=candidate.utility-cur.utility;
        if(out.stats.proposals<=64 && std::abs(delta)>1e-12) losses.push_back(std::abs(delta));
        if(out.stats.proposals<=64 && !losses.empty()) {
            auto copy=losses;std::nth_element(copy.begin(),copy.begin()+copy.size()/2,copy.end());
            scale=std::max(1e-9,copy[copy.size()/2]);t0=scale/std::log(2.0);
        }
        double cycle= options.method=="adaptive" ? std::fmod(frac*4.,1.) : frac;
        if(options.method=="portfolio") cycle=std::clamp((frac-0.2)/0.6,0.,1.);
        double temperature=t0*std::pow(0.002,cycle);
        bool accept=delta>=0;
        bool use_annealing=options.method!="hc" && (options.method!="portfolio" || phase==1);
        if(!accept && use_annealing) accept=uniform01(rng)<std::exp(std::max(-700.,delta/std::max(temperature,1e-12)));
        double reward=0;
        if((maximize_score ? candidate.score>out.evaluation.score : candidate.score<out.evaluation.score) ||
           (candidate.score==out.evaluation.score && candidate.utility>out.evaluation.utility+1e-12)) {
            reward=std::clamp((candidate.utility-out.evaluation.utility)/std::max(scale,1e-9),0.,1.);
            out.genome=proposal;out.evaluation=candidate;++out.stats.improvements;++out.stats.operator_wins[op];
            if(elites.size()<6)elites.push_back(proposal);
            else elites[randint(rng,1,5)]=proposal;
        }
        if(accept){current=std::move(proposal);cur=candidate;++out.stats.accepted;}
        if(options.method=="adaptive" || options.method=="portfolio") {
            weights[op]*=std::exp(std::min(3.,0.15*reward/(6*probability)));
            double maxw=*std::max_element(weights.begin(),weights.end());
            if(maxw>1e6)for(auto& w:weights)w/=maxw;
        }
    }
    out.stats.elapsed=elapsed();out.stats.temperature=t0;
    return out;
}

inline void write_stats(const Problem& p,const Options& o,const Result& r,std::ostream& out) {
    out<<std::setprecision(15)<<"{\"problem\":\""<<p.name()<<"\",\"method\":\""<<o.method
       <<"\",\"seed\":"<<o.seed<<",\"score_direction\":\""<<(p.score_is_maximized()?"max":"min")<<"\",\"score\":"<<r.evaluation.score<<",\"utility\":"<<r.evaluation.utility
       <<",\"valid\":"<<(r.evaluation.feasible?"true":"false")<<",\"initial_score\":"<<r.stats.initial_score
       <<",\"initial_utility\":"<<r.stats.initial_utility<<",\"elapsed\":"<<r.stats.elapsed
       <<",\"proposals\":"<<r.stats.proposals<<",\"evaluations\":"<<r.stats.evaluations
       <<",\"feasible_proposals\":"<<r.stats.feasible<<",\"accepted\":"<<r.stats.accepted
       <<",\"improvements\":"<<r.stats.improvements<<",\"initial_temperature\":"<<r.stats.temperature<<",\"operator_trials\":[";
    for(int i=0;i<6;++i)out<<(i?",":"")<<r.stats.operator_trials[i];
    out<<"],\"operator_wins\":[";
    for(int i=0;i<6;++i)out<<(i?",":"")<<r.stats.operator_wins[i];
    out<<"]}\n";
}
} // namespace ahc


#include <utility>

namespace ahc {
// The official statement's push-then-restore hint is the entire decoder.
// Generic search changes only Oni priority and a categorical safe direction.
class AHC042 final : public Problem {
    struct Primitive {
        char direction;
        int line, distance;
        uint64_t removed;
    };
    int n_=0, count_=0, size_=0;
    std::vector<std::vector<Primitive>> choices_;
    std::vector<int> choice_gene_;
    Schema schema_;
    uint64_t all_=0;

    static char opposite(char d) {
        if(d=='U')return 'D';if(d=='D')return 'U';
        if(d=='L')return 'R';return 'L';
    }
    int decode(const Genome& genome, std::ostream* output=nullptr) const {
        if(static_cast<int>(genome.size())!=size_)return -1;
        uint64_t seen=0;
        for(int p=0;p<count_;++p) {
            int id=genome[p];
            if(id<0 || id>=count_ || (seen&(1ULL<<id)))return -1;
            seen|=1ULL<<id;
        }
        for(int id=0;id<count_;++id)if(choice_gene_[id]>=0) {
            int option=genome[choice_gene_[id]];
            if(option<0 || option>=static_cast<int>(choices_[id].size()))return -1;
        }
        uint64_t remaining=all_;
        int operations=0;
        for(int p=0;p<count_;++p) {
            int id=genome[p];
            if(!(remaining&(1ULL<<id)))continue;
            int option=choice_gene_[id]<0 ? 0 : genome[choice_gene_[id]];
            const auto& primitive=choices_[id][option];
            remaining&=~primitive.removed;
            // Until the last removal, restoring preserves all original
            // coordinates of surviving pieces. The final restoration is idle.
            int passes=remaining ? 2 : 1;
            operations+=passes*primitive.distance;
            if(output)for(int pass=0;pass<passes;++pass)
                for(int k=0;k<primitive.distance;++k)
                    *output<<(pass ? opposite(primitive.direction) : primitive.direction)
                           <<' '<<primitive.line<<'\n';
        }
        return remaining || operations>4*n_*n_ ? -1 : operations;
    }
public:
    explicit AHC042(std::istream& input) {
        if(!(input>>n_) || n_<1 || n_>30)throw std::runtime_error("AHC042: invalid board size");
        std::vector<std::string> board(n_);
        std::vector<std::pair<int,int>> oni;
        std::vector<std::vector<int>> id(n_,std::vector<int>(n_,-1));
        int fuku=0;
        for(int r=0;r<n_;++r) {
            if(!(input>>board[r]) || static_cast<int>(board[r].size())!=n_)
                throw std::runtime_error("AHC042: invalid board row");
            for(int c=0;c<n_;++c) {
                if(board[r][c]=='x') {
                    id[r][c]=static_cast<int>(oni.size());oni.push_back({r,c});
                } else if(board[r][c]=='o')++fuku;
                else if(board[r][c]!='.')throw std::runtime_error("AHC042: invalid cell");
            }
        }
        count_=static_cast<int>(oni.size());
        if(count_!=2*n_ || fuku!=2*n_ || count_>63)
            throw std::runtime_error("AHC042: expected 2N Oni and 2N Fuku");
        all_=(1ULL<<count_)-1;size_=count_;
        choices_.resize(count_);choice_gene_.assign(count_,-1);
        schema_.blocks.push_back({0,count_,Kind::Permutation,0,count_-1,"oni-priority"});
        const char dirs[4]={'U','D','L','R'};
        const int dr[4]={-1,1,0,0},dc[4]={0,0,-1,1};
        for(int v=0;v<count_;++v) {
            auto [r,c]=oni[v];
            for(int d=0;d<4;++d) {
                bool safe=true;uint64_t removed=0;int distance=0;
                for(int rr=r,cc=c;0<=rr&&rr<n_&&0<=cc&&cc<n_;rr+=dr[d],cc+=dc[d]) {
                    ++distance;
                    if(board[rr][cc]=='o')safe=false;
                    if(id[rr][cc]>=0)removed|=1ULL<<id[rr][cc];
                }
                if(safe)choices_[v].push_back({dirs[d],d<2?c:r,distance,removed});
            }
            if(choices_[v].empty())throw std::runtime_error("AHC042: initial safe-exit guarantee violated");
            // The baseline picks the shortest safe exit, with U,D,L,R ties.
            std::stable_sort(choices_[v].begin(),choices_[v].end(),[](const Primitive& a,const Primitive& b){return a.distance<b.distance;});
            if(choices_[v].size()>1) {
                choice_gene_[v]=size_++;
                schema_.blocks.push_back({size_-1,size_,Kind::Categorical,0,static_cast<int>(choices_[v].size())-1,"safe-direction"});
            }
        }
    }
    std::string name() const override { return "ahc042"; }
    Schema schema() const override { return schema_; }
    Genome initial(std::mt19937_64&) const override {
        Genome genome(size_,0);std::iota(genome.begin(),genome.begin()+count_,0);return genome;
    }
    Evaluation evaluate(const Genome& genome) const override {
        int moves=decode(genome);
        if(moves<0)return {};
        return {-double(moves),double(8*n_*n_-moves),true};
    }
    void write_solution(const Genome& genome,std::ostream& output) const override {
        if(decode(genome,&output)<0)throw std::runtime_error("AHC042: invalid genome");
    }
};
} // namespace ahc

int main() {
    std::ios::sync_with_stdio(false); std::cin.tie(nullptr);
    auto started=ahc::Clock::now();
    ahc::AHC042 problem(std::cin);
    ahc::Options options; options.method="portfolio"; options.seconds=1.8;
    auto result=ahc::solve(problem,options,started);
    problem.write_solution(result.genome,std::cout);
}
