/**
 *    author:  Misodango
 *    cd `acc config-dir`
 *    この問題を A☆C して †予選突破† させていただきますぞ!wwww
 **/
// clang-format off
#include <bits/stdc++.h>
#include <atcoder/all>
#include <pthread.h>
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
// ベース: https://github.com/Misodango/kyopro/blob/main/ahc/beam.cpp
// acc の main.cpp の「// clang-format
// on」より下に貼る。末尾の例題を自分の問題に置き換える。
#ifndef AHC_BEAM_TEMPLATE_CPP
#define AHC_BEAM_TEMPLATE_CPP
#include <algorithm>
#include <array>
#include <bitset>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ahc_beam {
using Clock = std::chrono::steady_clock;
using Hash = std::uint64_t;
inline constexpr int time_reserve_ms = 140;
inline double param(std::string_view name, double fallback) {
  const char *value = std::getenv(("P_" + std::string(name)).c_str());
  if (!value || !*value)
    return fallback;
  char *end;
  double number = std::strtod(value, &end);
  return *end == '\0' && std::isfinite(number) ? number : fallback;
}
inline int positive_param(std::string_view name, int fallback) {
  return static_cast<int>(std::clamp(param(name, fallback), 1.0,
                                     double(std::numeric_limits<int>::max())));
}
struct Timer {
  Clock::time_point start = Clock::now();
  double ms() const {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
  }
  Clock::time_point deadline(double ms = param("TL", 2000 - time_reserve_ms))
      const { // 問題ごとに設定。既定は制限2秒。制限が異なるときは、その制限から余裕を引いた値を
              // ms で渡す。
    if (!(ms > 0))
      return start;
    using Ticks = std::chrono::duration<long double, Clock::period>;
    long double end =
        start.time_since_epoch().count() +
        Ticks(std::chrono::duration<long double, std::milli>(ms)).count();
    if (end >= static_cast<long double>(Clock::duration::max().count()))
      return Clock::time_point::max();
    return Clock::time_point(Clock::duration(static_cast<Clock::rep>(end)));
  }
};
struct Rng {
  Hash x = 88172645463325252ULL;
  Hash next() {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
  }
  int index(int n) { return static_cast<int>(next() % n); } // n > 0
};

struct Options {
  int depth = 100, width = 500;
  Clock::time_point deadline = Clock::time_point::max();
  std::chrono::milliseconds finish_margin{
      0};            // 正なら、期限の直前は幅 1 に絞って完走を試みる
  int shortlist = 3; // 先に整列する候補数 = 幅 × 倍率。0 で全候補を整列する
};
template <class Move, class Rank = int> struct Candidate {
  Rank rank;
  Hash hash;
  int parent; // 現在の層における親の添字
  Move move;
};
struct Stats {
  std::uint64_t parents = 0, candidates = 0, copied = 0, duplicates = 0;
  Stats &operator+=(Stats const &other) {
    parents += other.parents;
    candidates += other.candidates;
    copied += other.copied;
    duplicates += other.duplicates;
    return *this;
  }
};
template <class Action, class Rank> struct Result {
  struct Link {
    int parent;
    Action action;
  };
  std::vector<Link>
      history; // 根の trace は 0。正の trace は history[trace - 1] を指す
  int final_trace = 0, depth_reached = 0;
  std::optional<Rank> final_rank;
  bool complete = false, timed_out = false;
  Stats stats;

  std::vector<Action> restore(int trace) const {
    std::vector<Action> path;
    while (trace > 0) {
      auto const &link = history.at(trace - 1);
      path.push_back(link.action);
      trace = link.parent;
    }
    std::reverse(path.begin(), path.end());
    return path;
  }
};
struct HigherRank {
  bool operator()(auto const &a, auto const &b) const {
    return a.rank > b.rank;
  }
};
struct UniqueHash {
  int last_turn = 0;
  std::unordered_set<Hash> seen;
  bool operator()(int turn, auto const &candidate) {
    if (last_turn != turn) {
      last_turn = turn;
      seen.clear();
    }
    return seen.insert(candidate.hash).second;
  }
};

// 問題ごとに generate(親状態, 手数, 親の trace, emit) と apply(生存状態, 手数,
// 候補) を渡す。 generate 内で emit(評価値, 次状態の hash,
// 行動)。終端や途中解を残すときは、 ここで真の得点、親の
// trace、最後の行動を保存する。枝刈りされた候補の経路も復元できる。 better
// は候補の優先順、admit は層内での採否、project は履歴に残す行動を決める。
template <class Move, class Rank = int, class State, class Generate,
          class Apply, class Better = HigherRank, class Admit = UniqueHash,
          class Project = std::identity>
