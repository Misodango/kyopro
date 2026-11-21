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
#include <functional>
#include <limits>

namespace ahc {
// A deliberately restricted model: one fixed planar binary tree, at most N-1
// sorters. Only processor assignments and sorter types/orientations are searched.
class AHC051 final : public Problem {
    struct Point { int x,y; };
    struct Edge { int from,to; Point a,b; };
    int n_,m_,k_,entry_,root_;
    std::vector<Point> processors_,sites_;
    std::vector<std::vector<double>> probability_;
    std::vector<int> sorter_sites_,preorder_,site_to_node_;
    std::vector<std::array<int,2>> children_;
    std::vector<unsigned> leaf_mask_;
    static long long cross(Point a,Point b,Point c) {
        return 1LL*(b.x-a.x)*(c.y-a.y)-1LL*(b.y-a.y)*(c.x-a.x);
    }
    static int sign(long long a) { return (a>0)-(a<0); }
    static bool intersects(const Edge& a,const Edge& b) {
        if(a.from==b.from || a.from==b.to || a.to==b.from || a.to==b.to) return false;
        if(std::max(a.a.x,a.b.x)<std::min(b.a.x,b.b.x) ||
           std::max(b.a.x,b.b.x)<std::min(a.a.x,a.b.x) ||
           std::max(a.a.y,a.b.y)<std::min(b.a.y,b.b.y) ||
           std::max(b.a.y,b.b.y)<std::min(a.a.y,a.b.y)) return false;
        return sign(cross(a.a,a.b,b.a))*sign(cross(a.a,a.b,b.b))<=0 &&
               sign(cross(b.a,b.b,a.a))*sign(cross(b.a,b.b,a.b))<=0;
    }
    static double distance(Point a,Point b) {
        return std::hypot(double(a.x-b.x),double(a.y-b.y));
    }
    static long long distance2(Point a,Point b) {
        return 1LL*(a.x-b.x)*(a.x-b.x)+1LL*(a.y-b.y)*(a.y-b.y);
    }
    void build_topology() {
        const Point entrance{0,5000};entry_=n_+m_;
        root_=0;
        for(int i=1;i<n_;++i)
            if(distance2(entrance,processors_[i])<distance2(entrance,processors_[root_])) root_=i;
        std::vector<bool> attached(n_,false),used(m_,false);attached[root_]=true;
        std::vector<Edge> edges{{entry_,root_,entrance,processors_[root_]}};
        for(int step=1;step<n_;++step) {
            // Attach a nearby remaining processor first. This is a one-pass
            // constructive rule, not a topology local search.
            std::vector<std::pair<long long,int>> pending;
            for(int target=0;target<n_;++target) if(!attached[target]) {
                long long near=std::numeric_limits<long long>::max();
                for(const auto& edge:edges)
                    near=std::min(near,std::min(distance2(processors_[target],edge.a),distance2(processors_[target],edge.b)));
                pending.push_back({near,target});
            }
            std::sort(pending.begin(),pending.end());
            bool inserted=false;
            for(auto item:pending) {
                int target=item.second,best_site=-1,best_edge=-1;
                int node=n_+static_cast<int>(children_.size());
                double best_cost=std::numeric_limits<double>::infinity();
                for(int site=0;site<m_;++site) if(!used[site]) {
                    Point q=sites_[site];
                    for(int ei=0;ei<static_cast<int>(edges.size());++ei) {
                        const auto& old=edges[ei];
                        double cost=distance(old.a,q)+distance(q,old.b)+distance(q,processors_[target])-distance(old.a,old.b);
                        if(cost>=best_cost) continue;
                        std::array<Edge,3> add{{{old.from,node,old.a,q},
                                               {node,old.to,q,old.b},
                                               {node,target,q,processors_[target]}}};
                        bool legal=true;
                        for(int j=0;j<static_cast<int>(edges.size()) && legal;++j) if(j!=ei)
                            for(const auto& edge:add) if(intersects(edge,edges[j])) { legal=false;break; }
                        if(legal) {best_cost=cost;best_site=site;best_edge=ei;}
                    }
                }
                if(best_site<0) continue;
                Edge old=edges[best_edge];Point q=sites_[best_site];
                if(old.from==entry_)root_=node;
                else {
                    auto& child=children_[old.from-n_];
                    if(child[0]==old.to)child[0]=node;else child[1]=node;
                }
                children_.push_back({old.to,target});sorter_sites_.push_back(best_site);
                edges[best_edge]={old.from,node,old.a,q};
                edges.push_back({node,old.to,q,old.b});
                edges.push_back({node,target,q,processors_[target]});
                used[best_site]=true;attached[target]=true;inserted=true;break;
            }
            if(!inserted)break; // Unreachable processors are legal; keep this tree.
        }
        site_to_node_.assign(m_,-1);
        for(int i=0;i<static_cast<int>(sorter_sites_.size());++i)site_to_node_[sorter_sites_[i]]=i;
        leaf_mask_.resize(children_.size());
        std::function<unsigned(int)> visit=[&](int node)->unsigned {
            if(node<n_)return 1u<<node;
            int v=node-n_;preorder_.push_back(v);
            leaf_mask_[v]=visit(children_[v][0])|visit(children_[v][1]);
            return leaf_mask_[v];
        };
        visit(root_);
    }
    unsigned mask_of(int node) const { return node<n_ ? 1u<<node : leaf_mask_[node-n_]; }
    int output_id(int node) const { return node<n_ ? node : n_+sorter_sites_[node-n_]; }
    bool genome_valid(const Genome& x) const {
        if(static_cast<int>(x.size())!=n_+static_cast<int>(children_.size()))return false;
        unsigned seen=0;
        for(int i=0;i<n_;++i) {
            if(x[i]<0 || x[i]>=n_ || (seen&(1u<<x[i])))return false;
            seen|=1u<<x[i];
        }
        for(int i=n_;i<static_cast<int>(x.size());++i)if(x[i]<0 || x[i]>=2*k_)return false;
        return true;
    }
public:
    explicit AHC051(std::istream& in) {
        if(!(in>>n_>>m_>>k_) || n_<1 || n_>20 || m_<0 || k_<1)
            throw std::runtime_error("AHC051: invalid dimensions");
        processors_.resize(n_);sites_.resize(m_);
        for(auto& p:processors_)if(!(in>>p.x>>p.y))throw std::runtime_error("AHC051: missing processor");
        for(auto& p:sites_)if(!(in>>p.x>>p.y))throw std::runtime_error("AHC051: missing sorter site");
        probability_.assign(k_,std::vector<double>(n_));
        for(auto& row:probability_)for(auto& p:row)
            if(!(in>>p) || p<0 || p>1)throw std::runtime_error("AHC051: invalid probability");
        build_topology();
    }
    std::string name() const override { return "ahc051"; }
    bool score_is_maximized() const override { return false; }
    Schema schema() const override {
        Schema s{{{0,n_,Kind::Permutation,0,n_-1,"processor_assignment"}}};
        if(!children_.empty())s.blocks.push_back({n_,n_+static_cast<int>(children_.size()),Kind::Categorical,0,2*k_-1,"sorter_type_and_orientation"});
        return s;
    }
    Genome initial(std::mt19937_64&) const override {
        Genome x(n_+children_.size(),0);std::iota(x.begin(),x.begin()+n_,0);
        if(root_<n_)return x;
        std::array<std::array<double,20>,20> flow{};
        for(int j=0;j<n_;++j)flow[root_-n_][j]=1.;
        for(int v:preorder_) {
            double best=-1.;int chosen=0;
            unsigned left=mask_of(children_[v][0]),right=mask_of(children_[v][1]);
            for(int type=0;type<k_;++type)for(int swap=0;swap<2;++swap) {
                double gain=0.;
                for(int j=0;j<n_;++j) {
                    double p=swap ? 1.-probability_[type][j] : probability_[type][j];
                    if(left&(1u<<j))gain+=flow[v][j]*p;
                    if(right&(1u<<j))gain+=flow[v][j]*(1.-p);
                }
                if(gain>best){best=gain;chosen=2*type+swap;}
            }
            x[n_+v]=chosen;
            for(int side=0;side<2;++side) {
                int child=children_[v][side];if(child<n_)continue;
                for(int j=0;j<n_;++j) {
                    double p=probability_[chosen/2][j];
                    if((chosen%2)^side)p=1.-p;
                    flow[child-n_][j]=flow[v][j]*p;
                }
            }
        }
        return x;
    }
    Evaluation evaluate(const Genome& x) const override {
        if(!genome_valid(x))return {};
        std::array<double,20> correct_by_processor{};
        if(root_<n_)correct_by_processor[root_]=1.;
        else {
            for(int j=0;j<n_;++j) {
                std::array<double,20> flow{};flow[root_-n_]=1.;
                for(int v:preorder_)for(int side=0;side<2;++side) {
                    int encoded=x[n_+v];double p=probability_[encoded/2][j];
                    if((encoded%2)^side)p=1.-p;
                    int child=children_[v][side];double mass=flow[v]*p;
                    if(child<n_) {if(x[child]==j)correct_by_processor[child]=mass;}
                    else flow[child-n_]=mass;
                }
            }
        }
        double error=0.;
        for(int i=0;i<n_;++i)error+=1.-correct_by_processor[i];
        error=std::clamp(error/n_,0.,1.);
        return {1.-error,double(std::llround(1e9*error)),true};
    }
    void write_solution(const Genome& x,std::ostream& out) const override {
        if(!genome_valid(x))throw std::runtime_error("AHC051: invalid genome");
        for(int i=0;i<n_;++i)out<<(i?" ":"")<<x[i];out<<'\n';
        out<<output_id(root_)<<'\n';
        for(int site=0;site<m_;++site) {
            int v=site_to_node_[site];
            if(v<0){out<<"-1\n";continue;}
            int encoded=x[n_+v],swap=encoded%2;
            out<<encoded/2<<' '<<output_id(children_[v][swap])<<' '<<output_id(children_[v][1-swap])<<'\n';
        }
    }
};
} // namespace ahc

int main() {
    std::ios::sync_with_stdio(false); std::cin.tie(nullptr);
    auto started=ahc::Clock::now();
    ahc::AHC051 problem(std::cin);
    ahc::Options options; options.method="portfolio"; options.seconds=1.8;
    auto result=ahc::solve(problem,options,started);
    problem.write_solution(result.genome,std::cout);
}
