#include "../include/assignment.hpp"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <numeric>
#include <random>
int main(){
 std::mt19937 rng(20261121);int cases=0;
 for(int n=0;n<=7;n++)for(int trial=0;trial<30;trial++){
  std::vector<std::vector<double>> w(n,std::vector<double>(n));
  for(auto&r:w)for(double&x:r)x=int(rng()%101)-50;
  auto got=ahc::maximum_weight_assignment(w);auto sorted=got;std::sort(sorted.begin(),sorted.end());
  for(int i=0;i<n;i++)assert(sorted[i]==i);
  double score=0;for(int i=0;i<n;i++)score+=w[i][got[i]];
  std::vector<int> p(n);std::iota(p.begin(),p.end(),0);double best=-1e100;
  do{double x=0;for(int i=0;i<n;i++)x+=w[i][p[i]];best=std::max(best,x);}while(std::next_permutation(p.begin(),p.end()));
  assert(std::abs(score-best)<1e-9);cases++;
 }
 bool rejected=false;try{ahc::maximum_weight_assignment({{1,2}});}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
 std::cout<<cases<<" brute-force comparisons passed; malformed input rejected\n";
}
