#pragma once
#include "../include/problem.hpp"
#include <array>

namespace ahc {
// Deliberately restricted axis-parallel solution family, not all legal cuts.
class AHC012 final : public Problem {
    int n_=0,k_=0,people_=0;
    std::array<int,11> demand_{};
    std::vector<std::pair<int,int>> points_;
public:
    explicit AHC012(std::istream& in) {
        if(!(in>>n_>>k_)||n_<=0||k_<=0||k_>100) throw std::runtime_error("AHC012: invalid header");
        for(int d=1;d<=10;++d) {if(!(in>>demand_[d])||demand_[d]<0)throw std::runtime_error("AHC012: invalid demand");people_+=demand_[d];}
        if(people_<=0)throw std::runtime_error("AHC012: empty demand");
        points_.resize(n_);for(auto& p:points_)if(!(in>>p.first>>p.second))throw std::runtime_error("AHC012: missing point");
    }
    std::string name() const override { return "ahc012"; }
    Schema schema() const override { return {{{0,k_,Kind::Categorical,0,2,"cut-mode"},{k_,2*k_,Kind::Integer,-9999,9999,"cut-position"}}}; }
    Genome initial(std::mt19937_64&) const override {
        Genome x(2*k_,0);
        int lines=std::clamp(static_cast<int>(std::sqrt(4.0*people_/3.141592653589793))-1,1,k_/2);
        for(int d=0;d<2;++d)for(int j=0;j<lines;++j) {
            int i=d*lines+j;x[i]=d+1;
            x[k_+i]=static_cast<int>(std::lround(-10000.0+20000.0*(j+1)/(lines+1)));
        }
        return x;
    }
    Evaluation evaluate(const Genome& x) const override {
        if(static_cast<int>(x.size())!=2*k_)return {};
        std::vector<int> vertical,horizontal;
        for(int i=0;i<k_;++i) {
            if(x[i]<0||x[i]>2||x[k_+i]<-9999||x[k_+i]>9999)return {};
            if(x[i]==1)vertical.push_back(x[k_+i]);
            if(x[i]==2)horizontal.push_back(x[k_+i]);
        }
        auto sort_unique=[](auto& a){std::sort(a.begin(),a.end());a.erase(std::unique(a.begin(),a.end()),a.end());};
        sort_unique(vertical);sort_unique(horizontal);
        int width=static_cast<int>(vertical.size())+1;
        std::vector<int> cells(width*(horizontal.size()+1),0);
        for(auto [px,py]:points_) {
            auto vx=std::lower_bound(vertical.begin(),vertical.end(),px);
            if(vx!=vertical.end()&&*vx==px)continue;
            auto hy=std::lower_bound(horizontal.begin(),horizontal.end(),py);
            if(hy!=horizontal.end()&&*hy==py)continue;
            ++cells[(hy-horizontal.begin())*width+(vx-vertical.begin())];
        }
        std::array<int,11> available{};
        for(int count:cells)if(count>0&&count<=10)++available[count];
        int served=0;for(int d=1;d<=10;++d)served+=std::min(demand_[d],available[d]);
        return {double(served),std::floor(1e6*served/people_+0.5),true};
    }
    void write_solution(const Genome& x,std::ostream& out) const override {
        int count=0;for(int i=0;i<k_;++i)count+=(x[i]!=0);out<<count<<'\n';
        for(int i=0;i<k_;++i) {
            int p=x[k_+i];
            if(x[i]==1)out<<p<<" -100000 "<<p<<" 100000\n";
            if(x[i]==2)out<<"-100000 "<<p<<" 100000 "<<p<<'\n';
        }
    }
};
} // namespace ahc