auto search(State const &root, Options opt, Generate generate, Apply apply,
            Better better = {}, Admit admit = {}, Project project = {}) {
  using Cand = Candidate<Move, Rank>;
  using Action = std::decay_t<std::invoke_result_t<Project &, Move const &>>;
  struct Node {
    State state;
    int trace;
  };
  Result<Action, Rank> result;
  if (opt.width <= 0 || opt.depth < 0 || opt.shortlist < 0)
    throw std::invalid_argument("invalid beam width, depth or shortlist");
  std::vector<Node> current{{root, 0}}, next;
  std::vector<Cand> candidates;
  auto expired = [&] { return Clock::now() >= opt.deadline; };
  for (int turn = 1; turn <= opt.depth; ++turn) {
    candidates.clear();
    for (int i = 0; i < static_cast<int>(current.size()); ++i) {
      const auto now = Clock::now(); // 親1個の展開が重い場合は generate
                                     // の内側でも期限を見る。
      if (now >= opt.deadline) {
        result.stats.candidates += candidates.size();
        result.timed_out = true;
        return result;
      }
      if (opt.finish_margin.count() > 0 &&
          opt.deadline - now <= opt.finish_margin) {
        opt.width = 1;
        if (i > 0)
          break;
      }
      ++result.stats.parents;
      generate(current[i].state, turn, current[i].trace,
               [&](Rank rank, Hash hash, Move move) {
                 candidates.push_back({rank, hash, i, std::move(move)});
               });
    }
    result.stats.candidates += candidates.size();
    if (expired()) {
      result.timed_out = true;
      return result;
    }
    auto middle = candidates.end();
    if (opt.shortlist > 0) {
      auto limit = static_cast<std::size_t>(opt.shortlist) * opt.width;
      middle = candidates.begin() + std::min(candidates.size(), limit);
      if (middle != candidates.end())
        std::nth_element(candidates.begin(), middle, candidates.end(), better);
    }
    if (expired()) {
      result.timed_out = true;
      return result;
    }
    std::sort(candidates.begin(), middle, better);
    next.clear();
    next.reserve(
        std::min(candidates.size(), static_cast<std::size_t>(opt.width)));
    std::optional<Rank> layer_rank;
    for (auto it = candidates.begin(); it != candidates.end(); ++it) {
      if (((it - candidates.begin()) & 31) == 0 && expired()) {
        result.timed_out = true;
        return result;
      }
      // 上位候補が重複したときだけ、残りも優先順に調べる。
      if (it == middle) {
        std::sort(it, candidates.end(), better);
        if (expired()) {
          result.timed_out = true;
          return result;
        }
      }
      if (!admit(turn, *it)) {
        ++result.stats.duplicates;
        continue;
      }
      auto const &parent = current[it->parent];
      result.history.push_back({parent.trace, project(it->move)});
      next.emplace_back(parent.state, static_cast<int>(result.history.size()));
      apply(next.back().state, turn, *it);
      ++result.stats.copied;
      if (next.size() == 1)
        layer_rank = it->rank;
      if (static_cast<int>(next.size()) == opt.width)
        break;
    }
    if (expired()) {
      result.timed_out = true;
      return result;
    }
    if (next.empty())
      return result;
    result.final_rank = layer_rank;
    result.depth_reached = turn;
    result.final_trace = next.front().trace;
    current.swap(next);
  }
  result.complete = true;
  return result;
}

// 任意部品。幅 1 の合法解を保存してから同じ期限で幅を広げる。
// 各探索が最終層を真の目的値で並べるときに使う。途中解がよければ generate
// で別途保存する。
template <class Action, class Rank> struct WidthResults {
  std::vector<Action> path;
  std::optional<Rank> first_rank, best_rank;
  int best_width = 0, passes = 0;
  Stats stats;
};
template <class Action, class Rank = int, class Run,
          class IsBetter = std::greater<>>
auto try_widths(std::initializer_list<int> widths, Run run,
                IsBetter is_better = {}) {
  WidthResults<Action, Rank> best;
  for (int width : widths) {
    auto r = run(width);
    best.stats += r.stats;
    if (r.timed_out)
      break;
    if (!r.complete || !r.final_rank)
      continue;
    ++best.passes;
    if (!best.first_rank)
      best.first_rank = r.final_rank;
    if (!best.best_rank || is_better(*r.final_rank, *best.best_rank)) {
      best.best_rank = r.final_rank;
      best.best_width = width;
      best.path = r.restore(r.final_trace);
    }
  }
  return best;
}

