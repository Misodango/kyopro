#pragma once
#include "../include/problem.hpp"
#include <array>

namespace ahc {
// Minimal constructive decoder: word permutation, overlap, nearest-key typing.
// No search operators or problem-specific search schedule are defined here.
class AHC028 final : public Problem {
    int n_=0,m_=0,start_=0;
    std::vector<std::string> words_;
    std::vector<std::array<int,26>> nearest_,typing_cost_;
    std::vector<int> overlap_;

    int append(int word,int previous,int& position,std::vector<int>* route=nullptr) const {
        int shared=previous<0 ? 0 : overlap_[previous*m_+word];
        int cost=0;
        for(int k=shared;k<5;++k) {
            int letter=words_[word][k]-'A';
            cost+=typing_cost_[position][letter];
            position=nearest_[position][letter];
            if(route)route->push_back(position);
        }
        return cost;
    }
    bool valid_order(const Genome& order) const {
        if(static_cast<int>(order.size())!=m_)return false;
        std::vector<bool> seen(m_,false);
        for(int word:order) {
            if(word<0||word>=m_||seen[word])return false;
            seen[word]=true;
        }
        return true;
    }
public:
    explicit AHC028(std::istream& in) {
        int sr,sc;
        if(!(in>>n_>>m_>>sr>>sc)||n_<=0||n_>30||m_<=0||m_>1000
           ||sr<0||sr>=n_||sc<0||sc>=n_)throw std::runtime_error("AHC028: invalid header");
        start_=sr*n_+sc;
        std::array<std::vector<int>,26> cells;
        for(int r=0;r<n_;++r) {
            std::string row;
            if(!(in>>row)||static_cast<int>(row.size())!=n_)throw std::runtime_error("AHC028: invalid keyboard row");
            for(int c=0;c<n_;++c) {
                if(row[c]<'A'||row[c]>'Z')throw std::runtime_error("AHC028: invalid keyboard letter");
                cells[row[c]-'A'].push_back(r*n_+c);
            }
        }
        words_.resize(m_);
        for(auto& word:words_) {
            if(!(in>>word)||word.size()!=5)throw std::runtime_error("AHC028: expected five-letter words");
            for(char c:word)if(c<'A'||c>'Z'||cells[c-'A'].empty())throw std::runtime_error("AHC028: untypeable word");
        }
        nearest_.resize(n_*n_);typing_cost_.resize(n_*n_);
        for(int from=0;from<n_*n_;++from)for(int letter=0;letter<26;++letter) {
            int best=-1,best_cost=1000000000;
            for(int to:cells[letter]) {
                int cost=std::abs(from/n_-to/n_)+std::abs(from%n_-to%n_)+1;
                if(cost<best_cost){best=to;best_cost=cost;}
            }
            nearest_[from][letter]=best;typing_cost_[from][letter]=best_cost;
        }
        overlap_.assign(m_*m_,0);
        for(int a=0;a<m_;++a)for(int b=0;b<m_;++b)
            for(int shared=1;shared<=5;++shared)
                if(words_[a].compare(5-shared,shared,words_[b],0,shared)==0)
                    overlap_[a*m_+b]=shared;
    }
    std::string name() const override {return "ahc028";}
    Schema schema() const override {return {{{0,m_,Kind::Permutation,0,m_-1,"word-order"}}};}
    Genome initial(std::mt19937_64&) const override {
        Genome order;order.reserve(m_);
        std::vector<bool> used(m_,false);
        int position=start_,previous=-1;
        for(int k=0;k<m_;++k) {
            int best=-1,best_cost=1000000000,best_end=position;
            for(int word=0;word<m_;++word)if(!used[word]) {
                int end=position,cost=append(word,previous,end);
                if(cost<best_cost){best=word;best_cost=cost;best_end=end;}
            }
            order.push_back(best);used[best]=true;previous=best;position=best_end;
        }
        return order;
    }
    Evaluation evaluate(const Genome& order) const override {
        if(!valid_order(order))return {};
        int position=start_,previous=-1,total=0;
        for(int word:order){total+=append(word,previous,position);previous=word;}
        // Every requested word is explicitly embedded by the overlap decoder.
        return {-double(total),double(std::max(10000-total,1001)),true};
    }
    void write_solution(const Genome& order,std::ostream& out) const override {
        if(!valid_order(order))throw std::runtime_error("AHC028: word order is not a permutation");
        std::vector<int> route;route.reserve(5*m_);
        int position=start_,previous=-1;
        for(int word:order){append(word,previous,position,&route);previous=word;}
        for(int key:route)out<<key/n_<<' '<<key%n_<<'\n';
    }
};
} // namespace ahc
