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

// acc の main.cpp の「// clang-format
// on」以降に貼り、下の巡回路の例を置き換える。 元のテンプレート
// https://github.com/Misodango/kyopro/blob/main/ahc/sa.cpp
#ifndef AHC_SA_TEMPLATE_CPP
#define AHC_SA_TEMPLATE_CPP
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <numeric>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ahc_sa {
inline constexpr int time_reserve_ms = 100;
inline double param(const char *name, double fallback) {
  const char *text = std::getenv(("P_" + std::string(name)).c_str());
  if (!text)
    return fallback;
  char *end = nullptr;
  double x = std::strtod(text, &end);
  return end != text && *end == '\0' && std::isfinite(x) ? x : fallback;
}

struct Timer {
  using Clock = std::chrono::steady_clock;
  Clock::time_point start = Clock::now();
  double ms() const {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
  }
};

struct Rng {
  std::uint64_t x = 88172645463325252ULL;
  std::uint64_t next() {
    x ^= x << 13;
    x ^= x >> 7;
    return x ^= x << 17;
  }
  int index(int n) {
    assert(n > 0);
    return static_cast<int>(next() % n);
  }
  double unit() { return (next() >> 11) * 0x1.0p-53; } // [0, 1)
};

struct Config {
  double limit_ms, hot, cold;
  unsigned poll = 256; // 何手ごとに時計を見るか。重い近傍なら 1 にする。
  unsigned steps = 0;  // デバッグ用。正なら試行回数で冷却し、時計の期限も守る。
};

inline Config tuned(double limit_ms, double hot, double cold,
                    unsigned poll = 256) {
  double steps = std::clamp(param("STEPS", 0), 0.0,
                            double(std::numeric_limits<unsigned>::max()));
  return {param("TL", limit_ms), param("T0", hot), param("T1", cold),
          std::max(1u, poll), static_cast<unsigned>(steps)};
}

// limit_ms は Timer の起点からの絶対期限。初期解づくりに使った時間も含む。
// step 内で長い探索をする場合は、その内側でも期限を確認する。
template <class Step> void anneal(const Timer &timer, Config cfg, Step step) {
  const double start = timer.ms();
  if (start >= cfg.limit_ms)
    return;
  const unsigned poll = std::max(1u, cfg.poll);
  const double ratio = cfg.hot > 0 ? cfg.cold / cfg.hot : 0;
  std::uint64_t done = 0;
  for (;;) {
    double now = timer.ms();
    if (now >= cfg.limit_ms || (cfg.steps && done >= cfg.steps))
      break;
    double fraction = cfg.steps ? double(done) / cfg.steps
                                : (now - start) / (cfg.limit_ms - start);
    double t = 0;
    if (cfg.hot > 0 && cfg.cold > 0) {
      t = ratio > 0 && std::isfinite(ratio)
              ? cfg.hot * std::pow(ratio, fraction)
              : std::exp(
                    std::lerp(std::log(cfg.hot), std::log(cfg.cold), fraction));
    }
    unsigned count =
        cfg.steps ? std::min(poll, cfg.steps - static_cast<unsigned>(done))
                  : poll;
    for (unsigned i = 0; i < count; ++i)
      step(t);
    done += count;
  }
}

// gain は「良くなったら正」。整数の点差は元の型で求めてから渡す。
inline bool accept(double gain, double t, Rng &rng) {
  return gain >= 0 || (t > 0 && rng.unit() < std::exp(gain / t));
}

struct Stats {
  std::uint64_t attempts = 0, scored = 0, accepted = 0, improvements = 0;
  long double initial_score = 0, best_score = 0;
};

namespace detail {
template <class State, class Propose, class Finish>
auto search(State &state, const Timer &timer, Config cfg, Rng &rng,
            Stats &stats, Propose propose, Finish finish) {
  stats = {};
  auto best = state.answer(); // 問題ごとに、出力に必要なものだけ値で保存する。
  auto best_score = state.score; // 整数の最良値を、そのままの型で比較する。
  stats.initial_score = stats.best_score = best_score;
  anneal(timer, cfg, [&](double t) {
    ++stats.attempts;
    auto move = propose();
    if (!move)
      return;
    ++stats.scored;
    bool keep = accept(static_cast<double>(move->delta), t, rng);
    finish(*move,
           keep); // 棄却したときも、ここで盤面・点数・キャッシュを元に戻す。
    if (!keep)
      return;
    ++stats.accepted;
    if (state.score > best_score) {
      best_score = state.score;
      best = state.answer();
      stats.best_score = best_score;
      ++stats.improvements;
      if constexpr (requires { state.on_best(*move); })
        state.on_best(*move);
    }
  });
  return best;
}
} // namespace detail

// 【問題ごと】差分を先に計算できる場合。propose は状態を保ち、受理時に apply
// で更新する。 合法手が作れなければ std::nullopt、作れたら delta を持つ Move
// を返す。
template <class State>
auto search_forward(State &state, const Timer &timer, Config cfg, Rng &rng,
                    Stats &stats) {
  return detail::search(
      state, timer, cfg, rng, stats, [&] { return state.propose(rng); },
      [&](const auto &move, bool keep) {
        if (keep)
          state.apply(move);
      });
}

// 【問題ごと】試しに状態を変えて差分を求める場合。trial
// は取り消しに必要な情報も返す。 受理時は commit、棄却時は undo
// が呼ばれる。trial が nullopt を返す場合は自分で戻す。
template <class State>
auto search_reversible(State &state, const Timer &timer, Config cfg, Rng &rng,
                       Stats &stats) {
  return detail::search(
      state, timer, cfg, rng, stats, [&] { return state.trial(rng); },
      [&](const auto &move, bool keep) {
        if (keep)
          state.commit(move);
        else
          state.undo(move);
      });
}

// 任意部品①　初期解で観測した悪化幅から温度を決める。この関数だけ削除できる。
// 例　悪化幅 100 の手を 30% 受理する温度は temperature_for_loss(100, 0.3)。
inline double temperature_for_loss(double loss, double probability) {
  assert(loss > 0 && 0 < probability && probability < 1);
  return -loss / std::log(probability);
}

// 任意部品②　複数の近傍を重みで選ぶ。この関数だけ削除できる。
// 例　weighted_index(rng, std::array<unsigned, 3>{6, 3,
// 1})。どれかの重みを正にする。
template <std::size_t N>
std::size_t weighted_index(Rng &rng, const std::array<unsigned, N> &weights) {
  std::uint64_t total =
      std::accumulate(weights.begin(), weights.end(), std::uint64_t{0});
  if (!total)
    return N;
  std::uint64_t draw = rng.next() % total;
  for (std::size_t i = 0; i < N; ++i) {
    if (draw < weights[i])
      return i;
    draw -= weights[i];
  }
  return N;
}

// 任意部品③　複数のセルを試しに書き換えるときの取り消し履歴。この型だけ削除できる。
// 対象は対応する undo() または commit()
// が終わるまで生かし、アドレスを保つ。vector の再確保にも注意する。
template <class T> struct UndoLog {
  std::vector<std::pair<T *, T>> history;
  void set(T &cell, T value) {
    history.emplace_back(&cell, cell);
    cell = value;
  }
  void commit() { history.clear(); }
  void undo() {
    while (!history.empty()) {
      auto [cell, before] = history.back();
      *cell = before;
      history.pop_back();
    }
  }
};
} // namespace ahc_sa

