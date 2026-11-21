#pragma once
#include "../include/problem.hpp"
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
