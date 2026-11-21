#pragma once
#include "../include/problem.hpp"
#include <functional>

namespace ahc {
// A permutation chooses construction priority. The deterministic decoder makes
// a rooted forest by attaching to the deepest eligible previously placed node.
// This is an L1 representation/greedy decoder, not a dedicated search operator.
class AHC041 final : public Problem {
    int n_=0, m_=0, height_=0;
    std::vector<int> beauty_;
    std::vector<std::vector<int>> adjacency_;
    struct Decoded {
        std::vector<int> parent;
        long long score=0;
        bool valid=false;
    };
    Decoded decode(const Genome& genome) const {
        if(genome.size()!=static_cast<size_t>(n_)) return {};
        Decoded result;
        result.parent.assign(n_,-1);
        std::vector<int> depth(n_,-1);
        result.score=1;
        for(int v:genome) {
            if(v<0 || v>=n_ || depth[v]>=0) return {};
            int chosen=-1, best_depth=-1;
            for(int u:adjacency_[v]) {
                if(depth[u]>=0 && depth[u]<height_ &&
                   (depth[u]>best_depth || (depth[u]==best_depth && (chosen<0 || u<chosen)))) {
                    best_depth=depth[u];chosen=u;
                }
            }
            result.parent[v]=chosen;
            depth[v]=best_depth+1;
            result.score+=1LL*(depth[v]+1)*beauty_[v];
        }
        result.valid=true;
        return result;
    }
public:
    explicit AHC041(std::istream& input) {
        if(!(input>>n_>>m_>>height_) || n_<1 || n_>100000 || m_<0 || height_<0)
            throw std::runtime_error("AHC041: invalid dimensions");
        beauty_.resize(n_);adjacency_.resize(n_);
        for(int& a:beauty_)if(!(input>>a) || a<1)throw std::runtime_error("AHC041: invalid beauty");
        for(int e=0;e<m_;++e) {
            int u,v;
            if(!(input>>u>>v) || u<0 || v<0 || u>=n_ || v>=n_ || u==v)
                throw std::runtime_error("AHC041: invalid edge");
            adjacency_[u].push_back(v);adjacency_[v].push_back(u);
        }
        for(int v=0;v<n_;++v) {
            int x,y;if(!(input>>x>>y))throw std::runtime_error("AHC041: missing coordinates");
        }
        // Low-value trunk candidates first. Stable vertex-id ties are explicit.
        for(auto& neighbors:adjacency_)std::sort(neighbors.begin(),neighbors.end(),[&](int a,int b){
            return beauty_[a]!=beauty_[b] ? beauty_[a]<beauty_[b] : a<b;
        });
    }
    std::string name() const override { return "ahc041"; }
    Schema schema() const override {
        return {{{0,n_,Kind::Permutation,0,n_-1,"vertex-priority"}}};
    }
    Genome initial(std::mt19937_64&) const override {
        Genome roots(n_);std::iota(roots.begin(),roots.end(),0);
        std::sort(roots.begin(),roots.end(),[&](int a,int b){
            return beauty_[a]!=beauty_[b] ? beauty_[a]<beauty_[b] : a<b;
        });
        Genome order;order.reserve(n_);
        std::vector<int> depth(n_,-1);
        // Iterative DFS avoids stack growth for non-official larger toy inputs.
        std::vector<int> stack;
        for(int root:roots) {
            if(depth[root]>=0)continue;
            stack.push_back(root);
            while(!stack.empty()) {
                int v=stack.back();stack.pop_back();
                if(depth[v]>=0)continue;
                int d=-1;
                for(int u:adjacency_[v])if(depth[u]>=0 && depth[u]<height_)d=std::max(d,depth[u]);
                depth[v]=d+1;order.push_back(v);
                if(depth[v]<height_) {
                    for(auto it=adjacency_[v].rbegin();it!=adjacency_[v].rend();++it)
                        if(depth[*it]<0)stack.push_back(*it);
                }
            }
        }
        return order;
    }
    Evaluation evaluate(const Genome& genome) const override {
        auto decoded=decode(genome);
        if(!decoded.valid)return {};
        return {static_cast<double>(decoded.score),static_cast<double>(decoded.score),true};
    }
    void write_solution(const Genome& genome,std::ostream& output) const override {
        auto decoded=decode(genome);
        if(!decoded.valid)throw std::runtime_error("AHC041: invalid permutation");
        for(int v=0;v<n_;++v)output<<(v?" ":"")<<decoded.parent[v];
        output<<'\n';
    }
};
} // namespace ahc