// 任意部品（このブロックは削除できる）。同じ終点には異なる hash を K
// 個まで残す。 探索を呼ぶごとに admission(...)
// で新しい判定関数を作る。セル配列は探索間で再利用する。
template <std::size_t K> class EndpointDiversity {
  static_assert(K > 0);
  struct Bucket {
    std::uint64_t stamp = 0;
    std::size_t size = 0;
    std::array<Hash, K> hashes{};
  };
  std::vector<Bucket> buckets;
  std::uint64_t stamp = 0;

public:
  explicit EndpointDiversity(std::size_t count) : buckets(count) {}
  auto admission(auto endpoint) {
    return [this, endpoint, last_turn = 0](int turn, auto const &c) mutable {
      if (turn != last_turn) {
        last_turn = turn;
        ++stamp;
      }
      auto &b =
          buckets[endpoint(c)]; // 問題ごとに終点を [0, count) の整数に変換する
      if (b.stamp != stamp) {
        b.stamp = stamp;
        b.size = 0;
      }
      if (b.size == K)
        return false;
      for (std::size_t i = 0; i < b.size; ++i)
        if (b.hashes[i] == c.hash)
          return false;
      b.hashes[b.size++] = c.hash;
      return true;
    };
  }
};
} // namespace ahc_beam

#ifndef AHC_TEMPLATE_LIBRARY
// 問題ごと（ここから例題）。H W T、続いて H×W 個の得点。2 <= H*W <= 400。
// (0,0) から上下左右に T 手動き、初めて訪れるセルの得点を集める。出力は UDLR

namespace {
using namespace ahc_beam;

struct BoardState {
  int n;
  vs c;
  double score;
  Hash hash;
  int T;
};
} // namespace
// どの行・列に何回適用するか
struct BoardMove {
  // LRUD -> 0,1,2,3
  // target -> 01なら行  23なら列
  // times -> 適用回数
  int dir, target, times;
  double score;
  bool reverse = false;
};
int n;
BoardState board;
void input() {
  string s;
  cin >> n;
  board.n = n;
  board.c.resize(n);
  rep(i, n) { cin >> board.c[i]; }
}

// N*N*福or鬼
Hash zob[20][20][2];
int kind(char ch) { return ch == 'x' ? 0 : ch == 'o' ? 1 : -1; } // -1 は空き

// 方向 d（0:L 1:R 2:U 3:D）、番号 p の行または列で、
// 押し出す端から数えて q 番目のマスの (行, 列)
pair<int, int> cell(int d, int p, int q) {
  if (d == 0)
    return {p, q}; // 行 p を左へ：左端が q = 0
  if (d == 1)
    return {p, n - 1 - q}; // 行 p を右へ：右端が q = 0
  if (d == 2)
    return {q, p};       // 列 p を上へ：上端が q = 0
  return {n - 1 - q, p}; // 列 p を下へ：下端が q = 0
}

// 全ての鬼が動けなくなるような手は違法にする
int predict(const vs &s) {
  vector<pii> cand;
  rep(i, n) {
    rep(j, n) {
      if (s[i][j] != 'x')
        continue;
      cand.pb({i, j});
    }
  }
  if (cand.size() == 0)
    return 0;
  for (auto [y, x] : cand) {
    int fukuCount = 0;
    rep(d, 4) {
      rep(q, n) {
        auto [ny, nx] = cell(d, d < 2 ? y : x, q);
        if (ny == y && nx == x)
          break;
        if (ny < 0 || ny >= n || nx < 0 || nx >= n)
          break;
        if (s[ny][nx] == 'o') {
          fukuCount++;
          break;
        }
      }
    }
    if (fukuCount == 4)
      return -1;
  }
  return cand.size();
}

bool isGameEnd(const BoardState &s) {
  rep(i, n) {
    if (string::npos != s.c[i].find('x'))
      return false;
  }
  return true;
}

// 駒があればそのマスの乱数を XOR する。空きなら何もしない
void toggle(Hash &h, int r, int c, char ch) {
  int k = kind(ch);
  if (k >= 0)
    h ^= zob[r][c][k];
}

