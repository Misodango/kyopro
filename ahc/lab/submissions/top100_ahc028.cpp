// Generated from specialized/ahc028.cpp; unchanged common search engine.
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
// A permutation decoder with exact DP inside each word. The common search
// engine is unchanged. A separate final DP optimizes all keyboard locations
// jointly while retaining the selected word order.
class AHC028V2 final : public Problem {
    int n_=0,m_=0,start_=0;
    std::vector<std::string> words_;
    std::array<std::vector<int>,26> cells_;
    std::vector<int> overlap_,cost_,end_;
    std::vector<std::array<int,5>> route_;
    std::vector<int> distance_;
    int index(int word,int suffix,int pos)const{return (word*5+suffix)*n_*n_+pos;}
    int append(int word,int previous,int& pos)const {
        int suffix=previous<0?0:overlap_[previous*m_+word];
        if(suffix==5)return 0;
        int at=index(word,suffix,pos),c=cost_[at];pos=end_[at];return c;
    }
public:
    explicit AHC028V2(std::istream& in) {
        int sr,sc;in>>n_>>m_>>sr>>sc;start_=sr*n_+sc;
        if(n_!=15||m_!=200)throw std::runtime_error("AHC028: unexpected size");
        for(int r=0;r<n_;++r){std::string row;in>>row;for(int c=0;c<n_;++c)cells_[row[c]-'A'].push_back(r*n_+c);}
        words_.resize(m_);for(auto& w:words_)in>>w;
        const int p=n_*n_;
        distance_.resize(p*p);
        for(int a=0;a<p;++a)for(int b=0;b<p;++b)distance_[a*p+b]=std::abs(a/n_-b/n_)+std::abs(a%n_-b%n_)+1;
        overlap_.assign(m_*m_,0);
        for(int a=0;a<m_;++a)for(int b=0;b<m_;++b)for(int k=1;k<=5;++k)
            if(words_[a].compare(5-k,k,words_[b],0,k)==0)overlap_[a*m_+b]=k;
        cost_.resize(m_*5*p);end_.resize(m_*5*p);route_.resize(m_*5*p);
        for(int w=0;w<m_;++w)for(int k=4;k>=0;--k)for(int from=0;from<p;++from){
            int best=1000000,key=-1;
            for(int to:cells_[words_[w][k]-'A']){
                int value=distance_[from*p+to]+(k==4?0:cost_[index(w,k+1,to)]);
                if(value<best){best=value;key=to;}
            }
            int at=index(w,k,from);cost_[at]=best;
            route_[at].fill(-1);route_[at][0]=key;
            if(k<4){int next=index(w,k+1,key);for(int j=0;j<4-k;++j)route_[at][j+1]=route_[next][j];end_[at]=end_[next];}
            else end_[at]=key;
        }
    }
    std::string name()const override{return "ahc028_v2";}
    Schema schema()const override{return {{{0,m_,Kind::Permutation,0,m_-1,"word-order"}}};}
    Genome initial(std::mt19937_64&)const override{
        Genome g;g.reserve(m_);std::vector<bool> used(m_);int pos=start_,prev=-1;
        while(static_cast<int>(g.size())<m_){
            int best=-1,cost=1000000,end=pos;
            for(int w=0;w<m_;++w)if(!used[w]){int p=pos,c=append(w,prev,p);if(c<cost){best=w;cost=c;end=p;}}
            g.push_back(best);used[best]=true;prev=best;pos=end;
        }
        return g;
    }
    Evaluation evaluate(const Genome& g)const override{
        int pos=start_,prev=-1,cost=0;for(int w:g){cost+=append(w,prev,pos);prev=w;}
        return {-double(cost),double(std::max(10000-cost,1001)),true};
    }
    void write_solution(const Genome& g,std::ostream& out)const override{
        int pos=start_,prev=-1;
        for(int w:g){int skip=prev<0?0:overlap_[prev*m_+w];if(skip<5){int at=index(w,skip,pos);for(int k=0;k<5-skip;++k){int key=route_[at][k];out<<key/n_<<' '<<key%n_<<'\n';}pos=end_[at];}prev=w;}
    }
    // Exact shortest path in the layered graph for the chosen superstring.
    std::pair<int,std::vector<int>> refine_fixed_order(const Genome& g)const{
        std::string text;int prev=-1;
        for(int w:g){int skip=prev<0?0:overlap_[prev*m_+w];text+=words_[w].substr(skip);prev=w;}
        const int p=n_*n_,inf=10000000;
        std::vector<int> dp(p,inf),ndp(p,inf),parent(text.size()*p,-1);dp[start_]=0;
        std::vector<int> previous{start_};
        for(int t=0;t<static_cast<int>(text.size());++t){
            const auto& next=cells_[text[t]-'A'];std::fill(ndp.begin(),ndp.end(),inf);
            for(int to:next)for(int from:previous){int c=dp[from]+distance_[from*p+to];if(c<ndp[to]){ndp[to]=c;parent[t*p+to]=from;}}
            dp.swap(ndp);previous=next;
        }
        int key=*std::min_element(previous.begin(),previous.end(),[&](int a,int b){return dp[a]<dp[b];});
        int cost=dp[key];std::vector<int> route(text.size());
        for(int t=static_cast<int>(text.size())-1;t>=0;--t){route[t]=key;key=parent[t*p+key];}
        return {cost,route};
    }
    void emit_route(const std::vector<int>& route,std::ostream& out)const{for(int p:route)out<<p/n_<<' '<<p%n_<<'\n';}
};
}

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
