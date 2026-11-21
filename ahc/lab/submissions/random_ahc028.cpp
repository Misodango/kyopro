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


#include <array>

namespace ahc {
// Minimal constructive decoder: word permutation, overlap, nearest-key typing.
// No search operators or problem-specific search schedule are defined here.
class AHC028 final : public Problem {
    int n_=0,m_=0,start_=0;
    std::vector<std::string> words_;
    std::vector<std::array<int,26>> nearest_,typing_cost_;
    std::vector<int> overlap_;

    int append(int word,int previous,int& position,std::vector<int>* route=nullptr) const {
        int shared=previous<0 ? 0 : overlap_[previous*m_+word];
        int cost=0;
        for(int k=shared;k<5;++k) {
            int letter=words_[word][k]-'A';
            cost+=typing_cost_[position][letter];
            position=nearest_[position][letter];
            if(route)route->push_back(position);
        }
        return cost;
    }
    bool valid_order(const Genome& order) const {
        if(static_cast<int>(order.size())!=m_)return false;
        std::vector<bool> seen(m_,false);
        for(int word:order) {
            if(word<0||word>=m_||seen[word])return false;
            seen[word]=true;
        }
        return true;
    }
public:
    explicit AHC028(std::istream& in) {
        int sr,sc;
        if(!(in>>n_>>m_>>sr>>sc)||n_<=0||n_>30||m_<=0||m_>1000
           ||sr<0||sr>=n_||sc<0||sc>=n_)throw std::runtime_error("AHC028: invalid header");
        start_=sr*n_+sc;
        std::array<std::vector<int>,26> cells;
        for(int r=0;r<n_;++r) {
            std::string row;
            if(!(in>>row)||static_cast<int>(row.size())!=n_)throw std::runtime_error("AHC028: invalid keyboard row");
            for(int c=0;c<n_;++c) {
                if(row[c]<'A'||row[c]>'Z')throw std::runtime_error("AHC028: invalid keyboard letter");
                cells[row[c]-'A'].push_back(r*n_+c);
            }
        }
        words_.resize(m_);
        for(auto& word:words_) {
            if(!(in>>word)||word.size()!=5)throw std::runtime_error("AHC028: expected five-letter words");
            for(char c:word)if(c<'A'||c>'Z'||cells[c-'A'].empty())throw std::runtime_error("AHC028: untypeable word");
        }
        nearest_.resize(n_*n_);typing_cost_.resize(n_*n_);
        for(int from=0;from<n_*n_;++from)for(int letter=0;letter<26;++letter) {
            int best=-1,best_cost=1000000000;
            for(int to:cells[letter]) {
                int cost=std::abs(from/n_-to/n_)+std::abs(from%n_-to%n_)+1;
                if(cost<best_cost){best=to;best_cost=cost;}
            }
            nearest_[from][letter]=best;typing_cost_[from][letter]=best_cost;
        }
        overlap_.assign(m_*m_,0);
        for(int a=0;a<m_;++a)for(int b=0;b<m_;++b)
            for(int shared=1;shared<=5;++shared)
                if(words_[a].compare(5-shared,shared,words_[b],0,shared)==0)
                    overlap_[a*m_+b]=shared;
    }
    std::string name() const override {return "ahc028";}
    Schema schema() const override {return {{{0,m_,Kind::Permutation,0,m_-1,"word-order"}}};}
    Genome initial(std::mt19937_64&) const override {
        Genome order;order.reserve(m_);
        std::vector<bool> used(m_,false);
        int position=start_,previous=-1;
        for(int k=0;k<m_;++k) {
            int best=-1,best_cost=1000000000,best_end=position;
            for(int word=0;word<m_;++word)if(!used[word]) {
                int end=position,cost=append(word,previous,end);
                if(cost<best_cost){best=word;best_cost=cost;best_end=end;}
            }
            order.push_back(best);used[best]=true;previous=best;position=best_end;
        }
        return order;
    }
    Evaluation evaluate(const Genome& order) const override {
        if(!valid_order(order))return {};
        int position=start_,previous=-1,total=0;
        for(int word:order){total+=append(word,previous,position);previous=word;}
        // Every requested word is explicitly embedded by the overlap decoder.
        return {-double(total),double(std::max(10000-total,1001)),true};
    }
    void write_solution(const Genome& order,std::ostream& out) const override {
        if(!valid_order(order))throw std::runtime_error("AHC028: word order is not a permutation");
        std::vector<int> route;route.reserve(5*m_);
        int position=start_,previous=-1;
        for(int word:order){append(word,previous,position,&route);previous=word;}
        for(int key:route)out<<key/n_<<' '<<key%n_<<'\n';
    }
};
} // namespace ahc

int main() {
    std::ios::sync_with_stdio(false); std::cin.tie(nullptr);
    auto started=ahc::Clock::now();
    ahc::AHC028 problem(std::cin);
    ahc::Options options; options.method="portfolio"; options.seconds=1.8;
    auto result=ahc::solve(problem,options,started);
    problem.write_solution(result.genome,std::cout);
}
