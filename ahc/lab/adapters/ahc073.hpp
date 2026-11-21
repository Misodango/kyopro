#pragma once
#include "../include/problem.hpp"
#include <array>
#include <sstream>

namespace ahc {
// Rules-based decoder: at most one teleport per destination leg.
// The generic engine chooses initial circles and which circle to use on each leg.
class AHC073 final : public Problem {
    struct Point { int r, c; };
    struct Leg { bool jump; int circle; Point depart, land; int cost; };
    int n_, m_, k_, t_;
    Point start_;
    std::vector<Point> goals_;
    static int distance(Point a, Point b) {
        return std::abs(a.r-b.r)+std::abs(a.c-b.c);
    }
    Leg plan(Point p, Point g, const std::vector<Point>& circles, int choice) const {
        Leg z{false,-1,p,p,distance(p,g)};
        if(choice <= 0 || choice > k_) return z;
        int id=choice-1;
        Point c=circles[id];
        // Departures must keep both departure and reflected landing in bounds.
        Point q{std::clamp(p.r,std::max(0,2*c.r-n_+1),std::min(n_-1,2*c.r)),
                std::clamp(p.c,std::max(0,2*c.c-n_+1),std::min(n_-1,2*c.c))};
        Point land{2*c.r-q.r,2*c.c-q.c};
        int cost=distance(p,q)+1+distance(land,g);
        if(cost < z.cost) z={true,id,q,land,cost};
        return z;
    }
    bool genome_ok(const Genome& x) const {
        if(static_cast<int>(x.size())!=2*k_+m_) return false;
        for(int j=0;j<2*k_;++j) if(x[j]<0 || x[j]>=n_) return false;
        for(int j=2*k_;j<2*k_+m_;++j) if(x[j]<0 || x[j]>k_) return false;
        return true;
    }
    std::vector<Point> circles_of(const Genome& x) const {
        std::vector<Point> c(k_);
        for(int j=0;j<k_;++j) c[j]={x[2*j],x[2*j+1]};
        return c;
    }
public:
    explicit AHC073(std::istream& in) {
        if(!(in>>n_>>m_>>k_>>t_>>start_.r>>start_.c))
            throw std::runtime_error("invalid AHC073 input header");
        if(n_<=0 || m_<=0 || k_<=0 || t_<0)
            throw std::runtime_error("invalid AHC073 dimensions");
        goals_.resize(m_);
        for(auto& g:goals_) if(!(in>>g.r>>g.c))
            throw std::runtime_error("truncated AHC073 destinations");
    }
    std::string name() const override { return "ahc073"; }
    Schema schema() const override {
        return {{{0,2*k_,Kind::Integer,0,n_-1,"circle_coordinates"},
                 {2*k_,2*k_+m_,Kind::Categorical,0,k_,"leg_circle_or_walk"}}};
    }
    Genome initial(std::mt19937_64&) const override {
        Genome x(2*k_+m_,0);
        for(int j=0;j<k_;++j) {
            Point a=j==0?start_:goals_[(j-1)%m_], b=goals_[j%m_];
            x[2*j]=(a.r+b.r)/2; x[2*j+1]=(a.c+b.c)/2;
        }
        auto circles=circles_of(x); Point p=start_;
        for(int j=0;j<m_;++j) {
            Leg best=plan(p,goals_[j],circles,0);
            for(int c=1;c<=k_;++c) {
                Leg cand=plan(p,goals_[j],circles,c);
                if(cand.cost<best.cost) { best=cand; x[2*k_+j]=c; }
            }
            if(best.jump) circles[best.circle]=best.depart;
            p=goals_[j];
        }
        return x;
    }
    Evaluation evaluate(const Genome& x) const override {
        if(!genome_ok(x)) return {};
        auto circles=circles_of(x); Point p=start_; int cost=0;
        for(int j=0;j<m_;++j) {
            Leg z=plan(p,goals_[j],circles,x[2*k_+j]); cost+=z.cost;
            if(z.jump) circles[z.circle]=z.depart;
            p=goals_[j];
        }
        if(cost>t_) return {};
        double score=m_+t_-cost+1;
        return {score,score,true};
    }
    void write_solution(const Genome& x,std::ostream& out) const override {
        if(!genome_ok(x)) throw std::runtime_error("invalid AHC073 genome");
        auto circles=circles_of(x);
        for(Point c:circles) out<<c.r<<' '<<c.c<<'\n';
        Point p=start_;
        auto walk=[&](Point q) {
            while(p.r<q.r) { out<<"D\n"; ++p.r; }
            while(p.r>q.r) { out<<"U\n"; --p.r; }
            while(p.c<q.c) { out<<"R\n"; ++p.c; }
            while(p.c>q.c) { out<<"L\n"; --p.c; }
        };
        for(int j=0;j<m_;++j) {
            Leg z=plan(p,goals_[j],circles,x[2*k_+j]);
            if(z.jump) {
                walk(z.depart); Point c=circles[z.circle];
                out<<"J "<<c.r<<' '<<c.c<<'\n';
                circles[z.circle]=z.depart; p=z.land;
            }
            walk(goals_[j]);
        }
    }
};
} // namespace ahc
