#pragma once
#include "../include/problem.hpp"
#include <array>
#include <queue>

namespace ahc {
class AHC009 final : public Problem {
    int start_=0,target_=0;
    double forget_=0;
    std::array<std::array<int,400>,4> next_{};
    std::array<int,400> distance_{};
    static constexpr const char* commands_="UDLR";
    std::array<double,400> advance(const std::array<double,400>& current,int action) const {
        std::array<double,400> result{};
        for(int v=0;v<400;++v) {
            result[v]+=current[v]*forget_;
            result[next_[action][v]]+=current[v]*(1.0-forget_);
        }
        return result;
    }
public:
    explicit AHC009(std::istream& in) {
        int sr,sc,tr,tc;
        if(!(in>>sr>>sc>>tr>>tc>>forget_)||sr<0||sr>=20||sc<0||sc>=20||tr<0||tr>=20||tc<0||tc>=20||forget_<0||forget_>1)
            throw std::runtime_error("AHC009: invalid header");
        start_=sr*20+sc;target_=tr*20+tc;
        std::array<std::string,20> h;
        std::array<std::string,19> v;
        for(auto& s:h)if(!(in>>s)||s.size()!=19||s.find_first_not_of("01")!=std::string::npos)throw std::runtime_error("AHC009: invalid horizontal walls");
        for(auto& s:v)if(!(in>>s)||s.size()!=20||s.find_first_not_of("01")!=std::string::npos)throw std::runtime_error("AHC009: invalid vertical walls");
        for(int r=0;r<20;++r)for(int c=0;c<20;++c) {
            int u=r*20+c;
            next_[0][u]=(r>0&&v[r-1][c]=='0')?u-20:u;
            next_[1][u]=(r<19&&v[r][c]=='0')?u+20:u;
            next_[2][u]=(c>0&&h[r][c-1]=='0')?u-1:u;
            next_[3][u]=(c<19&&h[r][c]=='0')?u+1:u;
        }
        distance_.fill(1000000);distance_[target_]=0;
        std::queue<int> q;q.push(target_);
        while(!q.empty()) {
            int u=q.front();q.pop();
            for(int d=0;d<4;++d) {int v=next_[d][u];if(distance_[v]>distance_[u]+1){distance_[v]=distance_[u]+1;q.push(v);}}
        }
        if(distance_[start_]>=1000000)throw std::runtime_error("AHC009: target unreachable");
    }
    std::string name() const override {return "ahc009";}
    Schema schema() const override {return {{{0,200,Kind::Categorical,0,3,"commands"}}};}
    Genome initial(std::mt19937_64&) const override {
        Genome x(200);std::array<double,400> current{};current[start_]=1;
        for(int t=0;t<200;++t) {
            int best=0;double best_potential=1e100;
            for(int d=0;d<4;++d) {
                double potential=0;
                for(int v=0;v<400;++v)potential+=current[v]*distance_[next_[d][v]];
                if(potential<best_potential){best_potential=potential;best=d;}
            }
            x[t]=best;current=advance(current,best);current[target_]=0;
        }
        return x;
    }
    Evaluation evaluate(const Genome& x) const override {
        if(x.size()!=200)return {};
        std::array<double,400> current{};current[start_]=1;
        double expected=0;
        for(int t=0;t<200;++t) {
            int action=x[t];if(action<0||action>=4)return {};
            current=advance(current,action);
            expected+=current[target_]*(400-t);
            current[target_]=0;
        }
        return {expected,std::floor(250000.0*expected+0.5),true};
    }
    void write_solution(const Genome& x,std::ostream& out) const override {for(int d:x)out<<commands_[d];out<<'\n';}
};
} // namespace ahc
