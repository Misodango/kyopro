#pragma once
#include "../include/problem.hpp"
#include <array>

namespace ahc {
class AHC001 : public Problem {
    int n;
    std::vector<int> px,py,desired;
    using Rect=std::array<int,4>;
    static bool overlap(const Rect& a,const Rect& b){
        return std::max(a[0],b[0])<std::min(a[2],b[2]) && std::max(a[1],b[1])<std::min(a[3],b[3]);
    }
    Rect rect(const Genome& g,int i)const{return {px[i]-g[4*i],py[i]-g[4*i+1],px[i]+1+g[4*i+2],py[i]+1+g[4*i+3]};}
    double value(const Rect& r,int i) const {
        double a=(double)(r[2]-r[0])*(r[3]-r[1]);
        double q=std::min(a,(double)desired[i])/std::max(a,(double)desired[i]);
        return 1.-(1.-q)*(1.-q);
    }
public:
    explicit AHC001(std::istream& in){
        if(!(in>>n)||n<1||n>200)throw std::runtime_error("invalid AHC001 n");
        px.resize(n);py.resize(n);desired.resize(n);
        for(int i=0;i<n;++i)if(!(in>>px[i]>>py[i]>>desired[i]))throw std::runtime_error("short AHC001 input");
    }
    std::string name()const override{return "ahc001";}
    Schema schema()const override{
        Schema s;
        for(int i=0;i<n;++i) {
            std::array<int,4> hi={px[i],py[i],9999-px[i],9999-py[i]};
            for(int k=0;k<4;++k)s.blocks.push_back({4*i+k,4*i+k+1,Kind::Integer,0,hi[k],"extent"});
        }
        return s;
    }
    Genome initial(std::mt19937_64&)const override{
        // A deterministic balanced expansion baseline. Search is entirely in search.hpp.
        Genome g(4*n,0);
        std::vector<Rect> rs(n);
        for(int i=0;i<n;++i)rs[i]=rect(g,i);
        for(int pass=0;pass<12;++pass)for(int i=0;i<n;++i){
            auto r=rs[i];
            int w=r[2]-r[0],h=r[3]-r[1];
            if((long long)w*h>=desired[i])continue;
            int preferred=w<h?0:1;
            for(int trial=0;trial<4;++trial){
                int side=(preferred+trial)%4;
                int orth=(side%2==0 ? h:w);
                int dim=(side%2==0 ? w:h);
                int want=std::max(0,(int)(std::sqrt((double)desired[i]))-dim);
                if(pass>=6)want=std::max(0,desired[i]/orth-dim);
                if(want==0)continue;
                int lo=0,hi=want;
                while(lo<hi){
                    int m=(lo+hi+1)/2;auto t=r;
                    if(side<2)t[side]-=m;else t[side]+=m;
                    bool ok=t[0]>=0&&t[1]>=0&&t[2]<=10000&&t[3]<=10000;
                    if(ok)for(int j=0;j<n;++j)if(j!=i&&overlap(t,rs[j])){ok=false;break;}
                    if(ok)lo=m;else hi=m-1;
                }
                if(side<2)r[side]-=lo;else r[side]+=lo;
                rs[i]=r;w=r[2]-r[0];h=r[3]-r[1];
            }
        }
        for(int i=0;i<n;++i){g[4*i]=px[i]-rs[i][0];g[4*i+1]=py[i]-rs[i][1];g[4*i+2]=rs[i][2]-px[i]-1;g[4*i+3]=rs[i][3]-py[i]-1;}
        return g;
    }
    Evaluation evaluate(const Genome& g)const override{
        if((int)g.size()!=4*n)return {};
        std::vector<Rect> rs(n);double sum=0;
        for(int i=0;i<n;++i){
            rs[i]=rect(g,i);const auto&r=rs[i];
            if(r[0]<0||r[1]<0||r[2]>10000||r[3]>10000||r[0]>=r[2]||r[1]>=r[3])return {};
            for(int j=0;j<i;++j)if(overlap(r,rs[j]))return {};
            sum+=value(r,i);
        }
        return {sum/n,(double)std::llround(1e9*sum/n),true};
    }
    void write_solution(const Genome& g,std::ostream& out)const override{
        for(int i=0;i<n;++i){auto r=rect(g,i);out<<r[0]<<' '<<r[1]<<' '<<r[2]<<' '<<r[3]<<'\n';}
    }
};
} // namespace ahc
