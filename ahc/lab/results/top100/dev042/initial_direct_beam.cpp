// AHC042: direct-board beam search. Original implementation for this project.
#include <bits/stdc++.h>
using namespace std;
using Clock=chrono::steady_clock;
static constexpr int N=20;
static constexpr uint32_t MASK=(1u<<N)-1;
struct State { array<uint32_t,40>x{},o{}; uint64_t hash=0; float h=0; int count=0; };
struct Node { State s; int parent=-1; uint8_t move=0; };
struct Candidate { float h; int parent; uint8_t move; uint64_t hash; bool operator<(Candidate const&b)const{return h<b.h;} };
uint64_t z[2][400]; float dpow[64]; int mode=0;
uint64_t splitmix(uint64_t &s){uint64_t x=(s+=0x9e3779b97f4a7c15ULL);x=(x^(x>>30))*0xbf58476d1ce4e5b9ULL;x=(x^(x>>27))*0x94d049bb133111ebULL;return x^(x>>31);}
float score(State const&s){float ans=0; for(int r=0;r<N;r++){uint32_t m=s.x[r];while(m){int c=__builtin_ctz(m);m&=m-1;int best=100;uint32_t row=s.o[r],col=s.o[N+c];int l=c+1,rt=N-c,u=r+1,d=N-r;
if(!(row&((1u<<c)-1)))best=min(best,l);if(!(row&~((1u<<(c+1))-1)))best=min(best,rt);
if(!(col&((1u<<r)-1)))best=min(best,u);if(!(col&~((1u<<(r+1))-1)))best=min(best,d);
if(best==100)best=min({l,rt,u,d})+10;
ans+=dpow[best];}}return ans;}
State advance_board(State const&s,int move){State t=s;int line=move%20,dir=move/20,idx=(dir<2?line:N+line);uint32_t xx=s.x[idx],oo=s.o[idx];uint32_t nx, no;if(dir%2==0){nx=xx>>1;no=oo>>1;}else{nx=(xx<<1)&MASK;no=(oo<<1)&MASK;}t.x[idx]=nx;t.o[idx]=no;
uint32_t dif=xx^nx;while(dif){int p=__builtin_ctz(dif);dif&=dif-1;int r=dir<2?line:p,c=dir<2?p:line;int alt=dir<2?N+p:p;t.x[alt]^=(1u<<line);t.hash^=z[0][r*20+c];}
dif=oo^no;while(dif){int p=__builtin_ctz(dif);dif&=dif-1;int r=dir<2?line:p,c=dir<2?p:line;int alt=dir<2?N+p:p;t.o[alt]^=(1u<<line);t.hash^=z[1][r*20+c];}
t.count-=__builtin_popcount(xx)-__builtin_popcount(nx);return t;}
vector<int> fallback(State s){vector<int>out;while(s.count){int best=1000,bm=-1;for(int d=0;d<4;d++)for(int i=0;i<N;i++){int idx=(d<2?i:N+i);uint32_t x=s.x[idx],o=s.o[idx];if(!x)continue;int dist=d%2==0?__builtin_ctz(x)+1:20-(31-__builtin_clz(x));bool safe=d%2==0?!(o&((1u<<dist)-1)):!(o&~((1u<<(20-dist))-1));if(safe&&dist<best){best=dist;bm=d*20+i;}}if(bm<0)break;for(int k=0;k<best;k++){s=advance_board(s,bm);out.push_back(bm);}if(!s.count)break;for(int k=0;k<best;k++){int opp=(bm/20^1)*20+bm%20;s=advance_board(s,opp);out.push_back(opp);}}return out;}
int main(int argc,char**argv){auto start=Clock::now();ios::sync_with_stdio(false);cin.tie(nullptr);double seconds=1.8;uint64_t seed=0;int width=600;float exponent=0.65f;for(int i=1;i+1<argc;i+=2){string a=argv[i];if(a=="--seconds")seconds=stod(argv[i+1]);else if(a=="--seed")seed=stoull(argv[i+1]);else if(a=="--width")width=stoi(argv[i+1]);else if(a=="--power")exponent=stof(argv[i+1]);else if(a=="--mode")mode=stoi(argv[i+1]);}
for(auto &t:z)for(auto&v:t)v=splitmix(seed);for(int i=0;i<64;i++)dpow[i]=powf(float(i),exponent);State init;int n;cin>>n;if(n!=20)return 2;for(int r=0;r<N;r++){string row;cin>>row;for(int c=0;c<N;c++)if(row[c]!='.'){int typ=row[c]=='x'?0:1;auto &a=typ?init.o:init.x;a[r]|=1u<<c;a[20+c]|=1u<<r;init.hash^=z[typ][r*20+c];if(!typ)init.count++;}}init.h=score(init);
vector<int>best=fallback(init);vector<Node>pool;pool.reserve(width*220);pool.push_back({init,-1,0});vector<int>beam={0};unordered_set<uint64_t> seen;seen.reserve(width*500);seen.insert(init.hash);long long expansions=0;int depth=0;vector<Candidate>candidates;candidates.reserve(width*80);auto elapsed=[&](){return chrono::duration<double>(Clock::now()-start).count();};
for(depth=1;depth<(int)best.size()&&elapsed()<seconds*0.98;depth++){candidates.clear();for(int p:beam){auto const&s=pool[p].s;for(int d=0;d<4;d++)for(int i=0;i<N;i++){int idx=(d<2?i:N+i);if(!s.x[idx])continue;if(s.o[idx]&(1u<<(d%2==0?0:19)))continue;int mv=d*20+i;State t=advance_board(s,mv);expansions++;if(t.count==0){vector<int>ans{mv};for(int a=p;pool[a].parent!=-1;a=pool[a].parent)ans.push_back(pool[a].move);reverse(ans.begin(),ans.end());best=move(ans);goto finish;}if(seen.count(t.hash))continue;t.h=score(t);candidates.push_back({t.h,p,(uint8_t)mv,t.hash});}if((expansions&4095)==0&&elapsed()>seconds*0.98)goto finish;}
if(candidates.empty())break;sort(candidates.begin(),candidates.end());beam.clear();for(auto const&c:candidates){if(!seen.insert(c.hash).second)continue;State t=advance_board(pool[c.parent].s,c.move);t.h=c.h;beam.push_back(pool.size());pool.push_back({t,c.parent,c.move});if((int)beam.size()>=width)break;}}
finish: for(int m:best)cout<<"LRUD"[m/20]<<' '<<m%20<<'\n';cerr<<"{\"operations\":"<<best.size()<<",\"seconds\":"<<elapsed()<<",\"depth\":"<<depth<<",\"expansions\":"<<expansions<<"}\n";
}
