#include <cassert>
#include <chrono>
#include <cmath>
#include "../../../include/beam_search.hpp"
struct Line {
 using Action=int;
 uint64_t hash(int s)const{return static_cast<uint64_t>(s+100);}
 bool is_goal(int s)const{return s==4;}
 bool is_legal(int s,int a)const{return std::abs(a)==1&&s+a>=0&&s+a<=6;}
 int transition(int s,int a)const{return s+a;}
 double heuristic(int s)const{return std::abs(s-4);}
 template<class E>void actions(int s,const E&e)const{for(int a:{-1,1})if(is_legal(s,a))e(a);}
};
int main(){
 Line a;auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
 auto r=ahc::beam_search(0,a,ahc::BeamOptions{8,12,2},deadline);
 assert(r.solved&&r.actions.size()==4);
 std::vector<int>path{1,1,-1,-1,1,1,1,1,1,-1};
 ahc::reduce_actions(0,path,a,deadline);
 assert(path.size()==4);int s=0;for(int p:path){assert(a.is_legal(s,p));s=a.transition(s,p);}assert(a.is_goal(s));
 auto timeout=ahc::beam_search(0,a,ahc::BeamOptions{8,12,2},std::chrono::steady_clock::now()-std::chrono::seconds(1));
 assert(timeout.timed_out&&!timeout.solved);
}