void output(const vector<BoardMove> &moves) {
  for (const auto move : moves) {
    int dir = move.dir;
    int target = move.target;
    int times = move.times;
    rep(i, times) cout << "LRUD"[dir] << ' ' << target << '\n';
    if (move.reverse) {
      rep(i, times) cout << "LRUD"[dir ^ 1] << ' ' << target << '\n';
    }
  }
}

void applyOneWay(vs &s, int d, int p, int t) {
  rep(q, n) {
    auto [r1, c1] = cell(d, p, q);
    if (q + t < n) {
      auto [r2, c2] = cell(d, p, q + t);
      s[r1][c1] = s[r2][c2];
    } else {
      s[r1][c1] = '.';
    }
  }
}

// vector<BoardMove> expandMoves(const vector<BoardMove> &moves) {
//   vector<BoardMove> moveList(moves.size());
//   rep(i, moves.size()) {
//     moveList[i] = BoardMove{moves[i].dir, moves[i].target, 1, 0, 0};
//   }
//   return movelist;
// }

int main() {
  using namespace ahc_beam;
  Timer timer;
  input();

  Rng rng;
  rep(i, n) rep(j, n) rep(k, 2) zob[i][j][k] = rng.next();
  board.hash = 0;
  rep(i, n) rep(j, n) {
    int k = kind(board.c[i][j]);
    if (k >= 0)
      board.hash ^= zob[i][j][k]; // 空きマス（-1）は何もしない  }
  }

  const double weight = param("W1", 13.0495);
  auto generate = [&](BoardState const &s, int turn, int, auto emit) {
    if (isGameEnd(s))
      return;
    // 左から
    rep(d, 4) rep(p, n) {
      rep(q, n) {
        auto [r, c] = cell(d, p, q);
        if (s.c[r][c] == 'o')
          break;
        if (s.c[r][c] == '.')
          continue;
        int t = q + 1;
        x++;
        double score = -1e9; // s.score + weight * pow(x, 2);
        Hash hash = s.hash, back = s.hash;
        rep(q2, n) {
          auto [r2, c2] = cell(d, p, q2);
          toggle(hash, r2, c2, s.c[r2][c2]);
        }
        reps(q2, t, n) {
          auto [r1, c1] = cell(d, p, q2);     // 元の位置（駒の種類を読む）
          auto [r2, c2] = cell(d, p, q2 - t); // 押したあとの位置（乱数を引く）
          toggle(hash, r2, c2, s.c[r1][c1]);
        }
        vs currentBoard = s.c;
        applyOneWay(currentBoard, d, p, t);
        int prediction = predict(currentBoard);
        if (prediction != -1) {
          score = -(s.T + t + weight * prediction);
          emit(score, hash,
               BoardMove{static_cast<int>(d), static_cast<int>(p), t, score});
        }

        score = -(s.T + 2 * t + weight * prediction);
        rep(q2, t) {
          auto [r1, c1] = cell(d, p, q2);
          if (s.c[r1][c1] == '.')
            continue;
          back ^= zob[r1][c1][0];
        }
        emit(score, back,
             BoardMove{static_cast<int>(d), static_cast<int>(p), t, score,
                       true});

        // s.c[r][c] が福なら break、空きなら continue（今までと同じ）
        // 鬼なら t = q + 1。x を増やし、score を求める
        // hash：q2 = 0..n-1 の駒を toggle で全部取り除き、
        //       q2 = t..n-1 の駒を cell(d, p, q2 - t) の位置に toggle で足す
        // emit(score, hash, BoardMove{d, p, t, score});
      }
    }
  };
  auto apply = [](BoardState &s, int, Candidate<BoardMove, double> const &c) {
    auto [d, p, t, sc, reverse] = c.move; // emit で渡した BoardMove
    if (reverse) {
      s.hash = c.hash;
      s.score = c.rank;
      rep(q, t) {
        auto [r1, c1] = cell(d, p, q);
        s.c[r1][c1] = '.';
      }
      s.T += 2 * t;
      return;
    }
    // 盤面を t 回押す：q を小さい順に、q 番目のマスへ q + t 番目の駒を写す
    applyOneWay(s.c, d, p, t);
    s.T += t;
    s.hash = c.hash;  // generate で計算した次の盤面の hash
    s.score = c.rank; // emit の 1 つ目の引数（評価値）
  };
  Options opt{.depth = 2 * n,
              .width = positive_param("WIDTH", 291),
              .deadline = timer.deadline()};
  auto r = search<BoardMove, double>(board, opt, generate, apply);
  output(r.restore(r.final_trace));
}

#endif
#endif // AHC_BEAM_TEMPLATE_CPP
