/**
 *    author:  Misodango
 *    cd `acc config-dir`
 *    この問題を A☆C して †予選突破† させていただきますぞ!wwww
 **/
// clang-format off
#include <bits/stdc++.h>
#include <atcoder/all>
using namespace std;
using namespace atcoder;
/* accelration */
// 高速バイナリ生成
#pragma GCC target("avx")
#pragma GCC optimize("O3")
#pragma GCC optimize("unroll-loops")
/* alias */
using ull = unsigned long long;
using ll = long long;
using vi = vector<int>;
using vl = vector<long>;
using vll = vector<long long>;
using vvi = vector<vi>;
using vvl = vector<vl>;
using vvll = vector<vll>;
using vs = vector<string>;
using pii = pair<int, int>;
using pll = pair<ll,ll>;
/* define short */
#define pb push_back
#define fi first
#define se second
#define all(obj) (obj).begin(), (obj).end()
#define rall(obj) (obj).rbegin(), (obj).rend()
#define YESNO(bool) if(bool){cout<<"YES"<<endl;}else{cout<<"NO"<<endl;}
#define yesno(bool) if(bool){cout<<"yes"<<endl;}else{cout<<"no"<<endl;}
#define YesNo(bool) if(bool){cout<<"Yes"<<endl;}else{cout<<"No"<<endl;}
/* REP macro */
#define reps(i, a, n) for (ll i = (a); i < (ll)(n); ++i)
#define rep(i, n) reps(i, 0, n)
class UnionFind{public:UnionFind()=default;explicit UnionFind(size_t n):m_parentsOrSize(n, -1){}int root(int i){if(m_parentsOrSize[i]<0){return i;}return(m_parentsOrSize[i]=root(m_parentsOrSize[i]));}void unite(int a,int b){a=root(a);b=root(b);if(a!=b){if(-m_parentsOrSize[a]<-m_parentsOrSize[b]){std::swap(a,b);}m_parentsOrSize[a]+=m_parentsOrSize[b];m_parentsOrSize[b]=a;}}bool same(int a,int b){return (root(a)==root(b));}int size(int i){return -m_parentsOrSize[root(i)];}private:std::vector<int>m_parentsOrSize;};
struct segment_tree {int n;vector<int> node_min;vector<int> node_max;segment_tree(int n): n(n), node_min(n << 1, INT_MAX), node_max(n << 1, INT_MIN) {}void set(int i, int x) {node_min[i += n] = x;node_max[i] = x;while (i >>= 1) {node_min[i] = min(node_min[i << 1], node_min[i << 1 | 1]);node_max[i] = max(node_max[i << 1], node_max[i << 1 | 1]);}}int min_fold(int l, int r) {int res = INT_MAX;for (l += n, r += n; l < r; l >>= 1, r >>= 1) {if (l & 1)res = min(res, node_min[l++]);if (r & 1)res = min(node_min[--r], res);}return res;}int max_fold(int l, int r) {int res = INT_MIN;for (l += n, r += n; l < r; l >>= 1, r >>= 1) {if (l & 1)res = max(res, node_max[l++]);if (r & 1)res = max(node_max[--r], res);}return res;}};
/* MIN MAX macro */
template<class... T>
constexpr auto min(T ... a){return min(initializer_list<common_type_t<T...>>{a...});}
template<class... T>
constexpr auto max(T ... a){return max(initializer_list<common_type_t<T...>>{a...});}
template<typename T> inline bool chmax(T &a, T b) { return ((a < b) ? (a = b, true) : (false)); }
template<typename T> inline bool chmin(T &a, T b) { return ((a > b) ? (a = b, true) : (false)); }
/* INPUT macro */
template<class... T>
void input(T&... a){(cin >> ... >> a);}
inline void scan(){}
template<class Head,class... Tail>
inline void scan(Head&head,Tail&... tail){std::cin>>head;scan(tail...);}
#define LL(...) ll __VA_ARGS__;scan(__VA_ARGS__)
#define STR(...) string __VA_ARGS__;scan(__VA_ARGS__)
#define cerr cerr << "\033[33m"
#ifdef LOCAL
#include <debug_print.hpp>
#define debug(...) debug_print::multi_print(#__VA_ARGS__, __VA_ARGS__)
#else
#define debug(...) (static_cast<void>(0))
#endif
// clang-format on
const ll D = 1000000;
const ll R = 1000000000;

double sigma;

void inputInitial() { cin >> sigma; }

void output(pii q) { cout << q.fi << ' ' << q.se << endl; }

pair<double, double> estimate(double theta_bar, int n) {
  return {theta_bar - 2.58 * sigma / sqrt(n),
          theta_bar + 2.58 * sigma / sqrt(n)};
}

struct Rng {
  std::uint64_t x = 88172645463325252ULL;
  std::uint64_t next() {
    x ^= x << 13;
    x ^= x >> 7;
    return x ^= x << 17;
  }
  // 64 ビット除算を避け、上位 32 ビットと n の積の上位 32 ビットで [0, n)
  // を得る。
  int index(int n) {
    assert(n > 0);
    return static_cast<int>((static_cast<std::uint64_t>(next() >> 32) *
                             static_cast<std::uint32_t>(n)) >>
                            32);
  }
  double unit() { return (next() >> 11) * 0x1.0p-53; } // [0, 1)
};

int main() {
  cin.tie(0)->sync_with_stdio(0);

  inputInitial();
  int Q = 1000;
  pll q = {0, 0};
  ll r, x, y;
  double theta = 0;
  bool hasPrevTheta = false;

  double prev_theta = 0;
  Rng rng;
  ll step = R / 2;
  // 一回に進む距離（暫定）
  while (Q--) {
    output(q);
    cin >> r;
    if (r == 0) {
      prev_theta = theta;
      cin >> theta;
      double delta_theta = theta - prev_theta;
      delta_theta = fmod(delta_theta + 3 * M_PI, 2 * M_PI) - M_PI;
      // 行き過ぎたとき
      if (hasPrevTheta && abs(delta_theta) > M_PI / 2) {
        step = max(2 * D, step / 2);
      }
      ll ny = q.se + (int)(step * sin(theta));
      ll nx = q.fi + (int)(step * cos(theta));

      // 枠外なら方向は同じで円のふちからDだけ内側に入る
      if (sqrt(nx * nx + ny * ny) > R) {
        double phi = atan2(ny, nx);
        nx = (int)((R - D) * cos(phi));
        ny = (int)((R - D) * sin(phi));
      }

      q = {nx, ny};
      debug(q);
      assert(sqrt(q.fi * q.fi + q.se * q.se) <= R);
      debug(step * cos(theta), step * sin(theta));
      hasPrevTheta = true;
      // step = prevStep;
      // 99% 信頼区間の計算
      // auto [l, h] = estimate(theta_bar, turn);
      // 現在のq
    } else {
      prev_theta = 0;
      hasPrevTheta = false;
      // q = {0, 0};
      // 開始位置をランダムにする

      // ll d = rng.next() % R;
      // double phi = rng.unit() * 2 * M_PI;
      // q = {(ll)(d * cos(phi)), (ll)(d * sin(phi))};
      // debug(q);

      assert(sqrt(q.fi * q.fi + q.se * q.se) <= R);
      step = R / 2;
      if (r == 2) {
        return 0;
      }
      cin >> x >> y;
      // cout << "# found: " << x << ' ' << y << endl;
    }
  }
}
