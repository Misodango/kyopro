/**
 *    author:  Misodango
 *    cd `acc config-dir`
 *    この問題を A☆C して †予選突破† させていただきますぞ!wwww
 **/
// clang-format off
#include <bits/stdc++.h>
#include <atcoder/all>
#include <bitset>
#include <pstl/glue_algorithm_defs.h>
#include <random>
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
#if 0
namespace {
struct Cut {
  std::vector<std::vector<double>> distance;
  std::vector<int> order;
  double score = 0;

  // 【問題ごと】合法な初期解と、最初の点数を作る。
  explicit Cut(const std::vector<std::array<double, 2>> &xy)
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
#endif
int N, K;
vi a;
vector<pair<ll, ll>> xy;

void input() {
  cin >> N;
  cin >> K;
  a.resize(10);
  xy.resize(N);
  rep(i, 10) cin >> a[i];
  rep(i, N) {
    int x, y;
    cin >> x >> y;
    xy[i] = {x, y};
  }
}

// イチゴs
ll cross(ll px, ll py, ll qx, ll qy, ll sx, ll sy) {
  return (qx - px) * (sy - py) - (qy - py) * (sx - px);
}

pair<ll, ll> rotationXY(ll px, ll py, double x) {
  return {cos(x) * px - sin(x) * py, sin(x) * px + cos(x) * py};
}

struct Answer {
  vll xs, ys;
};

using Lines = vector<pair<pair<ll, ll>, pair<ll, ll>>>;
ll evaluate(Lines lines) {
  int k = lines.size();
  vector<bool> isCenterCut(N);
  unordered_map<bitset<100>, int> cluster;
  rep(i, N) {
    const auto &[sx, sy] = xy[i];
    bitset<100> bit;
    rep(j, k) {
      const auto &[p, q] = lines[j];
      auto crs = cross(p.fi, p.se, q.fi, q.se, sx, sy);
      if (crs == 0) {
        isCenterCut[i] = true;
        continue;
      }
      bit.set(j, crs > 0);
    }
    if (!isCenterCut[i])
      cluster[bit]++;
  }
  map<int, int> count;
  double res = 0, denominator = 0;
  for (auto [_, cnt] : cluster) {
    count[cnt]++;
  }
  rep(i, 10) { res += min(a[i], count[i + 1]); }
  rep(i, 10) { denominator += a[i]; }
  return round(1e6 * res);
  return round(1e6 * res / denominator);
}

// xs：縦線の x 座標（小さい順）、ys：横線の y 座標（小さい順）。返り値は
// Σmin(a_d, b_d)
// ll evaluate_grid(const vector<ll> &xs, const vector<ll> &ys) {
ll evaluate_grid(const Answer &ans) {
  const auto xs = ans.xs, ys = ans.ys;
  ll res = 0;
  vector<vll> cnt(xs.size() + 1, vll(ys.size() + 1, 0));
  for (const auto &[x, y] : xy) {
    int col = lower_bound(all(xs), x) - xs.begin();
    if (col < xs.size() && xs[col] == x)
      continue;
    int row = lower_bound(all(ys), y) - ys.begin();
    if (row < ys.size() && ys[row] == y)
      continue;
    cnt[col][row]++;
  }

  // debug(cnt);
  vi b(11, 0);
  for (auto row : cnt) {
    for (auto v : row) {
      if (v > 10)
        continue;
      b[v]++;
    }
  }
  rep(i, 10) { res += min(a[i], b[i + 1]); }
  return res;
}

void moveX(Answer &ans, ahc_sa::Rng &rng) {
  int tx = rng.next() % ans.xs.size();
  // 1つの幅 2e4/(ans.xs.size+1)
  int wx = 0;
  if (tx < ans.xs.size() - 1)
    wx += ans.xs[tx + 1];
  if (tx > 0)
    wx -= ans.xs[tx - 1];
  ll lo = tx > 0 ? ans.xs[tx - 1] : -10000; // 前の線（なければ円の端）
  ll hi = tx + 1 < (int)ans.xs.size() ? ans.xs[tx + 1]
                                      : 10000; // 次の線（なければ円の端）
  if (hi - lo <= 1)
    return;                                     // 間に置ける整数がない
  ans.xs[tx] = lo + 1 + rng.index(hi - lo - 1); // lo と hi の間から選ぶ
}

void moveY(Answer &ans, ahc_sa::Rng &rng) {
  if (ans.ys.size() < 2)
    return;
  int ty = rng.next() % ans.ys.size();
  // 1つの幅 ys[ty+1] - ys[ty-1]
  int wy = 0;

  if (ty < ans.ys.size() - 1)
    wy = ans.ys[ty + 1];
  if (ty > 0)
    wy -= ans.ys[ty - 1];
  ll lo = ty > 0 ? ans.ys[ty - 1] : -10000;
  ll hi = ty + 1 < (int)ans.ys.size() ? ans.ys[ty + 1] : 10000;
  if (hi - lo <= 1)
    return;
  ans.ys[ty] = lo + 1 + rng.index(hi - lo - 1);
}

void move(Answer &ans, ahc_sa::Rng &rng) {
  int dir = rng.next() % 2;
  if (dir)
    moveX(ans, rng);
  else
    moveY(ans, rng);
}

Answer solve() {
  Answer ans;
  bitset<100> c;
  // static const double pi = 3.141592653589793;
  // C回ずつたてよこに切って最良を取る
  ll best_score = -1e9;
  // col, row
  for (int c = 1; c < K; c++) {
    for (int r = 0; r < K - c; r++) {
      Answer cur;
      vll xs, ys;
      ll px = -1e4, py = -1e4, qx = -1e4, qy = 1e4;
      rep(i, c) {
        // xを[-1e4+1, 1e4-1]で2e4/(c+1)動かす
        ll nx = px + ll(2e4 / (c + 1)) * (i + 1);
        xs.pb(nx);
        pair<ll, ll> np = {nx, py};
        pair<ll, ll> nq = {nx, qy};
        assert(np != nq);
      }
      cur.xs = xs;
      px = -1e4, py = -1e4, qx = 1e4, qy = -1e4;
      rep(i, r) {
        // yを[-1e4+1, 1e4-1]で2e4/(r+1)動かす
        ll ny = py + ll(2e4 / (r + 1)) * (i + 1);
        ys.pb(ny);
        pair<ll, ll> np = {px, ny};
        pair<ll, ll> nq = {qx, ny};
        assert(np != nq);
      }
      cur.ys = ys;
      ll current_score = evaluate_grid(cur);
      // ll current_score = evaluate(cur);
      if (chmax(best_score, current_score)) {
        ans = cur;
      }
    }
  }

  return ans;
}

void output(const Answer &ans) {
  int k = ans.xs.size() + ans.ys.size();
  cout << k << endl;
  for (const auto &x : ans.xs) {
    cout << x << " -10000 " << x << " 10000\n";
  }
  for (const auto &y : ans.ys) {
    cout << "-10000 " << y << " 10000 " << y << '\n';
  }
}

int main() {
  ahc_sa::Timer
      timer; // 【問題ごと】入力前に起動し、制限時間から出力用の余裕を引く。
  std::ios::sync_with_stdio(false);
  std::cin.tie(nullptr);
  input();

  Answer cur = solve(), best = cur;

  ll cur_score = evaluate_grid(cur), best_score = cur_score;
  // ll cur_score = evaluate(cur), best_score = cur_score;
  ahc_sa::Rng rng;
  auto cfg = ahc_sa::tuned(3000 - ahc_sa::time_reserve_ms, 0.5, 0.11019, 1);
  ahc_sa::anneal(timer, cfg, [&](double t) {
    Answer next = cur;
    // 【自分で書く】next の 1 か所を変える。ルールを守れないなら return;
    // ある交わる2本を消す

    move(next, rng);
    ll next_score = evaluate_grid(next);
    if (!ahc_sa::accept(next_score - cur_score, t, rng))
      return;
    cur = next, cur_score = next_score;
    if (cur_score > best_score) {
      best = cur, best_score = cur_score;
      output(cur);
    }
  });
  debug(evaluate_grid(best));
  output(best);
  // for (int i = 0; i < n; ++i)
  //   std::cout << best[i] << (i + 1 == n ? '\n' : ' ');
  // if (ahc_sa::param("STATS", 0))
  //   std::cerr << "attempts=" << stats.attempts << " scored=" << stats.scored
  //             << " accepted=" << stats.accepted
  //             << " new_bests=" << stats.improvements
  //             << " init=" << stats.initial_score << " best=" <<
  //             stats.best_score
  //             << '\n';
}
#endif // AHC_TEMPLATE_LIBRARY
#endif // AHC_SA_TEMPLATE_CPP
