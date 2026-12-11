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
// 出典 https://github.com/Misodango/kyopro/blob/main/ahc/templates/beam.cpp
// 元のテンプレート https://github.com/Misodango/kyopro/blob/main/ahc/beam.cpp
// acc の main.cpp の「// clang-format
// on」より下に、このファイルを丸ごと貼る。例は templates/samples/ にある。
//   beam_grid.cpp  手数が決まっている問題（T 手動いて得点を集める）
//   beam_goal.cpp  途中で終わる盤面がある問題（目標を全部踏んだら終わり）
//
// 問題ごとに書くもの
//   State     1 つの盤面。親からコピーされるので軽く保つ。hash も持たせる。
//             得点が打った順番で決まり、盤面から計算し直せないときは、ここまでの真の得点も持たせる（下の「評価値の決め方」）。
//   Move      1 手の情報。apply
//   で盤面を作り直すのに要るものと、出力に要るもの。
//             State
//             に真の得点を持たせたときは、この手を打った後の真の得点も入れる（beam_grid.cpp
//             の GridMove::score）。
//   generate  [&](State const& s, int turn, int trace, auto emit) { ... }
//             s から打てる手ごとに emit(評価値, 次の盤面の hash, Move{...})
//             を呼ぶ。ここでは盤面をコピーしない。 評価値は、同じ層（同じ
//             turn）の候補を並べて上位 width 個を選ぶための値。 turn は 1 から
//             depth まで（0 始まりの配列は input[turn - 1]）。最後の層は turn
//             == depth。 trace は途中解を残すときだけ使う。
//   apply     [&](State& s, int turn, auto const& c) { ... }
//             s は親のコピー。c.move の手をかけ、盤面、s.hash =
//             c.hash、真の得点（持たせたとき）を全部更新する。 c が持つのは
//             c.rank（評価値）、c.hash、c.move だけ。真の得点は c.move
//             に入れておかないと写せない。
// 呼び方（beam_grid.cpp と同じ形）
//   using namespace ahc_beam;   Timer timer;   // timer は入力を読む前に作る
//   Options opt{.depth = 層の数, .deadline = timer.deadline()};
//   auto run = [&](int width) { opt.width = width; return search<Move,
//   double>(root, opt, generate, apply); }; auto best = try_widths({1,
//   positive_param("WIDTH", 100)}, run); if (best.passes > 0) { best.path
//   が最初の手から順に並んだ手順。best.best_rank がその評価値 } passes ==
//   0（どの幅も完走しなかった）ときに出す予備解を、探索の前に用意しておく。
// 評価値の型（上の double）は search
// に必ず書く（省略するとコンパイルエラー）。try_widths の型引数は省略でき、 run
// の戻り値から決まる（try_widths<Move, double> と書いてもよい）。 try_widths
// は幅 1 の答えを先に作るので、広い幅が時間切れになっても答えが残る。
// 焼きなまし（sa.cpp）と同じファイルに貼るときは、using namespace
// を片方だけにする（beam_then_climb.cpp）。
#ifndef AHC_BEAM_TEMPLATE_CPP
#define AHC_BEAM_TEMPLATE_CPP
#include <algorithm>
#include <array>
#include <bitset>
#include <cassert>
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
#include <utility>
#include <vector>

