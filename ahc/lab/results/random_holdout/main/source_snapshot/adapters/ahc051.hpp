#pragma once
#include "../include/problem.hpp"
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
