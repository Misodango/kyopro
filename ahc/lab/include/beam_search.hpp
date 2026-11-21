#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace ahc {
// Generic discrete-state beam search. Adapter supplies actions, transition,
// a smaller-is-better heuristic, goal test, and a 64-bit state hash.
// Neither this kernel nor its duplicate table depends on an AHC problem.
class BeamHashSet {
    std::vector<uint64_t> keys_;
    std::vector<uint32_t> stamps_;
    uint32_t epoch_=1;
    size_t mask_=0;
public:
    explicit BeamHashSet(size_t capacity) {
        size_t n=1;while(n<capacity*2)n*=2;
        keys_.resize(n);stamps_.resize(n);mask_=n-1;
    }
    void clear(){if(++epoch_==0){std::fill(stamps_.begin(),stamps_.end(),0);epoch_=1;}}
    bool contains(uint64_t key)const {
        size_t i=(key^(key>>32))&mask_;
        while(stamps_[i]==epoch_){if(keys_[i]==key)return true;i=(i+1)&mask_;}return false;
    }
    bool insert(uint64_t key) {
        size_t i=(key^(key>>32))&mask_;
        while(stamps_[i]==epoch_){if(keys_[i]==key)return false;i=(i+1)&mask_;}
        stamps_[i]=epoch_;keys_[i]=key;return true;
    }
};
struct BeamOptions {int width=600,max_depth=200,max_actions=80;};
template<class Action>struct BeamResult {std::vector<Action> actions; bool solved=false, timed_out=false;uint64_t expanded=0;int depth=0;};
template<class State,class Adapter>
auto beam_search(const State& initial,const Adapter& adapter,const BeamOptions& options,
                 std::chrono::steady_clock::time_point deadline) -> BeamResult<typename Adapter::Action> {
    using Action=typename Adapter::Action;
    struct Node{State state;int parent;Action action;};
    struct Candidate{double value;int parent;Action action;uint64_t hash;bool operator<(const Candidate&b)const{return value!=b.value?value<b.value:hash<b.hash;}};
    BeamResult<Action> result;
    std::vector<Node> nodes;nodes.reserve(options.width*(options.max_depth+1));nodes.push_back({initial,-1,Action{}});
    std::vector<int> beam{0};std::vector<Candidate> candidates;candidates.reserve(options.width*options.max_actions);
    BeamHashSet visited(size_t(options.width)*(options.max_depth+1)+1);
    BeamHashSet layer(size_t(options.width)*options.max_actions+1);visited.insert(adapter.hash(initial));
    if(adapter.is_goal(initial)){result.solved=true;return result;}
    for(int depth=1;depth<=options.max_depth;depth++){
        result.depth=depth;candidates.clear();layer.clear();
        for(int parent:beam){
            if(std::chrono::steady_clock::now()>=deadline){result.timed_out=true;return result;}
            bool done=false;
            adapter.actions(nodes[parent].state,[&](Action action){
                if(done)return;
                State next=adapter.transition(nodes[parent].state,action);++result.expanded;
                if(adapter.is_goal(next)){
                    result.solved=true;result.actions.push_back(action);
                    for(int p=parent;nodes[p].parent!=-1;p=nodes[p].parent)result.actions.push_back(nodes[p].action);
                    std::reverse(result.actions.begin(),result.actions.end());done=true;return;
                }
                uint64_t hash=adapter.hash(next);
                if(visited.contains(hash)||!layer.insert(hash))return;
                candidates.push_back({adapter.heuristic(next),parent,action,hash});
            });
            if(done)return result;
        }
        if(candidates.empty())return result;
        if((int)candidates.size()>options.width){std::nth_element(candidates.begin(),candidates.begin()+options.width,candidates.end());candidates.resize(options.width);}
        std::sort(candidates.begin(),candidates.end());beam.clear();
        for(const auto& candidate:candidates){
            State next=adapter.transition(nodes[candidate.parent].state,candidate.action);
            visited.insert(candidate.hash);beam.push_back(int(nodes.size()));nodes.push_back({std::move(next),candidate.parent,candidate.action});
        }
    }
    return result;
}
} // namespace ahc

namespace ahc {
// Remove unnecessary actions only after replaying the whole candidate path.
// This is problem independent; is_legal() must reject irreversible violations.
template<class State,class Adapter>
void reduce_actions(const State& initial,std::vector<typename Adapter::Action>& actions,
                    const Adapter& adapter,std::chrono::steady_clock::time_point deadline) {
    using Action=typename Adapter::Action;
    auto legal_goal=[&](const std::vector<Action>& path){
        State state=initial;
        for(Action action:path){if(!adapter.is_legal(state,action))return false;state=adapter.transition(state,action);}
        return adapter.is_goal(state);
    };
    bool changed=true;
    while(changed&&std::chrono::steady_clock::now()<deadline){
        changed=false;
        for(int length=1;length<=4;length++)for(int i=int(actions.size())-length;i>=0;i--){
            if(std::chrono::steady_clock::now()>=deadline)return;
            auto candidate=actions;candidate.erase(candidate.begin()+i,candidate.begin()+i+length);
            if(legal_goal(candidate)){actions=std::move(candidate);changed=true;i=std::min(i,int(actions.size())-length+1);}
        }
    }
    for(int i=int(actions.size())-1;i>=0;i--)for(int j=i-1;j>=0;j--){
        if(std::chrono::steady_clock::now()>=deadline)return;
        auto candidate=actions;candidate.erase(candidate.begin()+i);candidate.erase(candidate.begin()+j);
        if(legal_goal(candidate)){actions=std::move(candidate);i=int(actions.size());break;}
    }
}
} // namespace ahc