namespace ahc_beam {
using Clock = std::chrono::steady_clock;
using Hash = std::uint64_t;
inline constexpr int time_reserve_ms = 140;
// 環境変数 P_<name> を読む。name に P_ は付けない（param("W1", 1.0) は P_W1
// を読む）。 run.py / tune.py の W1=3 は P_W1=3 として渡る。幅のような整数は
// tune.py で WIDTH=10:200:int と指定する。
inline double param(std::string_view name, double fallback) {
  const char *value = std::getenv(("P_" + std::string(name)).c_str());
  if (!value || !*value)
    return fallback;
  char *end;
  double number = std::strtod(value, &end);
  return *end == '\0' && std::isfinite(number) ? number : fallback;
}
// 1 以上の整数に切り捨てて返す。小数を渡しても整数部だけが使われる。
inline int positive_param(std::string_view name, int fallback) {
  return static_cast<int>(std::clamp(param(name, fallback), 1.0,
                                     double(std::numeric_limits<int>::max())));
}
// 入力を読む前に作る。ms() は作ってからの経過ミリ秒。
// 既定の期限は 2000 - time_reserve_ms。time_reserve_ms
// は入力・出力・時計の誤差のために残す余裕。
struct Timer {
  Clock::time_point start = Clock::now();
  double ms() const {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
  }
  // 作ってから ms ミリ秒後の時刻。引数を省くと 2000 - time_reserve_ms で、P_TL
  // で上書きできる。 引数を渡すと、その値をそのまま使う（余裕も P_TL
  // も効かない）。制限が 3 秒の問題なら deadline(param("TL", 3000 -
  // time_reserve_ms))（tune.py / run.py の TL=... が効くように param を通す）、
  // ビームの後に別の探索をするなら deadline(1000) のように渡す。
  Clock::time_point deadline(double ms = param("TL",
                                               2000 - time_reserve_ms)) const {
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
  int index(int n) {
    assert(n > 0);
    return static_cast<int>(next() % n);
  } // 0 以上 n 未満
};
// 任意部品。マス × 種類ごとの乱数表（Zobrist hash）。盤面の hash
// は「駒のあるマスの at(マス, 種類) の XOR」。
// 駒が動いたら、元のマスの値と新しいマスの値を XOR する（同じ値を 2 回 XOR
// すると消える）。空きマスは何もしない。 例　Zobrist z(h * w, 2, rng);  hash ^=
// z.at(r * w + c, kind);
struct Zobrist {
  std::vector<Hash> table;
  int kinds;
  Zobrist(int cells, int kinds, Rng &rng)
      : table(std::size_t(cells) * kinds), kinds(kinds) {
    for (auto &x : table)
      x = rng.next();
  }
  Hash at(int cell, int kind) const {
    assert(0 <= kind && kind < kinds && 0 <= cell &&
           std::size_t(cell) * kinds + kind < table.size());
    return table[std::size_t(cell) * kinds + kind];
  }
};

// designated initializer はこの順に書く（例　{.depth = 40, .width = 100,
// .deadline = timer.deadline()}）。
struct Options {
  int depth = 100, width = 500; // depth は層の数（generate を呼ぶ回数）、width
                                // は各層に残す盤面の数
  Clock::time_point deadline =
      Clock::time_point::max(); // timer.deadline() を渡す。過ぎたら timed_out
                                // で返る
  // 期限まで残りこれ以下になったら、幅 1 に絞って最後の層まで進める（候補が 1
  // つ出るまでは親を順に展開する）。 残りの層を幅 1
  // で回す時間より短いと間に合わない。完走の保証には try_widths で幅 1
  // の答えを先に作る。 無効にするには .finish_margin =
  // std::chrono::milliseconds(0)（= 0 とだけ書くとコンパイルエラー）。
  std::chrono::milliseconds finish_margin{20};
  // 候補の上位を先に切り出す量。既定の重複除去（UniqueHash）では 0
  // 以外なら、最初は幅の約 2 倍を部分整列して調べ、
  // 重複で幅に届かなければ前回の 2 倍以上を切り出して続ける。切り出しは対数回。
  // admit を自分で渡したときは、先に整列する候補数 = 幅 × 倍率。どちらも 0
  // で全候補を調べる。選ばれる盤面は同じ。
  int shortlist = 3;
};
// emit した候補。apply では c.move、c.hash、c.rank を使う。apply の第 3 引数は
// auto const& c と書けば型を書かずに済む。
template <class Move, class Rank = int> struct Candidate {
  Rank rank;  // emit の第 1 引数（評価値）
  Hash hash;  // emit の第 2 引数（次の盤面の hash）
  int parent; // 現在の層における親の添字（通常は使わない）
  Move move;  // emit の第 3 引数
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
// search の結果。最後に盤面が残った層（depth_reached 層目）の 1 位を
// final_trace と final_rank で指す。
//   complete   depth 層をすべて回った。
//   timed_out  期限で打ち切った。final_trace
//   は途中の層までの手なので、そのまま出すと不完全な答えになる。 どちらも false
//   ある層で候補が 1 つも出なかった（admit が全部はじいた場合も）。final_trace
//   はその直前の層の 1 位。 depth が 0 のときは complete だが final_rank は空。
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

  // trace の盤面まで打った手を、最初の手から順に返す。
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
// 同じ層での hash 重複を除くオープンアドレス法ハッシュ表。
// 世代スタンプ（stamp）で O(1) クリアでき、unordered_set
// のような要素ごとの確保・解放を避けられる。
struct UniqueHash {
  int last_turn = 0;
  struct Slot {
    Hash key;
    int idx;
    std::uint32_t stamp;
  };
  std::vector<Slot> table;
  std::size_t used = 0;
  unsigned shift = 56;
  std::uint32_t stamp = 1;
  void reset(int turn) {
    last_turn = turn;
    used = 0;
    if (++stamp == 0) {
      for (auto &s : table)
        s.stamp = 0;
      stamp = 1;
    }
  }
  void grow() {
    unsigned bits = 8;
    while ((std::size_t{1} << bits) <= table.size())
      ++bits;
    std::size_t cap = std::size_t{1} << bits, mask = cap - 1;
    unsigned ns = 64 - bits;
    std::vector<Slot> nt(cap, Slot{0, -1, 0});
    for (auto const &s : table)
      if (s.stamp == stamp) {
        std::size_t i =
            static_cast<std::size_t>((s.key * 11400714819323198485ULL) >> ns);
        while (nt[i].stamp == stamp)
          i = (i + 1) & mask;
        nt[i] = s;
      }
    table.swap(nt);
    shift = ns;
  }
  // 同じ hash が既にあれば登録済みの idx への参照と false、新規なら idx
  // を登録して true を返す。
  std::pair<int &, bool> insert_or_get(Hash h, int idx) {
    if (used * 2 >= table.size())
      grow();
    std::size_t mask = table.size() - 1;
    std::size_t i =
        static_cast<std::size_t>((h * 11400714819323198485ULL) >> shift);
    while (table[i].stamp == stamp) {
      if (table[i].key == h)
        return {table[i].idx, false};
      i = (i + 1) & mask;
    }
    table[i] = {h, idx, stamp};
    ++used;
    return {table[i].idx, true};
  }
  bool operator()(int turn, auto const &candidate) {
    if (last_turn != turn)
      reset(turn);
    return insert_or_get(candidate.hash, 0).second;
  }
};

// 1 層ごとに、全盤面の generate → 評価値の高い順に並べる → hash
// が同じ候補を除く → 上位 width 個に apply。 hash
// が同じ候補は同じ盤面とみなして 1 つだけ残す。hash を仮に全部 0
// にすると、各層に 1 個しか残らず 幅 1 と同じになる。重複を除かないなら、admit
// に [](int, auto const&) { return true; } を渡す。 評価値の決め方
//   ・評価値は、同じ層の候補を並べるためだけに使う。違う層の評価値どうしは比べない。
//     例外は最後の層で、try_widths が幅ごとに最後の層の 1
//     位の評価値を比べ、最良の手順を選ぶ。
//   ・評価値 = ここまでの真の得点 + 残りの見積もり。候補ごとに一から計算する。
//     親の評価値（c.rank）には足し込まない。親の評価値には親の見積もりが入っていて、見積もりが層の数だけ積み重なる。
//     例　-(ここまでの費用 + 残りの費用の見積もり)。見積もりの重みは param
//     で調整できるようにする。
//   ・ここまでの真の得点を State に持たせるかどうか
//       持たせる　　得点が打った順番で決まり、今の盤面から計算し直せない（または重い）とき。
//                   例　通ったマスの得点を集める（beam_grid.cpp）、1
//                   手の費用が打った時点の盤面で変わる。 generate
//                   で「親の真の得点 + この手の増分」を計算して Move
//                   に入れ、apply で写す。 s.score = c.rank
//                   と写すのは、評価値に見積もりを足していないときだけ正しい。
//       持たせない　得点が今の盤面だけで決まり、安く計算できるとき（残りの数、目標までの距離など）。
//                   同じ層の全候補で同じ値になるもの（手数を最小化するときの、ここまでの手数
//                   = turn）も要らない。
//                   ただし「何もしない手」で残る盤面があると手数が turn
//                   とずれるので、持たせる（beam_goal.cpp の moves）。
//   ・最後の層（turn ==
//   depth）では見積もりを足さず、評価値を真の得点にする。try_widths
//   や出力の比較は
//     final_rank を真の得点として扱う。
//   ・depth より前に終わる盤面（目標を全部達成した等）は候補が 0
//   個になり、次の層で消える。
//     終わった盤面では「何もしない手」を 1 つ、評価値 = 真の得点、hash = 親の
//     hash で emit する（beam_goal.cpp）。 apply
//     はその手を見分けて何もしない。restore
//     した手順にも残るので、出力の前に除く。
//     真の得点は途中の層の評価値と同じ尺度にする。終わっていない盤面が最後の層で
//     1 位にならないよう、 見積もりは終わるまで正の値にする。
// デバッグ　apply の最後で hash を盤面から全部計算し直し、c.hash と等しいことを
// assert で確かめる。
//           答えの手順を頭から打ち直して真の得点を計算し、best.best_rank と
//           cerr で比べる。違えば評価値か apply に誤りがある。
// 手の数が決まっていない問題（何手で止めてもよい）では、depth
// を決め打ちすると答えの大きさまで決まってしまう。 打てる手が depth
// より前に尽きた探索は完走扱いにならず、try_widths はそれを数えない（passes ==
// 0）。 次のどちらかにする。どの盤面からも「ここで止める手」（何もしない手）を
// emit して最後の層まで残す。
// または、下のやり方で途中の盤面のうち真の得点が最良のものを保存し、それを答えにする。
// 途中の盤面を答えとして残したいときは、generate で真の得点、親の trace（第 3
// 引数）、最後の手を保存する。 答えは restore(保存した trace)
// の末尾に最後の手を足したもの。try_widths は各回の結果を捨てるので、 この
// restore は run の中で行う。 better は候補の優先順、admit
// は層内での採否、project は履歴に残す行動を決める（通常は既定のまま）。 Rank
// は評価値の型。search<Move, double>
// のように必ず書く（省略するとコンパイルエラー）。
template <class Move, class Rank, class State, class Generate, class Apply,
          class Better = HigherRank, class Admit = UniqueHash,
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
  std::vector<int> picked;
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
        if (i > 0 && !candidates.empty())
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
    if (candidates.empty())
      return result;
    picked.clear();
    const std::size_t target_w = static_cast<std::size_t>(opt.width);
    picked.reserve(std::min(candidates.size(), target_w));
    if constexpr (std::is_same_v<std::decay_t<Admit>, UniqueHash>) {
      // 既定の重複除去では全体 sort を避け、必要範囲だけ nth_element
      // で切り出しながら重複除去する。
      auto better_idx = [&](int a, int b) {
        return better(candidates[a], candidates[b]);
      };
      if (target_w == 1) {
        picked.push_back(static_cast<int>(
            std::min_element(candidates.begin(), candidates.end(), better) -
            candidates.begin()));
      } else {
        admit.reset(turn);
        std::size_t chunk = 0;
        for (std::size_t pos = 0, n = candidates.size();
             pos < n && picked.size() < target_w;) {
          std::size_t rem = target_w - picked.size(), end = n;
          if (opt.shortlist > 0) {
            chunk = std::max(
                {rem * 2, rem + 32,
                 chunk * 2}); // 毎回 2 倍以上にして、切り出しを対数回に抑える
            if (chunk < n - pos) {
              end = pos + chunk;
              std::nth_element(candidates.begin() + pos,
                               candidates.begin() + end, candidates.end(),
                               better);
            }
          }
          if (expired()) {
            result.timed_out = true;
            return result;
          }
          for (std::size_t i = pos; i < end; ++i) {
            if (((i - pos) & 1023) == 1023 && expired()) {
              result.timed_out = true;
              return result;
            }
            auto [slot, fresh] = admit.insert_or_get(
                candidates[i].hash, static_cast<int>(picked.size()));
            if (fresh)
              picked.push_back(static_cast<int>(i));
            else {
              ++result.stats.duplicates;
              if (better(candidates[i], candidates[picked[slot]]))
                picked[slot] = static_cast<int>(i);
            }
          }
          pos = end;
        }
        if (picked.size() > target_w) {
          std::nth_element(picked.begin(), picked.begin() + target_w,
                           picked.end(), better_idx);
          picked.resize(target_w);
        }
        // 先頭だけは 1 位にしておく（final_rank / final_trace と finish_margin
        // 時の幅 1 展開で使う）。
        if (picked.size() > 1)
          std::iter_swap(
              picked.begin(),
              std::min_element(picked.begin(), picked.end(), better_idx));
      }
    } else {
      auto middle = candidates.end();
      if (opt.shortlist > 0) {
        middle = candidates.begin() +
                 std::min(candidates.size(),
                          static_cast<std::size_t>(opt.shortlist) * target_w);
        if (middle != candidates.end())
          std::nth_element(candidates.begin(), middle, candidates.end(),
                           better);
      }
      if (expired()) {
        result.timed_out = true;
        return result;
      }
      std::sort(candidates.begin(), middle, better);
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
        picked.push_back(static_cast<int>(it - candidates.begin()));
        if (picked.size() == target_w)
          break;
      }
    }
    if (expired()) {
      result.timed_out = true;
      return result;
    }
    if (picked.empty())
      return result;
    next.clear();
    next.reserve(picked.size());
    for (std::size_t k = 0; k < picked.size(); ++k) {
      if ((k & 31) == 0 && expired()) {
        result.timed_out = true;
        return result;
      }
      auto const &c = candidates[picked[k]];
      auto const &parent = current[c.parent];
      result.history.push_back({parent.trace, project(c.move)});
      next.emplace_back(parent.state, static_cast<int>(result.history.size()));
      apply(next.back().state, turn, c);
      ++result.stats.copied;
    }
    if (expired()) {
      result.timed_out = true;
      return result;
    }
    result.final_rank = candidates[picked[0]].rank;
    result.depth_reached = turn;
    result.final_trace = next.front().trace;
    current.swap(next);
  }
  result.complete = true;
  return result;
}

