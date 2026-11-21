// AHC051 planar-DAG optimizer. Geometry: Bowyer-Watson triangulation.
// Conceptual reference: arr28's official-hosted editorial, 2025-08-11,
// https://atcoder.jp/contests/ahc051/editorial/13660 . Independently implemented.
#include <bits/stdc++.h>
using namespace std;
using Clock=chrono::steady_clock;
struct Point {double x,y;};
struct Triangle {int a,b,c; double x,y,r;};
struct Node {int type=0,a=-1,b=-1;};
static vector<int> assignment(const vector<vector<double>>& w) {
 int n=w.size();vector<double> u(n+1),v(n+1);vector<int> p(n+1),way(n+1);
 for(int i=1;i<=n;i++){p[0]=i;int j0=0;vector<double> mn(n+1,1e100);vector<char> used(n+1);
 do {used[j0]=1;int i0=p[j0],j1=0;double d=1e100;
 for(int j=1;j<=n;j++)if(!used[j]){double cur=-w[i0-1][j-1]-u[i0]-v[j];if(cur<mn[j])mn[j]=cur,way[j]=j0;if(mn[j]<d)d=mn[j],j1=j;}
 for(int j=0;j<=n;j++)if(used[j])u[p[j]]+=d,v[j]-=d;else mn[j]-=d;j0=j1;
 }while(p[j0]);do {int j1=way[j0];p[j0]=p[j1];j0=j1;}while(j0);}
 vector<int> a(n);for(int j=1;j<=n;j++)a[p[j]-1]=j-1;return a;
}
struct Solver {
 int n,m,k,V,root;double seconds=1.8;uint64_t seed=0;mt19937_64 rng;Clock::time_point start;
 vector<Point> xy; vector<array<double,20>> prob,flow,back;
 vector<vector<int>> und,adj;vector<int> order,label;vector<Node> nodes,bestnodes;vector<int> bestlabel;int bestroot;double best=-1;long long passes=0,changes=0;
 double elapsed(){return chrono::duration<double>(Clock::now()-start).count();}
 double uni(){return (rng()>>11)*0x1.0p-53;}
 Triangle triangle(int a,int b,int c,const vector<Point>&p){
 auto A=p[a],B=p[b],C=p[c];double d=2*(A.x*(B.y-C.y)+B.x*(C.y-A.y)+C.x*(A.y-B.y));
 if(abs(d)<1e-9)return {a,b,c,0,0,-1};double aa=A.x*A.x+A.y*A.y,bb=B.x*B.x+B.y*B.y,cc=C.x*C.x+C.y*C.y;
 double x=(aa*(B.y-C.y)+bb*(C.y-A.y)+cc*(A.y-B.y))/d,y=(aa*(C.x-B.x)+bb*(A.x-C.x)+cc*(B.x-A.x))/d;
 return {a,b,c,x,y,(x-A.x)*(x-A.x)+(y-A.y)*(y-A.y)};
 }
 void triangulate(){
 vector<Point> p=xy; p.push_back({-100000,-100000});p.push_back({200000,-100000});p.push_back({0,200000});
 vector<Triangle> ts{triangle(V,V+1,V+2,p)};
 for(int i=0;i<V;i++){
 vector<pair<int,int>> es;vector<Triangle> keep;keep.reserve(ts.size()+10);
 for(auto&t:ts){double dx=p[i].x-t.x,dy=p[i].y-t.y;if(dx*dx+dy*dy<=t.r+1e-7){es.push_back(minmax(t.a,t.b));es.push_back(minmax(t.b,t.c));es.push_back(minmax(t.c,t.a));}else keep.push_back(t);}
 sort(es.begin(),es.end());for(int j=0;j<(int)es.size();){int z=j+1;while(z<(int)es.size()&&es[z]==es[j])z++;if(z-j==1){auto t=triangle(es[j].first,es[j].second,i,p);if(t.r>=0)keep.push_back(t);}j=z;}ts.swap(keep);
 }
 und.assign(V,{});for(auto&t:ts)if(t.a<V&&t.b<V&&t.c<V){for(auto e:{pair<int,int>{t.a,t.b},{t.b,t.c},{t.c,t.a}}){und[e.first].push_back(e.second);und[e.second].push_back(e.first);}}
 for(auto&v:und){sort(v.begin(),v.end());v.erase(unique(v.begin(),v.end()),v.end());}
 }
 void topology(int mode){
 vector<double> pot(V);double alpha=(mode==0?0:uni()*.8-.4),noise=mode<2?0:600;
 for(int i=n;i<V-1;i++){double x=xy[i].x,y=xy[i].y-5000;pot[i]=(mode%3==0?hypot(x,y):x+alpha*y)+noise*uni();}
 order.clear();for(int i=n;i<V-1;i++)order.push_back(i);sort(order.begin(),order.end(),[&](int a,int b){return pot[a]<pot[b];});
 vector<int> rank(V);for(int i=0;i<m;i++)rank[order[i]]=i;for(int i=0;i<n;i++)rank[i]=m;
 vector<char> live(V,0);for(int i=0;i<n;i++)live[i]=1;adj.assign(V,{});
 for(auto it=order.rbegin();it!=order.rend();++it){int v=*it;for(int w:und[v])if(w!=V-1&&rank[w]>rank[v]&&live[w])adj[v].push_back(w);live[v]=!adj[v].empty();}
 vector<int> roots;for(int v:und[V-1])if(live[v])roots.push_back(v);if(roots.empty()){root=0;return;}
 root=roots[mode%roots.size()];for(int v:roots)if(v>=n&&xy[v].x<xy[root].x)root=v;
 nodes.assign(V,{});for(int v:order)if(live[v]){auto&a=adj[v];nodes[v]={int(rng()%k),a[rng()%a.size()],a[rng()%a.size()]};}
 label.resize(n);iota(label.begin(),label.end(),0);if(mode)shuffle(label.begin(),label.end(),rng);
 }
 double forward(){
 for(auto&f:flow)f.fill(0);flow[root].fill(1);
 for(int v:order){auto s=nodes[v];if(s.a<0)continue;for(int t=0;t<n;t++){double a=flow[v][t]*prob[s.type][t];flow[s.a][t]+=a;flow[s.b][t]+=flow[v][t]-a;}}
 double z=0;for(int i=0;i<n;i++)z+=flow[i][label[i]];return z/n;
 }
 void backward(){
 for(auto&b:back)b.fill(0);for(int i=0;i<n;i++)back[i][label[i]]=1;
 for(auto it=order.rbegin();it!=order.rend();++it){int v=*it;auto s=nodes[v];if(s.a<0)continue;for(int t=0;t<n;t++)back[v][t]=prob[s.type][t]*back[s.a][t]+(1-prob[s.type][t])*back[s.b][t];}
 }
 void match(){vector<vector<double>> w(n,vector<double>(n));for(int i=0;i<n;i++)for(int j=0;j<n;j++)w[i][j]=flow[i][j];label=assignment(w);}
 void save(){double z=forward();if(z>best){best=z;bestnodes=nodes;bestlabel=label;bestroot=root;}}
 bool optimize(int v,double noise){
 auto&a=adj[v];if(a.empty())return false;array<double,20> f;double mass=0;for(int t=0;t<n;t++)mass+=flow[v][t];
 // A small common prior makes currently unreachable subgraphs useful for future routes.
 for(int t=0;t<n;t++)f[t]=flow[v][t]+.001;
 double mx=-1e100;Node choice=nodes[v];
 for(int type=0;type<k;type++){
 double ma=-1e100,mb=-1e100;int ca=-1,cb=-1;
 for(int w:a){double va=0,vb=0;for(int t=0;t<n;t++){double z=f[t]*back[w][t];va+=z*prob[type][t];vb+=z*(1-prob[type][t]);}if(noise){va+=noise*uni();vb+=noise*uni();}if(va>ma)ma=va,ca=w;if(vb>mb)mb=vb,cb=w;}
 if(ma+mb>mx)mx=ma+mb,choice={type,ca,cb};}
 if(choice.a==nodes[v].a&&choice.b==nodes[v].b&&choice.type==nodes[v].type)return false;
 nodes[v]=choice;for(int t=0;t<n;t++)back[v][t]=prob[choice.type][t]*back[choice.a][t]+(1-prob[choice.type][t])*back[choice.b][t];changes++;return true;
 }
 void run(){
 rng.seed(seed);flow.resize(V);back.resize(V);triangulate();
 int restart=0;while(elapsed()<seconds-.015){topology(restart);forward();match();backward();save();double until=min(seconds-.008,elapsed()+max(.07,seconds*.22));
 int sweep=0;while(elapsed()<until){
 forward();match();backward();
 // Exact coordinate ascent when flow is kept current. Forward recomputation after every mutation.
 vector<int> seq=order;if(sweep%3==0)reverse(seq.begin(),seq.end());else if(sweep%3==2)shuffle(seq.begin(),seq.end(),rng);
 double nz=sweep<2?.025:((sweep%15==14)?.008:0);
 for(int v:seq){if(optimize(v,nz)){forward();backward();}if((v&15)==0&&elapsed()>=until)break;}
 save();sweep++;passes++;
 if(sweep%12==0){for(int z=0;z<max(2,m/30);z++){int v=order[rng()%m];if(adj[v].empty())continue;nodes[v].type=rng()%k;if(uni()<.35){nodes[v].a=adj[v][rng()%adj[v].size()];nodes[v].b=adj[v][rng()%adj[v].size()];}}}
 }
 restart++;
 }
 if(bestnodes.empty()){bestnodes.assign(V,{});bestlabel.resize(n);iota(bestlabel.begin(),bestlabel.end(),0);bestroot=0;best=1./n;}
 nodes=bestnodes;label=bestlabel;root=bestroot;
 vector<char> used(V);function<void(int)> visit=[&](int v){if(used[v]||v<n)return;used[v]=1;visit(nodes[v].a);visit(nodes[v].b);};visit(root);
 for(int i=0;i<n;i++)cout<<(i?" ":"")<<label[i];cout<<'\n'<<root<<'\n';int count=0;for(int v=n;v<V-1;v++){if(!used[v])cout<<"-1\n";else {auto s=nodes[v];cout<<s.type<<' '<<s.a<<' '<<s.b<<'\n';count++;}}
 cerr<<"{\"correct\":"<<setprecision(12)<<best<<",\"score\":"<<llround(1e9*(1-best))<<",\"seconds\":"<<elapsed()<<",\"passes\":"<<passes<<",\"sorters\":"<<count<<"}\n";
 }
};
int main(int argc,char**argv){ios::sync_with_stdio(false);cin.tie(nullptr);Solver s;s.start=Clock::now();for(int i=1;i<argc;i+=2){string a=argv[i];if(i+1>=argc)return 2;if(a=="--seconds")s.seconds=stod(argv[i+1]);else if(a=="--seed")s.seed=stoull(argv[i+1]);else return 2;}cin>>s.n>>s.m>>s.k;s.V=s.n+s.m+1;s.xy.resize(s.V);for(int i=0;i<s.V-1;i++)cin>>s.xy[i].x>>s.xy[i].y;s.xy.back()={0,5000};s.prob.resize(s.k);for(auto&p:s.prob)for(int i=0;i<s.n;i++)cin>>p[i];s.run();}