#ifndef AHC_TEMPLATE_LIBRARY
// 【問題ごと】例題はユークリッド巡回路。入力は N と N 個の x y、出力は 0
// 始まりの訪問順。 目的は距離の最小化なので、score = -距離 として最大化する。
namespace {
struct Tour {
  std::vector<std::vector<double>> distance;
  std::vector<int> order;
  double score = 0;

  // 【問題ごと】合法な初期解と、最初の点数を作る。
  explicit Tour(const std::vector<std::array<double, 2>> &xy)
      : distance(xy.size()), order(xy.size()) {
    int n = static_cast<int>(order.size());
    for (int i = 0; i < n; ++i) {
      distance[i].resize(n);
      for (int j = 0; j < n; ++j)
        distance[i][j] = std::hypot(xy[i][0] - xy[j][0], xy[i][1] - xy[j][1]);
    }
    std::iota(order.begin(), order.end(), 0);
    score = evaluate(order);
  }
  double evaluate(const std::vector<int> &path) const {
    double value = 0;
    for (std::size_t i = 0; i < path.size(); ++i)
      value -= distance[path[i]][path[(i + 1) % path.size()]];
    return value;
  }
  std::vector<int> answer() const { return order; }

  // 【問題ごと】2-opt で区間を反転する。対称な距離では外側の 2
  // 辺だけが長さを変える。
  struct Move {
    int left, right;
    double delta;
  };
  std::optional<Move> propose(ahc_sa::Rng &rng) const {
    int n = static_cast<int>(order.size());
    int l = 1 + rng.index(n - 1), r = 1 + rng.index(n - 1);
    if (l > r)
      std::swap(l, r);
    if (l == r || (l == 1 && r == n - 1))
      return std::nullopt;
    int a = order[l - 1], b = order[l], c = order[r], d = order[(r + 1) % n];
    double gain =
        distance[a][b] + distance[c][d] - distance[a][c] - distance[b][d];
    return Move{l, r, gain};
  }
  void apply(const Move &m) {
    std::reverse(order.begin() + m.left, order.begin() + m.right + 1);
    score += m.delta;
  }
};
} // namespace

int main() {
  ahc_sa::Timer
      timer; // 【問題ごと】入力前に起動し、制限時間から出力用の余裕を引く。
  std::ios::sync_with_stdio(false);
  std::cin.tie(nullptr);
  int n;
  if (!(std::cin >> n) || n < 1)
    return 1;
  std::vector<std::array<double, 2>> xy(n);
  for (auto &p : xy)
    if (!(std::cin >> p[0] >> p[1]))
      return 1;
  Tour tour(xy);
  auto cfg = ahc_sa::tuned(
      2000 - ahc_sa::time_reserve_ms, 100,
      1); // 【問題ごと】公式制限から余裕を引く。重い一手なら poll=1。
  if (n < 4)
    cfg.limit_ms = 0;
  ahc_sa::Rng rng;
  ahc_sa::Stats stats;
  auto best = ahc_sa::search_forward(tour, timer, cfg, rng, stats);
  // 【問題ごと】最良解を出力する。P_CHECK=1 で差分と再計算を照合できる。
  if (ahc_sa::param("CHECK", 0)) {
    double full = tour.evaluate(best);
    if (std::abs(full - stats.best_score) >
        1e-8 * std::max(1.0, std::abs(full)))
      return 2;
  }
  for (int i = 0; i < n; ++i)
    std::cout << best[i] << (i + 1 == n ? '\n' : ' ');
  if (ahc_sa::param("STATS", 0))
    std::cerr << "attempts=" << stats.attempts << " scored=" << stats.scored
              << " accepted=" << stats.accepted
              << " new_bests=" << stats.improvements
              << " init=" << stats.initial_score << " best=" << stats.best_score
              << '\n';
}
#endif // AHC_TEMPLATE_LIBRARY
#endif // AHC_SA_TEMPLATE_CPP