// 任意部品。幅を変えて順に探索し、完走したもののうち final_rank
// が最良の手順を返す。 先頭を幅 1 にすると、広い幅が時間切れになっても幅 1
// の答えが残る（時間切れの回は捨てて打ち切る）。 final_rank
// で比べるので、最後の層の評価値を真の得点にしておく。passes == 0
// なら完走した回がない（depth が 0 のときも 0）。 型引数は省略でき、run
// の戻り値から決まる（try_widths<Move, double> と書いてもよい）。 書くなら
// search と同じ型にする。違うとコンパイルエラー。 例　auto run = [&](int width)
// { opt.width = width; return search<Move, double>(root, opt, generate, apply);
// };
//     auto best = try_widths({1, positive_param("WIDTH", 100)}, run);   //
//     best.path が手順
template <class Action, class Rank> struct WidthResults {
  std::vector<Action> path;
  std::optional<Rank> first_rank, best_rank;
  int best_width = 0, passes = 0;
  Stats stats;
};
template <class Action = void, class Rank = void, class Run,
          class IsBetter = std::greater<>>
auto try_widths(std::initializer_list<int> widths, Run run,
                IsBetter is_better = {}) {
  using RunResult = std::remove_cvref_t<std::invoke_result_t<Run &, int>>;
  using RunRank = typename std::remove_cvref_t<
      decltype(std::declval<RunResult &>().final_rank)>::value_type;
  using RunAction = typename std::remove_cvref_t<
      decltype(std::declval<RunResult const &>().restore(0))>::value_type;
  static_assert(std::is_void_v<Rank> || std::is_same_v<Rank, RunRank>,
                "try_widths<Move, Rank> の Rank は search "
                "と同じ型にする（型引数は省略できる）");
  static_assert(std::is_void_v<Action> || std::is_same_v<Action, RunAction>,
                "try_widths<Move> の Move は search の Move（project "
                "を渡したときはその戻り値の型）と同じにする");
  WidthResults<RunAction, RunRank> best;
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
// で新しい判定関数を作る。セル配列は探索間で再利用する。 返す判定関数は this
// を指すので、名前を付けた EndpointDiversity
// から呼ぶ（一時オブジェクトからはコンパイルエラー）。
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
  auto admission(auto endpoint) & {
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
#endif // AHC_BEAM_TEMPLATE_CPP

constexpr int N = 50;

namespace {
using namespace ahc_beam;

struct BoardState {
  int pos;
  Hash hash;
  ll score;
  bitset<N * N> passed; // passed[k]: 種類kのマスをすでに通過したか
  int prev_dir =
      -1; // 直前の手の方向（-1: 何もしない手、0: 上、1: 下、2: 左、3: 右）
};
struct BoardMove {
  int dir, pos;
  ll score;
};
} // namespace
int sy, sx;
vi p(N *N);
vi g(N *N); // g[v]; vの種類
BoardState root;

void input() {
  cin >> sy >> sx;
  rep(i, N * N) { cin >> g[i]; }
  rep(i, N * N) { cin >> p[i]; }
}
int main() {
  Timer timer;
  cin.tie(0)->sync_with_stdio(0);
  input();
  Rng rng;
  Zobrist z(N * N, 2, rng);
  const double weight = param("W1", 9.2486);
  root.pos = sy * N + sx;
  root.hash = z.at(root.pos, 0) ^ z.at(g[root.pos], 1);
  root.score = p[root.pos];
  root.passed.set(g[root.pos]);

  auto generate = [&](BoardState const &s, int turn, int, auto emit) {
    constexpr int dr[] = {-1, 1, 0, 0}, dc[] = {0, 0, -1, 1};
    bool moved = false;
    rep(d, 4) {
      int r = s.pos / N + dr[d], c = s.pos % N + dc[d];
      if (r < 0 || r >= N || c < 0 || c >= N)
        continue;
      int v = r * N + c;
      if (s.passed[g[v]])
        continue;

      ll score = s.score + p[v];

      if (s.prev_dir != -1 && s.prev_dir == d) {
        score -= weight * 10;
      }
      Hash hash = s.hash ^ z.at(v, 0) ^ z.at(v, 1) ^ z.at(s.pos, 0);
      emit(score, hash, BoardMove{static_cast<int>(d), v, score});
      moved = true;
    }
    if (!moved) {
      emit(s.score, s.hash, BoardMove{-1, s.pos, s.score});
    }
  };

  auto apply = [](BoardState &s, int, Candidate<BoardMove, double> const &c) {
    if (c.move.dir == -1)
      return; // ③ 盤面も hash も親のまま
    s.pos = c.move.pos;
    s.score = c.move.score;
    s.hash = c.hash;
    s.passed.set(g[c.move.pos]);
    s.prev_dir = c.move.dir;
  };

  string answer = "";
  Options opt{.depth = N * N, .deadline = timer.deadline()};

  EndpointDiversity<2> diversity(
      N * N); // 終点（今いるマス）ごとに、hash の違う盤面を 2 個まで残す
  auto run = [&](int width) {
    opt.width = width;
    auto admit = diversity.admission([](auto const &c) { return c.move.pos; });
    return search<BoardMove, double>(root, opt, generate, apply, HigherRank{},
                                     admit);
  };

  auto best =
      try_widths<BoardMove, double>({1, positive_param("WIDTH", 842)}, run);
  // if (best.best_rank) { // 最後の層の評価値は真の得点
  //   answer.clear();
  //   for (auto move : best.path)
  //     answer += "UDLR"[move.dir];
  // }

  for (auto move : best.path) {
    if (move.dir == -1)
      break;
    answer += "UDLR"[move.dir];
  }

  std::cout << answer << '\n';
}
