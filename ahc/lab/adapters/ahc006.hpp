#pragma once
#include "../include/problem.hpp"
#include <array>

namespace ahc {
class AHC006 final : public Problem {
    struct Point { int x,y; };
    std::array<Point,1000> from_{},to_{};
    static int distance(Point a,Point b) { return std::abs(a.x-b.x)+std::abs(a.y-b.y); }
    std::vector<Point> route(const Genome& x) const {
        std::array<int,50> seen{};
        std::vector<Point> path;path.reserve(102);path.push_back({400,400});
        for(int k=1000;k<1100;++k) {
            int slot=x[k]/2, id=x[slot];
            path.push_back(seen[slot]++ ? to_[id] : from_[id]);
        }
        path.push_back({400,400});return path;
    }
public:
    explicit AHC006(std::istream& in) {
        for(int i=0;i<1000;++i) {
            if(!(in>>from_[i].x>>from_[i].y>>to_[i].x>>to_[i].y)) throw std::runtime_error("AHC006: expected 1000 orders");
            for(int a:{from_[i].x,from_[i].y,to_[i].x,to_[i].y}) if(a<0||a>800) throw std::runtime_error("AHC006: invalid coordinate");
        }
    }
    std::string name() const override { return "ahc006"; }
    Schema schema() const override {
        return {{{0,1000,Kind::Permutation,0,999,"order-subset",50},{1000,1100,Kind::Permutation,0,99,"events"}}};
    }
    Genome initial(std::mt19937_64&) const override {
        Genome x(1100);std::iota(x.begin(),x.begin()+1000,0);
        Point depot{400,400};
        auto cost=[&](int id){return distance(depot,from_[id])+distance(from_[id],to_[id])+distance(to_[id],depot);};
        std::stable_sort(x.begin(),x.begin()+1000,[&](int a,int b){return cost(a)<cost(b);});
        std::array<int,50> stage{};Point current=depot;
        for(int k=0;k<100;++k) {
            int best=-1, bestd=1000000000;
            for(int j=0;j<50;++j) if(stage[j]<2) {
                Point next=stage[j] ? to_[x[j]] : from_[x[j]];
                int d=distance(current,next);
                if(d<bestd) {bestd=d;best=j;}
            }
            x[1000+k]=2*best+stage[best];
            current=stage[best] ? to_[x[best]] : from_[x[best]];
            ++stage[best];
        }
        return x;
    }
    Evaluation evaluate(const Genome& x) const override {
        if(x.size()!=1100) return {};
        std::array<bool,1000> selected{};
        for(int j=0;j<50;++j) {int id=x[j];if(id<0||id>=1000||selected[id])return {};selected[id]=true;}
        std::array<bool,100> events{};
        std::array<bool,50> seen{};
        Point p{400,400};int total=0;
        for(int k=1000;k<1100;++k) {
            int e=x[k];if(e<0||e>=100||events[e])return {};events[e]=true;
            int slot=e/2,id=x[slot];Point q=seen[slot] ? to_[id] : from_[id];
            seen[slot]=true;total+=distance(p,q);p=q;
        }
        total+=distance(p,{400,400});
        return {-double(total),std::floor(1e8/(1000.0+total)+0.5),true};
    }
    void write_solution(const Genome& x,std::ostream& out) const override {
        out<<50;for(int j=0;j<50;++j) out<<' '<<x[j]+1;out<<'\n';
        auto path=route(x);out<<path.size();for(auto p:path)out<<' '<<p.x<<' '<<p.y;out<<'\n';
    }
};
} // namespace ahc
