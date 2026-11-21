#pragma once
#include "../include/problem.hpp"
#include <utility>

namespace ahc {
// The official statement's push-then-restore hint is the entire decoder.
// Generic search changes only Oni priority and a categorical safe direction.
class AHC042 final : public Problem {
    struct Primitive {
        char direction;
        int line, distance;
        uint64_t removed;
    };
    int n_=0, count_=0, size_=0;
    std::vector<std::vector<Primitive>> choices_;
    std::vector<int> choice_gene_;
    Schema schema_;
    uint64_t all_=0;

    static char opposite(char d) {
        if(d=='U')return 'D';if(d=='D')return 'U';
        if(d=='L')return 'R';return 'L';
    }
    int decode(const Genome& genome, std::ostream* output=nullptr) const {
        if(static_cast<int>(genome.size())!=size_)return -1;
        uint64_t seen=0;
        for(int p=0;p<count_;++p) {
            int id=genome[p];
            if(id<0 || id>=count_ || (seen&(1ULL<<id)))return -1;
            seen|=1ULL<<id;
        }
        for(int id=0;id<count_;++id)if(choice_gene_[id]>=0) {
            int option=genome[choice_gene_[id]];
            if(option<0 || option>=static_cast<int>(choices_[id].size()))return -1;
        }
        uint64_t remaining=all_;
        int operations=0;
        for(int p=0;p<count_;++p) {
            int id=genome[p];
            if(!(remaining&(1ULL<<id)))continue;
            int option=choice_gene_[id]<0 ? 0 : genome[choice_gene_[id]];
            const auto& primitive=choices_[id][option];
            remaining&=~primitive.removed;
            // Until the last removal, restoring preserves all original
            // coordinates of surviving pieces. The final restoration is idle.
            int passes=remaining ? 2 : 1;
            operations+=passes*primitive.distance;
            if(output)for(int pass=0;pass<passes;++pass)
                for(int k=0;k<primitive.distance;++k)
                    *output<<(pass ? opposite(primitive.direction) : primitive.direction)
                           <<' '<<primitive.line<<'\n';
        }
        return remaining || operations>4*n_*n_ ? -1 : operations;
    }
public:
    explicit AHC042(std::istream& input) {
        if(!(input>>n_) || n_<1 || n_>30)throw std::runtime_error("AHC042: invalid board size");
        std::vector<std::string> board(n_);
        std::vector<std::pair<int,int>> oni;
        std::vector<std::vector<int>> id(n_,std::vector<int>(n_,-1));
        int fuku=0;
        for(int r=0;r<n_;++r) {
            if(!(input>>board[r]) || static_cast<int>(board[r].size())!=n_)
                throw std::runtime_error("AHC042: invalid board row");
            for(int c=0;c<n_;++c) {
                if(board[r][c]=='x') {
                    id[r][c]=static_cast<int>(oni.size());oni.push_back({r,c});
                } else if(board[r][c]=='o')++fuku;
                else if(board[r][c]!='.')throw std::runtime_error("AHC042: invalid cell");
            }
        }
        count_=static_cast<int>(oni.size());
        if(count_!=2*n_ || fuku!=2*n_ || count_>63)
            throw std::runtime_error("AHC042: expected 2N Oni and 2N Fuku");
        all_=(1ULL<<count_)-1;size_=count_;
        choices_.resize(count_);choice_gene_.assign(count_,-1);
        schema_.blocks.push_back({0,count_,Kind::Permutation,0,count_-1,"oni-priority"});
        const char dirs[4]={'U','D','L','R'};
        const int dr[4]={-1,1,0,0},dc[4]={0,0,-1,1};
        for(int v=0;v<count_;++v) {
            auto [r,c]=oni[v];
            for(int d=0;d<4;++d) {
                bool safe=true;uint64_t removed=0;int distance=0;
                for(int rr=r,cc=c;0<=rr&&rr<n_&&0<=cc&&cc<n_;rr+=dr[d],cc+=dc[d]) {
                    ++distance;
                    if(board[rr][cc]=='o')safe=false;
                    if(id[rr][cc]>=0)removed|=1ULL<<id[rr][cc];
                }
                if(safe)choices_[v].push_back({dirs[d],d<2?c:r,distance,removed});
            }
            if(choices_[v].empty())throw std::runtime_error("AHC042: initial safe-exit guarantee violated");
            // The baseline picks the shortest safe exit, with U,D,L,R ties.
            std::stable_sort(choices_[v].begin(),choices_[v].end(),[](const Primitive& a,const Primitive& b){return a.distance<b.distance;});
            if(choices_[v].size()>1) {
                choice_gene_[v]=size_++;
                schema_.blocks.push_back({size_-1,size_,Kind::Categorical,0,static_cast<int>(choices_[v].size())-1,"safe-direction"});
            }
        }
    }
    std::string name() const override { return "ahc042"; }
    Schema schema() const override { return schema_; }
    Genome initial(std::mt19937_64&) const override {
        Genome genome(size_,0);std::iota(genome.begin(),genome.begin()+count_,0);return genome;
    }
    Evaluation evaluate(const Genome& genome) const override {
        int moves=decode(genome);
        if(moves<0)return {};
        return {-double(moves),double(8*n_*n_-moves),true};
    }
    void write_solution(const Genome& genome,std::ostream& output) const override {
        if(decode(genome,&output)<0)throw std::runtime_error("AHC042: invalid genome");
    }
};
} // namespace ahc
