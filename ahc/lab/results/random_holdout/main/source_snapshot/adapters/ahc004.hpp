#pragma once
#include "../include/problem.hpp"
#include <array>
#include <queue>

namespace ahc {
// Raw board representation: the optimizer sees only bounded categorical cells.
class AHC004 final : public Problem {
    struct Node {
        std::array<int,9> next;
        int fail=0, output=0, multiplicity=0;
        Node() { next.fill(-1); }
    };
    int n_=0, m_=0, maxlen_=0;
    std::vector<std::string> words_;
    std::vector<Node> ac_{1};
    mutable std::vector<uint32_t> seen_;
    mutable uint32_t epoch_=0;
    void build_automaton() {
        for (const auto& w : words_) {
            int v=0;
            for(char c:w) {
                int a=c-'A';
                if(ac_[v].next[a]<0) {
                    int j=static_cast<int>(ac_.size());
                    ac_[v].next[a]=j;
                    ac_.emplace_back();
                }
                v=ac_[v].next[a];
            }
            ++ac_[v].multiplicity;
        }
        std::queue<int> q;
        for(int c=0;c<9;++c) {
            int v=ac_[0].next[c];
            if(v<0) ac_[0].next[c]=0;
            else q.push(v);
        }
        while(!q.empty()) {
            int v=q.front();q.pop();
            int f=ac_[v].fail;
            ac_[v].output=ac_[f].multiplicity ? f : ac_[f].output;
            for(int c=0;c<9;++c) {
                int u=ac_[v].next[c];
                if(u<0) ac_[v].next[c]=ac_[f].next[c];
                else { ac_[u].fail=ac_[f].next[c]; q.push(u); }
            }
        }
        seen_.assign(ac_.size(),0);
    }
public:
    explicit AHC004(std::istream& in) {
        if(!(in>>n_>>m_) || n_<=0 || n_>100 || m_<=0) throw std::runtime_error("AHC004: invalid header");
        words_.resize(m_);
        for(auto& w:words_) {
            if(!(in>>w) || w.empty() || static_cast<int>(w.size())>n_) throw std::runtime_error("AHC004: invalid word");
            for(char c:w) if(c<'A'||c>'H') throw std::runtime_error("AHC004: invalid alphabet");
            maxlen_=std::max(maxlen_,static_cast<int>(w.size()));
        }
        build_automaton();
    }
    std::string name() const override { return "ahc004"; }
    Schema schema() const override { return {{{0,n_*n_,Kind::Categorical,0,8,"board"}}}; }
    int word_count() const { return m_; }
    Genome longest_first_order() const {
        Genome order(m_);std::iota(order.begin(),order.end(),0);
        std::stable_sort(order.begin(),order.end(),[&](int a,int b){return words_[a].size()>words_[b].size();});
        return order;
    }
    // Shared constructive rule: used unchanged by the raw-board initial
    // solution and by the word-order representation ablation.
    Genome decode_order(const Genome& order) const {
        if(static_cast<int>(order.size())!=m_)throw std::invalid_argument("AHC004: word order size");
        std::vector<bool> used(m_,false);
        for(int id:order) {
            if(id<0||id>=m_||used[id])throw std::invalid_argument("AHC004: word order must be a permutation");
            used[id]=true;
        }
        Genome x(n_*n_,8);
        for(int wi:order) {
            const auto& w=words_[wi]; int best=-1, br=0,bc=0,bd=0;
            for(int d=0;d<2;++d) for(int r=0;r<n_;++r) for(int c=0;c<n_;++c) {
                int overlap=0; bool compatible=true;
                for(int k=0;k<static_cast<int>(w.size());++k) {
                    int rr=(r+(d?k:0))%n_, cc=(c+(d?0:k))%n_, a=x[rr*n_+cc];
                    if(a!=8 && a!=w[k]-'A') {compatible=false;break;}
                    overlap+=(a!=8);
                }
                if(compatible && overlap>best) { best=overlap;br=r;bc=c;bd=d; }
            }
            if(best>=0) for(int k=0;k<static_cast<int>(w.size());++k)
                x[((br+(bd?k:0))%n_)*n_+(bc+(bd?0:k))%n_]=w[k]-'A';
        }
        return x;
    }
    Genome initial(std::mt19937_64&) const override {
        return decode_order(longest_first_order());
    }
    Evaluation evaluate(const Genome& x) const override {
        if(static_cast<int>(x.size())!=n_*n_) return {};
        int blanks=0;
        for(int a:x) { if(a<0 || a>8) return {}; blanks+=(a==8); }
        if(++epoch_==0) { std::fill(seen_.begin(),seen_.end(),0);epoch_=1; }
        int matched=0;
        for(int d=0;d<2;++d) for(int r=0;r<n_;++r) {
            int v=0;
            for(int k=0;k<n_+maxlen_-1;++k) {
                int index=d ? (k%n_)*n_+r : r*n_+(k%n_);
                v=ac_[v].next[x[index]];
                int u=ac_[v].multiplicity ? v : ac_[v].output;
                while(u) {
                    if(seen_[u]!=epoch_) { seen_[u]=epoch_; matched+=ac_[u].multiplicity; }
                    u=ac_[u].output;
                }
            }
        }
        double raw=matched<m_ ? 1e8*matched/m_ : 1e8*(2.0*n_*n_)/(2.0*n_*n_-blanks);
        return {raw/1e8,std::floor(raw+0.5),true};
    }
    void write_solution(const Genome& x,std::ostream& out) const override {
        for(int r=0;r<n_;++r) { for(int c=0;c<n_;++c) out<<(x[r*n_+c]==8?'.':char('A'+x[r*n_+c])); out<<'\n'; }
    }
};
} // namespace ahc
