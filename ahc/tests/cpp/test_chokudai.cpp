// ahc/templates/chokudai.cpp (namespace ahc_chokudai) の単体テスト。
// 「無制限」= Options{depth, width, node_cap = 10'000'000, limit_ms = 1e12} と新しい Timer。
// 問題 G (samples/chokudai_grid.cpp と同じ盤面問題) と問題 D (key = 位置だけの DP) を全探索・DP と比べる。
#include "chokudai.cpp"
#include "check.hpp"

#include <chrono>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <vector>

namespace cd = ahc_chokudai;

#if defined(_GLIBCXX_DEBUG) || defined(__SANITIZE_ADDRESS__)
inline constexpr bool kSlow = true;
#else
inline constexpr bool kSlow = false;
#endif

namespace {
using ll = long long;

struct Rng {
    std::uint64_t x;
    explicit Rng(std::uint64_t k) : x((test_seed() + k) * 0x9E3779B97F4A7C15ULL | 1) {
        for (int i = 0; i < 8; ++i) next();
    }
    std::uint64_t next() {
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        return x;
    }
    int uniform(int lo, int hi) { return lo + static_cast<int>(next() % static_cast<std::uint64_t>(hi - lo + 1)); }
};

cd::Options unlimited(int depth, int width) { return cd::Options{depth, width, 10'000'000, 1e12}; }

void clear_env() {
    unsetenv("P_WIDTH");
    unsetenv("P_NODES");
    unsetenv("P_TL");
}

// 優先度: 0 = 得点 (良い順)、1 = -得点 (悪い順)、2 = 乱数。
double rank_of(int mode, ll score, Rng& rng) {
    if (mode == 0) return static_cast<double>(score);
    if (mode == 1) return -static_cast<double>(score);
    return static_cast<double>(rng.next() % 1000);
}

// ---------------------------------------------------------------- 問題 G

struct GProb {
    int h, w, T;
    std::vector<int> pts;
    std::vector<cd::Key> zp, zv;
    int nb(int pos, int d) const {
        constexpr int dr[] = {-1, 1, 0, 0}, dc[] = {0, 0, -1, 1};
        int r = pos / w + dr[d], c = pos % w + dc[d];
        return r < 0 || r >= h || c < 0 || c >= w ? -1 : r * w + c;
    }
};

GProb make_g(Rng& rng) {
    GProb g;
    do {
        g.h = rng.uniform(1, 3);
        g.w = rng.uniform(1, 3);
    } while (g.h * g.w < 2);
    g.T = rng.uniform(1, 7);
    for (int i = 0; i < g.h * g.w; ++i) {
        g.pts.push_back(rng.uniform(-5, 20));
        g.zp.push_back(rng.next());
        g.zv.push_back(rng.next());
    }
    return g;
}

// 手順の再生。不正な手があれば nullopt。開始マスは訪問済みで、その点も得点に含まれる。
std::optional<ll> replay(const GProb& g, const std::vector<int>& moves) {
    int pos = 0;
    unsigned seen = 1;
    ll score = g.pts[0];
    for (int d : moves) {
        if (d < 0 || d > 3) return std::nullopt;
        int v = g.nb(pos, d);
        if (v < 0) return std::nullopt;
        if (!(seen >> v & 1)) score += g.pts[v];
        seen |= 1u << v;
        pos = v;
    }
    return score;
}

ll brute(const GProb& g, int pos, unsigned seen, int t, ll score) {
    if (t == g.T) return score;
    ll best = LLONG_MIN;
    for (int d = 0; d < 4; ++d) {
        int v = g.nb(pos, d);
        if (v < 0) continue;
        ll s = score + ((seen >> v & 1) ? 0 : g.pts[v]);
        best = std::max(best, brute(g, v, seen | (1u << v), t + 1, s));
    }
    return best;
}
ll brute(const GProb& g) { return brute(g, 0, 1u, 0, g.pts[0]); }

// 各ターン最初の合法手を取る完成済みの予備解。
cd::Answer<int, ll> g_fallback(const GProb& g) {
    cd::Answer<int, ll> fb{{}, 0};
    int pos = 0;
    for (int t = 0; t < g.T; ++t)
        for (int d = 0; d < 4; ++d)
            if (int v = g.nb(pos, d); v >= 0) {
                fb.moves.push_back(d);
                pos = v;
                break;
            }
    fb.score = *replay(g, fb.moves);
    return fb;
}

// State の種類。どれも pos, key, score と seen_at / mark を持つ。
struct PodS {
    int pos;
    cd::Key key;
    ll score;
    unsigned seen = 0;
    PodS(int p, cd::Key k, ll s) : pos(p), key(k), score(s) { mark(p); }
    bool seen_at(int v) const { return seen >> v & 1; }
    void mark(int v) { seen |= 1u << v; }
};
// vector<int> を持つ State (訪問履歴を vector で持つ。破損すると generate の結果が変わる)。
struct VecS {
    int pos;
    cd::Key key;
    ll score;
    std::vector<int> trail;
    VecS(int p, cd::Key k, ll s) : pos(p), key(k), score(s) { mark(p); }
    bool seen_at(int v) const { return std::find(trail.begin(), trail.end(), v) != trail.end(); }
    void mark(int v) { trail.push_back(v); }
};
// コピー代入できない State (const メンバー)。free_states の再利用は使われず、毎回 push される。
struct ConstS {
    const int tag;
    int pos;
    cd::Key key;
    ll score;
    std::vector<int> trail;
    ConstS(int p, cd::Key k, ll s) : tag(7), pos(p), key(k), score(s) { mark(p); }
    bool seen_at(int v) const { return std::find(trail.begin(), trail.end(), v) != trail.end(); }
    void mark(int v) { trail.push_back(v); }
};
static_assert(std::is_copy_assignable_v<PodS>);
static_assert(std::is_copy_assignable_v<VecS>);
static_assert(!std::is_copy_assignable_v<ConstS>);
static_assert(std::is_copy_constructible_v<ConstS>);

// デフォルトコンストラクタを持たない Action 型。
struct Dir {
    explicit Dir(int d_) : d(d_) {}
    int d;
};
static_assert(!std::is_default_constructible_v<Dir>);

template <class A> A mk(int d) {
    if constexpr (std::is_same_v<A, Dir>) return Dir(d);
    else return d;
}
int to_int(int a) { return a; }
int to_int(const Dir& a) { return a.d; }
template <class A> std::vector<int> ints(const std::vector<A>& v) {
    std::vector<int> r;
    for (const auto& a : v) r.push_back(to_int(a));
    return r;
}

struct GResult {
    cd::Answer<int, ll> ans;  // moves は int に直したもの
    cd::Stats st;
    ll calls = 0;
    bool bad_tag = false;
};

template <class S, class A = int>
GResult g_search(const GProb& g, cd::Options opt, int rank_mode, Rng& rng, const cd::Timer* timer = nullptr,
                 const cd::Answer<int, ll>* fb_override = nullptr) {
    GResult res;
    cd::Answer<int, ll> fb = fb_override ? *fb_override : g_fallback(g);
    cd::Answer<A, ll> fallback{{}, fb.score};
    for (int d : fb.moves) fallback.moves.push_back(mk<A>(d));
    S root(0, g.zp[0] ^ g.zv[0], g.pts[0]);
    auto generate = [&](const S& s, int, auto emit) {
        ++res.calls;
        if constexpr (requires { s.tag; }) {
            if (s.tag != 7) res.bad_tag = true;
        }
        for (int d = 0; d < 4; ++d) {
            int v = g.nb(s.pos, d);
            if (v < 0) continue;
            bool fresh = !s.seen_at(v);
            ll score = s.score + (fresh ? g.pts[v] : 0);
            cd::Key key = s.key ^ g.zp[s.pos] ^ g.zp[v] ^ (fresh ? g.zv[v] : 0);
            emit(mk<A>(d), key, score, rank_of(rank_mode, score, rng));
        }
    };
    auto apply = [&](S& s, const A& a, cd::Key key, ll score) {
        s.pos = g.nb(s.pos, to_int(a));
        s.mark(s.pos);
        s.key = key;
        s.score = score;
    };
    cd::Timer own;
    auto answer = cd::search(root, timer ? *timer : own, opt, std::move(fallback), generate, apply, res.st);
    res.ans.moves = ints(answer.moves);
    res.ans.score = answer.score;
    return res;
}

// 結果の検査: 長さ T・合法・再生した得点が一致・予備解以上。
void check_legal(const GProb& g, const GResult& r, const cd::Answer<int, ll>& fb, const char* what, int iter) {
    CHECK_MSG(r.ans.moves.size() == static_cast<std::size_t>(g.T), what << " iter " << iter << ": size " << r.ans.moves.size());
    auto rep = replay(g, r.ans.moves);
    CHECK_MSG(rep.has_value(), what << " iter " << iter << ": illegal moves");
    if (rep) CHECK_MSG(*rep == r.ans.score, what << " iter " << iter << ": replay " << *rep << " score " << r.ans.score);
    CHECK_MSG(r.ans.score >= fb.score, what << " iter " << iter << ": below fallback " << fb.score << " < " << r.ans.score);
}

template <class S, class A = int>
void exact_check(const GProb& g, int width, int mode, Rng& rng, const char* what, int iter) {
    auto fb = g_fallback(g);
    GResult r = g_search<S, A>(g, unlimited(g.T, width), mode, rng);
    check_legal(g, r, fb, what, iter);
    const ll want = std::max(brute(g), fb.score);
    CHECK_MSG(r.ans.score == want, what << " iter " << iter << " width " << width << " mode " << mode << " h " << g.h
                                        << " w " << g.w << " T " << g.T << ": got " << r.ans.score << " want " << want);
    CHECK(!r.bad_tag);
}

// ---------------------------------------------------------------- 問題 D

struct DProb {
    int P, D;
    std::vector<int> r;  // r[(t * P + from) * P + to]
    int reward(int t, int from, int to) const { return r[(static_cast<std::size_t>(t) * P + from) * P + to]; }
};
struct DS {
    int pos, t;
    ll score;
};

DProb make_d(Rng& rng) {
    DProb d;
    d.P = rng.uniform(2, 6);
    d.D = rng.uniform(1, 8);
    d.r.resize(static_cast<std::size_t>(d.D) * d.P * d.P);
    for (int& x : d.r) x = rng.uniform(-10, 10);
    return d;
}

ll d_optimum(const DProb& d) {
    std::vector<ll> cur(d.P, LLONG_MIN / 2);
    cur[0] = 0;
    for (int t = 0; t < d.D; ++t) {
        std::vector<ll> nxt(d.P, LLONG_MIN / 2);
        for (int a = 0; a < d.P; ++a)
            for (int b = 0; b < d.P; ++b) nxt[b] = std::max(nxt[b], cur[a] + d.reward(t, a, b));
        cur = nxt;
    }
    return *std::max_element(cur.begin(), cur.end());
}

std::optional<ll> d_replay(const DProb& d, const std::vector<int>& moves) {
    int pos = 0;
    ll s = 0;
    for (int t = 0; t < static_cast<int>(moves.size()); ++t) {
        if (moves[t] < 0 || moves[t] >= d.P) return std::nullopt;
        s += d.reward(t, pos, moves[t]);
        pos = moves[t];
    }
    return s;
}

}  // namespace

// ---------------------------------------------------------------- 全探索との一致 (問題 G)

// 無制限なら、幅 1 と 3 のどちらでも答えは全探索の最適 (予備解以上)・合法・再生得点が一致。
TEST(exact_grid_vs_bruteforce) {
    Rng rng(1);
    const int N = kSlow ? 40 : 300;
    for (int iter = 0; iter < N; ++iter) {
        GProb g = make_g(rng);
        for (int width : {1, 3}) exact_check<PodS>(g, width, 0, rng, "grid", iter);
    }
}

// 優先度が悪い順 (-得点)・乱数でも答えは変わらない (同じ key への置き換えと再展開が正しく動く)。
TEST(exact_grid_misleading_ranks) {
    Rng rng(2);
    const int N = kSlow ? 40 : 300;
    for (int iter = 0; iter < N; ++iter) {
        GProb g = make_g(rng);
        for (int width : {1, 3})
            for (int mode : {1, 2}) exact_check<PodS>(g, width, mode, rng, "grid-mislead", iter);
    }
}

// vector を持つ State / コピー代入できない State / デフォルトコンストラクタのない Action でも全探索と一致。
// (free_states の再利用で State が壊れると、vector の中身が変わり結果が変わるか ASan/UBSan が検出する。)
TEST(exact_grid_state_and_action_types) {
    Rng rng(3);
    const int N = kSlow ? 30 : 200;
    for (int iter = 0; iter < N; ++iter) {
        GProb g = make_g(rng);
        for (int width : {1, 3})
            for (int mode : {0, 1, 2}) {
                exact_check<VecS>(g, width, mode, rng, "vec-state", iter);
                exact_check<ConstS>(g, width, mode, rng, "const-state", iter);
                exact_check<PodS, Dir>(g, width, mode, rng, "dir-action", iter);
                exact_check<ConstS, Dir>(g, width, mode, rng, "const-dir", iter);
            }
    }
}

// ---------------------------------------------------------------- 支配 (問題 D)

// key が位置だけの問題 (将来は位置と残り深さだけで決まる)。同じ深さ・key の支配で厳密な DP と一致する。
TEST(exact_dominance_dp) {
    Rng rng(4);
    const int N = kSlow ? 60 : 400;
    int with_dominated = 0;
    for (int iter = 0; iter < N; ++iter) {
        DProb d = make_d(rng);
        for (int width : {1, 2})
            for (int mode : {0, 1, 2}) {
                cd::Answer<int, ll> fb{std::vector<int>(d.D, 0), 0};
                fb.score = *d_replay(d, fb.moves);
                auto generate = [&](const DS& s, int, auto emit) {
                    for (int to = 0; to < d.P; ++to) {
                        ll score = s.score + d.reward(s.t, s.pos, to);
                        emit(to, cd::Key(to), score, rank_of(mode, score, rng));
                    }
                };
                auto apply = [](DS& s, int a, cd::Key, ll score) {
                    s.pos = a;
                    ++s.t;
                    s.score = score;
                };
                cd::Stats st;
                cd::Timer timer;
                auto ans = cd::search(DS{0, 0, 0}, timer, unlimited(d.D, width), fb, generate, apply, st);
                auto rep = d_replay(d, ans.moves);
                CHECK_MSG(ans.moves.size() == static_cast<std::size_t>(d.D), "iter " << iter);
                CHECK_MSG(rep.has_value() && *rep == ans.score, "iter " << iter << " replay mismatch");
                const ll want = std::max(d_optimum(d), fb.score);
                CHECK_MSG(ans.score == want, "iter " << iter << " width " << width << " mode " << mode << " P " << d.P << " D "
                                                     << d.D << ": got " << ans.score << " want " << want);
                if (st.dominated > 0) ++with_dominated;
            }
    }
    CHECK_GT(with_dominated, 0);
}

// P=6, D=8 の問題 (6^8 通りの手順) でも、支配で探索が収まり (stats.dominated > 0)、DP の最適に一致する。
TEST(dominance_larger_dp) {
    Rng rng(5);
    DProb d;
    d.P = 6;
    d.D = 8;
    d.r.resize(static_cast<std::size_t>(d.D) * d.P * d.P);
    for (int& x : d.r) x = rng.uniform(-10, 10);
    auto generate = [&](const DS& s, int, auto emit) {
        for (int to = 0; to < d.P; ++to) {
            ll score = s.score + d.reward(s.t, s.pos, to);
            emit(to, cd::Key(to), score, double(score));
        }
    };
    auto apply = [](DS& s, int a, cd::Key, ll score) {
        s.pos = a;
        ++s.t;
        s.score = score;
    };
    cd::Stats st;
    cd::Timer timer;
    cd::Answer<int, ll> fb{std::vector<int>(d.D, 0), 0};
    fb.score = *d_replay(d, fb.moves);
    auto ans = cd::search(DS{0, 0, 0}, timer, unlimited(d.D, 1), fb, generate, apply, st);
    CHECK_EQ(ans.score, std::max(d_optimum(d), fb.score));
    CHECK_GT(st.dominated, 0u);
}

// ---------------------------------------------------------------- 予備解と検証

namespace {
// 単純な問題: 各状態から 2 手 (得点 +1, +2)。generate の呼び出し回数を数える。
cd::Answer<int, ll> t_search(cd::Options opt, cd::Answer<int, ll> fb, const cd::Timer& timer, ll& calls, cd::Stats& st) {
    struct TS {
        int t;
        ll score;
    };
    auto gen = [&](const TS& s, int, auto emit) {
        ++calls;
        for (int a = 0; a < 2; ++a) emit(a, cd::Key(a), s.score + a + 1, double(a));
    };
    auto app = [](TS& s, int, cd::Key, ll score) {
        ++s.t;
        s.score = score;
    };
    return cd::search(TS{0, 0}, timer, opt, std::move(fb), gen, app, st);
}
}  // namespace

// 期限がすでに過ぎている (Timer の開始を 10 秒前にして limit_ms = 1) → 予備解がそのまま返り、generate は呼ばれない。
TEST(limit_already_passed_returns_fallback) {
    cd::Timer timer;
    timer.start = cd::Timer::Clock::now() - std::chrono::seconds(10);
    cd::Answer<int, ll> fb{{0, 1, 0, 1, 0}, 3};
    ll calls = 0;
    cd::Stats st;
    auto ans = t_search(cd::Options{5, 2, 1000, 1.0}, fb, timer, calls, st);
    CHECK(ans.moves == fb.moves);
    CHECK_EQ(ans.score, 3);
    CHECK_EQ(calls, 0);
    CHECK_EQ(st.expanded, 0u);
    CHECK_EQ(st.stored, 0);
    // 問題 G でも同じ (期限切れ → 予備解のまま)。
    Rng rng(6);
    GProb g = make_g(rng);
    auto gfb = g_fallback(g);
    GResult r = g_search<PodS>(g, cd::Options{g.T, 1, 1000, 1.0}, 0, rng, &timer);
    CHECK(r.ans.moves == gfb.moves);
    CHECK_EQ(r.ans.score, gfb.score);
    CHECK_EQ(r.calls, 0);
}

// node_cap < depth → 予備解のまま。depth == 0 で予備解が空 → そのまま。
TEST(small_node_cap_and_zero_depth_return_fallback) {
    cd::Timer timer;
    cd::Answer<int, ll> fb{{1, 1, 1, 1, 1}, 5};
    ll calls = 0;
    cd::Stats st;
    auto ans = t_search(cd::Options{5, 1, 4, 1e12}, fb, timer, calls, st);
    CHECK(ans.moves == fb.moves);
    CHECK_EQ(ans.score, 5);
    CHECK_EQ(calls, 0);
    // node_cap == depth なら探索する (予備解より良い解を見つけられる)。
    ans = t_search(cd::Options{5, 1, 5, 1e12}, fb, timer, calls, st);
    CHECK_GT(calls, 0);
    CHECK_GE(ans.score, 5);
    CHECK_EQ(ans.moves.size(), 5u);
    // depth 0 は予備解 (空) のまま。得点も変わらない。
    calls = 0;
    cd::Answer<int, ll> empty{{}, 42};
    auto z = t_search(cd::Options{0, 3, 100, 1e12}, empty, timer, calls, st);
    CHECK(z.moves.empty());
    CHECK_EQ(z.score, 42);
    CHECK_EQ(calls, 0);
}

// 予備解が到達できるどの解よりも良ければ、予備解がそのまま (手順も得点も) 返る。
TEST(better_fallback_is_returned_unchanged) {
    cd::Timer timer;
    cd::Answer<int, ll> fb{{1, 0, 1, 0}, 1'000'000};  // 実際の得点より大きい
    ll calls = 0;
    cd::Stats st;
    auto ans = t_search(unlimited(4, 2), fb, timer, calls, st);
    CHECK_GT(calls, 0);
    CHECK(ans.moves == fb.moves);
    CHECK_EQ(ans.score, 1'000'000);
    // 問題 G で、最適解と同点の予備解 (同点は更新しない: moves は予備解のまま)。
    Rng rng(7);
    for (int iter = 0; iter < 50; ++iter) {
        GProb g = make_g(rng);
        // 最適な手順を探して予備解にする。
        std::vector<int> moves;
        const ll opt = brute(g);
        int pos = 0;
        unsigned seen = 1;
        ll score = g.pts[0];
        for (int t = 0; t < g.T; ++t)
            for (int d = 0; d < 4; ++d) {
                int v = g.nb(pos, d);
                if (v < 0) continue;
                ll s = score + ((seen >> v & 1) ? 0 : g.pts[v]);
                if (brute(g, v, seen | (1u << v), t + 1, s) == opt) {
                    moves.push_back(d);
                    pos = v;
                    seen |= 1u << v;
                    score = s;
                    break;
                }
            }
        cd::Answer<int, ll> best{moves, opt};
        GResult r = g_search<PodS>(g, unlimited(g.T, 2), 0, rng, nullptr, &best);
        CHECK_MSG(r.ans.moves == moves && r.ans.score == opt, "iter " << iter);
    }
}

// 不正な Options・予備解は std::invalid_argument。
TEST(invalid_arguments_throw) {
    cd::Timer timer;
    ll calls = 0;
    cd::Stats st;
    cd::Answer<int, ll> fb3{{0, 0, 0}, 3};
    CHECK_THROWS(t_search(cd::Options{3, 1, 100, 1e12}, cd::Answer<int, ll>{{0, 0}, 2}, timer, calls, st), std::invalid_argument);
    CHECK_THROWS(t_search(cd::Options{3, 1, 100, 1e12}, cd::Answer<int, ll>{{0, 0, 0, 0}, 4}, timer, calls, st),
                 std::invalid_argument);
    CHECK_THROWS(t_search(cd::Options{3, 0, 100, 1e12}, fb3, timer, calls, st), std::invalid_argument);
    CHECK_THROWS(t_search(cd::Options{3, -1, 100, 1e12}, fb3, timer, calls, st), std::invalid_argument);
    CHECK_THROWS(t_search(cd::Options{3, 1, 0, 1e12}, fb3, timer, calls, st), std::invalid_argument);
    CHECK_THROWS(t_search(cd::Options{3, 1, -5, 1e12}, fb3, timer, calls, st), std::invalid_argument);
    CHECK_THROWS(t_search(cd::Options{-1, 1, 100, 1e12}, cd::Answer<int, ll>{{}, 0}, timer, calls, st), std::invalid_argument);
    CHECK_THROWS(t_search(cd::Options{0, 1, 100, 1e12}, fb3, timer, calls, st), std::invalid_argument);  // 長さの不一致
    CHECK_EQ(calls, 0);
    // 期限切れでも検証は先に行われる。
    cd::Timer old;
    old.start = cd::Timer::Clock::now() - std::chrono::seconds(10);
    CHECK_THROWS(t_search(cd::Options{3, 0, 100, 1.0}, fb3, old, calls, st), std::invalid_argument);
    // 正しい引数なら投げない。
    CHECK_NOTHROW(t_search(cd::Options{3, 1, 100, 1e12}, fb3, timer, calls, st));
}

// ---------------------------------------------------------------- ノード上限と資源

// node_cap ごとに: 保存数は上限以下、答えは合法で再生得点が一致し予備解以上。cap < depth なら予備解のまま。
TEST(node_cap_limits_stored) {
    Rng rng(8);
    const int N = kSlow ? 25 : 120;
    for (int iter = 0; iter < N; ++iter) {
        GProb g = make_g(rng);
        auto fb = g_fallback(g);
        for (int cap : {1, g.T, g.T + 1, 10, 100, 1000})
            for (int width : {1, 3}) {
                cd::Options opt{g.T, width, cap, 1e12};
                GResult r = g_search<PodS>(g, opt, iter % 3, rng);
                check_legal(g, r, fb, "node-cap", iter);
                CHECK_MSG(r.st.stored <= cap, "iter " << iter << " cap " << cap << " stored " << r.st.stored);
                if (cap < g.T) {
                    CHECK_MSG(r.ans.moves == fb.moves && r.ans.score == fb.score, "iter " << iter << " cap " << cap);
                }
                GResult rv = g_search<VecS>(g, opt, iter % 3, rng);
                check_legal(g, rv, fb, "node-cap-vec", iter);
                CHECK_MSG(rv.st.stored <= cap, "iter " << iter << " cap " << cap << " stored " << rv.st.stored);
                GResult rc = g_search<ConstS, Dir>(g, opt, iter % 3, rng);
                check_legal(g, rc, fb, "node-cap-const", iter);
                CHECK_MSG(rc.st.stored <= cap, "iter " << iter << " cap " << cap << " stored " << rc.st.stored);
            }
    }
}

// ---------------------------------------------------------------- tuned / param

// param: P_<name> の解釈 (未設定/空/非数/後続文字/非有限 → fallback、前置空白・16進・指数は可)。
TEST(param_table) {
    {
        ScopedEnv e("P_XTEST", nullptr);
        CHECK_EQ(cd::param("XTEST", 7.5), 7.5);
    }
    struct Case {
        const char* text;
        double expect;
    };
    const Case cases[] = {
        {"", 9}, {"abc", 9}, {"1.5", 1.5}, {" 2", 2}, {"2 ", 9}, {"0x10", 16}, {"1e3", 1000},
        {"inf", 9}, {"-inf", 9}, {"nan", 9}, {"-3", -3}, {"1e999", 9}, {"1.5x", 9},
    };
    for (const auto& c : cases) {
        ScopedEnv e("P_XTEST", c.text);
        double got = cd::param("XTEST", 9);
        CHECK_MSG(got == c.expect, "text=\"" << c.text << "\" got " << got << " expect " << c.expect);
    }
}

// tuned(depth): 既定値と P_WIDTH / P_NODES / P_TL の上書き、範囲外・不正値の丸め。
TEST(tuned_defaults_and_overrides) {
    clear_env();
    ScopedEnv guard_w("P_WIDTH", nullptr), guard_n("P_NODES", nullptr), guard_t("P_TL", nullptr);
    cd::Options o = cd::tuned(17);
    CHECK_EQ(o.depth, 17);
    CHECK_EQ(o.width, 1);
    CHECK_EQ(o.node_cap, 100000);
    CHECK_EQ(o.limit_ms, 2000.0 - cd::time_reserve_ms);
    {
        ScopedEnv a("P_WIDTH", "3"), b("P_NODES", "50"), c("P_TL", "123");
        cd::Options p = cd::tuned(5);
        CHECK_EQ(p.depth, 5);
        CHECK_EQ(p.width, 3);
        CHECK_EQ(p.node_cap, 50);
        CHECK_EQ(p.limit_ms, 123.0);
    }
    {
        ScopedEnv a("P_WIDTH", "0"), b("P_NODES", "-7");
        cd::Options p = cd::tuned(5);
        CHECK_EQ(p.width, 1);
        CHECK_EQ(p.node_cap, 1);
    }
    {
        ScopedEnv a("P_WIDTH", "1e20"), b("P_NODES", "1e30");
        cd::Options p = cd::tuned(5);
        CHECK_EQ(p.width, INT_MAX);
        CHECK_EQ(p.node_cap, INT_MAX);
    }
    {
        ScopedEnv a("P_WIDTH", "2.9"), b("P_NODES", "abc"), c("P_TL", "nan");
        cd::Options p = cd::tuned(5);
        CHECK_EQ(p.width, 2);
        CHECK_EQ(p.node_cap, 100000);
        CHECK_EQ(p.limit_ms, 2000.0 - cd::time_reserve_ms);
    }
    {
        ScopedEnv a("P_WIDTH", "garbage"), b("P_NODES", ""), c("P_TL", "inf");
        cd::Options p = cd::tuned(0);
        CHECK_EQ(p.depth, 0);
        CHECK_EQ(p.width, 1);
        CHECK_EQ(p.node_cap, 100000);
        CHECK_EQ(p.limit_ms, 2000.0 - cd::time_reserve_ms);
    }
    CHECK_EQ(cd::tuned(3).node_cap, 100000);  // ScopedEnv は元に戻っている
}

// ---------------------------------------------------------------- 時間

// 1 回の generate が 1 ms かかる巨大な木: limit_ms の少し後 (+1 秒の余裕) までに戻り、答えは合法で予備解以上。
TEST(time_limit_is_respected) {
    struct TS {
        int t;
        cd::Key code;
        ll score;
    };
    const int depth = 30;
    auto gen = [](const TS& s, int, auto emit) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        for (int a = 0; a < 3; ++a) {
            cd::Key code = s.code * 3 + a + 1;
            emit(a, code, s.score + a, double(a));
        }
    };
    auto app = [](TS& s, int a, cd::Key key, ll score) {
        (void)a;
        ++s.t;
        s.code = key;
        s.score = score;
    };
    cd::Timer timer;
    const double limit = timer.ms() + 100;
    cd::Answer<int, ll> fb{std::vector<int>(depth, 0), 0};
    cd::Stats st;
    auto ans = cd::search(TS{0, 0, 0}, timer, cd::Options{depth, 1, 10'000'000, limit}, fb, gen, app, st);
    CHECK_LT(timer.ms(), limit + 1000);
    CHECK_GT(st.expanded, 0u);
    CHECK_EQ(ans.moves.size(), static_cast<std::size_t>(depth));
    ll sum = 0;
    bool legal = true;
    for (int a : ans.moves) {
        legal = legal && 0 <= a && a < 3;
        sum += a;
    }
    CHECK(legal);
    CHECK_EQ(sum, ans.score);
    CHECK_GE(ans.score, fb.score);
}

// ---------------------------------------------------------------- R1: State の破棄は次の呼び出しの冒頭

namespace {
struct LiveS {
    static inline int live = 0;
    int last;
    cd::Key code;
    ll score;
    LiveS(int l, cd::Key c, ll s) : last(l), code(c), score(s) { ++live; }
    LiveS(const LiveS& o) : last(o.last), code(o.code), score(o.score) { ++live; }
    LiveS& operator=(const LiveS&) = default;
    ~LiveS() { --live; }
};

// 3 手から選ぶ問題。報酬は (深さ, 直前の手, 手) で決まる。
struct LiveProb {
    int rw[6][3][3];
    ll brute(int depth, int t, int last, ll score) const {
        if (t == depth) return score;
        ll best = LLONG_MIN;
        for (int a = 0; a < 3; ++a) best = std::max(best, brute(depth, t + 1, a, score + rw[t][last][a]));
        return best;
    }
};
}  // namespace

// R1: search は戻るときに保存した State を破棄しない。次の同じインスタンス化の呼び出しの冒頭で破棄され、
// 最後の呼び出しの分は破棄されない。(generate / apply は同じオブジェクトで呼ぶ: それぞれが独自の型。)
TEST(states_destroyed_at_next_call_not_at_return) {
    Rng rng(9);
    LiveProb prob;
    for (auto& a : prob.rw)
        for (auto& b : a)
            for (int& c : b) c = rng.uniform(-9, 9);
    auto generate = [&](const LiveS& s, int d, auto emit) {
        for (int a = 0; a < 3; ++a) {
            ll score = s.score + prob.rw[d - 1][s.last][a];
            emit(a, s.code * 3 + a + 1, score, double(score));
        }
    };
    auto apply = [](LiveS& s, int a, cd::Key key, ll score) {
        s.last = a;
        s.code = key;
        s.score = score;
    };
    LiveS root(0, 0, 0);  // テストが持っている State はこれだけ
    CHECK_EQ(LiveS::live, 1);
    {
        const int depth = 6;
        cd::Answer<int, ll> fb{std::vector<int>(depth, 0), 0};
        ll s = 0;
        for (int t = 0, last = 0; t < depth; ++t) s += prob.rw[t][last][0], last = 0;
        fb.score = s;
        cd::Stats st;
        cd::Timer timer;
        auto ans = cd::search(root, timer, cd::Options{depth, 1, 1000, 1e12}, fb, generate, apply, st);
        CHECK_EQ(ans.score, std::max(prob.brute(depth, 0, 0, 0), fb.score));
        CHECK_GT(LiveS::live - 1, 1);  // 戻った後も保存した State が残っている
    }
    {
        const int depth = 1;
        cd::Answer<int, ll> fb{{0}, prob.rw[0][0][0]};
        cd::Stats st;
        cd::Timer timer;
        auto ans = cd::search(root, timer, cd::Options{depth, 1, 1000, 1e12}, fb, generate, apply, st);
        CHECK_EQ(ans.score, std::max(prob.brute(depth, 0, 0, 0), fb.score));
        CHECK_EQ(LiveS::live - 1, 1);  // 前回の State は冒頭で破棄され、今回の根だけが残る
    }
}

// release_memory(): search が残した State を今すぐ破棄する。2 回呼んでも安全で、その後の search も正しい。
// Tag ごとに別のラムダ型になるので、別のインスタンス化として 1 回の release_memory() でまとめて解放されることも確かめる。
namespace {
template<int Tag> auto live_generate(const LiveProb& prob) {
    return [&prob](const LiveS& s, int d, auto emit) {
        for (int a = 0; a < 3; ++a) {
            ll score = s.score + prob.rw[d - 1][s.last][a];
            emit(a, s.code * 3 + a + 1, score, double(score));
        }
    };
}
template<int Tag> auto live_apply() {
    return [](LiveS& s, int a, cd::Key key, ll score) {
        s.last = a;
        s.code = key;
        s.score = score;
    };
}
template<int Tag> cd::Answer<int, ll> live_search(const LiveS& root, const LiveProb& prob, int depth) {
    cd::Answer<int, ll> fb{std::vector<int>(depth, 0), 0};
    ll s = 0;
    for (int t = 0; t < depth; ++t) s += prob.rw[t][0][0];
    fb.score = s;
    cd::Stats st;
    cd::Timer timer;
    return cd::search(root, timer, cd::Options{depth, 1, 1000, 1e12}, fb, live_generate<Tag>(prob), live_apply<Tag>(), st);
}
}  // namespace

TEST(release_memory_destroys_retained_states) {
    Rng rng(21);
    LiveProb prob;
    for (auto& a : prob.rw)
        for (auto& b : a)
            for (int& c : b) c = rng.uniform(-9, 9);
    cd::release_memory();  // 前のテストが残した State を先に捨てる
    LiveS root(0, 0, 0);
    CHECK_EQ(LiveS::live, 1);
    cd::release_memory();  // 何も残っていなくても安全
    CHECK_EQ(LiveS::live, 1);
    const int depth = 6;
    ll fb_score = 0;  // live_search の初期解 (すべて手 0) の得点
    for (int t = 0; t < depth; ++t) fb_score += prob.rw[t][0][0];
    const ll expect = std::max(prob.brute(depth, 0, 0, 0), fb_score);
    auto ans = live_search<1>(root, prob, depth);
    CHECK_EQ(ans.score, expect);
    CHECK_GT(LiveS::live - 1, 1);  // 保存した State が残っている
    cd::release_memory();
    CHECK_EQ(LiveS::live - 1, 0);  // すべて破棄された
    cd::release_memory();          // 2 回目も安全
    CHECK_EQ(LiveS::live - 1, 0);
    // 解放後の search も正しい
    auto again = live_search<1>(root, prob, depth);
    CHECK_EQ(again.score, expect);
    CHECK_EQ(again.moves, ans.moves);
    CHECK_GT(LiveS::live - 1, 1);
    cd::release_memory();
    CHECK_EQ(LiveS::live - 1, 0);

    // 2 つの別のインスタンス化: 1 回の release_memory() で両方解放される。
    live_search<2>(root, prob, depth);
    live_search<3>(root, prob, depth - 1);
    const int both = LiveS::live - 1;
    CHECK_GT(both, 2);
    cd::release_memory();
    CHECK_EQ(LiveS::live - 1, 0);
}

// R1 (任意): 重い State (50x50 の vector<vector<int>>) で既定のノード上限・limit_ms = 300 →
// 解放時間のせいで期限を大きく越えない。時間計測 (AHC_TEST_TIMING=1) のときの release ビルドだけ。
TEST(heavy_state_returns_within_limit) {
    const char* timing = std::getenv("AHC_TEST_TIMING");
    if (kSlow || !timing || std::string(timing) != "1") return;
    struct HS {
        std::vector<std::vector<int>> grid;
        int t;
        cd::Key code;
        ll score;
    };
    HS root{std::vector<std::vector<int>>(50, std::vector<int>(50, 0)), 0, 0, 0};
    auto gen = [](const HS& s, int, auto emit) {
        for (int a = 0; a < 3; ++a) emit(a, s.code * 3 + a + 1, s.score + a, double(a));
    };
    auto app = [](HS& s, int a, cd::Key key, ll score) {
        s.grid[s.t % 50][a] += 1;
        ++s.t;
        s.code = key;
        s.score = score;
    };
    const int depth = 60;
    cd::Answer<int, ll> fb{std::vector<int>(depth, 0), 0};
    cd::Stats st;
    cd::Timer timer;
    const double limit = 300;
    auto ans = cd::search(root, timer, cd::Options{depth, 1, 100000, limit}, fb, gen, app, st);
    const double took = timer.ms();
    CHECK_MSG(took <= limit + 30, "returned after " << took << " ms (limit " << limit << ")");
    CHECK_EQ(ans.moves.size(), static_cast<std::size_t>(depth));
    CHECK_GT(st.expanded, 0u);
}

// ---------------------------------------------------------------- R2: 小数の優先度

// R2: 優先度 (Rank) の既定は double。search(...) と search<double>(...) は 0.1 / 0.9 の差で良い枝を選び 100 点になる。
// (search<long long>(...) は 0.1 / 0.9 を 0 に切り捨てて同順位になり、node_cap=4 では悪い枝を選ぶ。警告は出ない。ここでは主張しない。)
TEST(fractional_priorities_default_rank_is_double) {
    struct St {
        int node, t;
        ll score;
    };
    auto gen = [](const St& s, int, auto emit) {
        double base = s.score * 1.0;
        if (s.t == 0) {
            emit(0, cd::Key(1), 0LL, base + 0.1);  // A
            emit(1, cd::Key(2), 0LL, base + 0.9);  // B
        } else if (s.t == 1) {
            emit(0, cd::Key(s.node * 10), 0LL, base + 0.5);
        } else {
            emit(0, cd::Key(0), s.node == 20 ? 100LL : 1LL, 0.0);  // B の先だけが 100 点
        }
    };
    auto app = [](St& s, int, cd::Key key, ll sc) {
        s.node = int(key);
        s.t++;
        s.score = sc;
    };
    {
        cd::Timer timer;
        cd::Stats st;
        auto ans = cd::search(St{0, 0, 0}, timer, cd::Options{3, 1, 4, 1e9}, cd::Answer<int, ll>{{0, 0, 0}, 0}, gen, app, st);
        CHECK_EQ(ans.score, 100);
        CHECK((ans.moves == std::vector<int>{1, 0, 0}));
    }
    {
        cd::Timer timer;
        cd::Stats st;
        auto ans =
            cd::search<double>(St{0, 0, 0}, timer, cd::Options{3, 1, 4, 1e9}, cd::Answer<int, ll>{{0, 0, 0}, 0}, gen, app, st);
        CHECK_EQ(ans.score, 100);
        CHECK((ans.moves == std::vector<int>{1, 0, 0}));
    }
}

// ---------------------------------------------------------------- 展開の幅 (width)

// width = W なら、1 パスで各深さから展開するのはちょうど W 個 (W + 1 個ではない)。
// 3 分岐・深さ 3 の木の generate の呼び出し (引数 d は 1 始まり) を記録する。
// width 1 の最初のパスは 1,2,3、width 2 の最初のパスは 1,2,2,3,3。
TEST(width_is_expansions_per_depth_per_pass) {
    struct WS {
        cd::Key code;
        ll score;
    };
    auto run = [](int width) {
        std::vector<int> calls;
        auto gen = [&calls](const WS& s, int d, auto emit) {
            calls.push_back(d);
            for (int a = 0; a < 3; ++a) emit(a, s.code * 3 + a + 1, s.score + a, double(a));
        };
        auto app = [](WS& s, int, cd::Key key, ll score) {
            s.code = key;
            s.score = score;
        };
        cd::Timer timer;
        cd::Stats st;
        cd::Answer<int, ll> fb{std::vector<int>(3, 0), 0};
        cd::search(WS{0, 0}, timer, cd::Options{3, width, 10'000'000, 1e12}, fb, gen, app, st);
        CHECK_EQ(st.expanded, calls.size());
        return calls;
    };
    auto w1 = run(1);
    auto w2 = run(2);
    REQUIRE(w1.size() >= 3 && w2.size() >= 5);
    CHECK((std::vector<int>(w1.begin(), w1.begin() + 3) == std::vector<int>{1, 2, 3}));
    CHECK((std::vector<int>(w2.begin(), w2.begin() + 5) == std::vector<int>{1, 2, 2, 3, 3}));
}

// ---------------------------------------------------------------- 終了時の解放時間の見積もり

// 1 つの State が大きい (sizeof 256 KiB) とき、保存した盤面の総バイト数から終了時の解放時間を見込み、
// 残り時間が見込みを下回ったら探索を止める (見込み = 0.45 ms/MB、残り時間の半分まで)。
// 根の展開に 60 ms かかり、400 個の子 (= 約 100 MB, 見込み 45 ms) を作る → 残り 40 ms 弱 < 45 ms で、2 回目の展開の前に止まる。
// 見積もりが State の大きさを無視すると 2 回目を展開してしまう。
// コピーは小さな欄だけを書き、巨大な配列には触れない (メモリは実際には使わない)。
TEST(memory_estimate_stops_search_for_large_states) {
    struct BigS {
        char pad[256 * 1024];
        cd::Key code;
        ll score;
        BigS(cd::Key c, ll s) : code(c), score(s) {}
        BigS(const BigS& o) : code(o.code), score(o.score) {}
        BigS& operator=(const BigS& o) {
            code = o.code;
            score = o.score;
            return *this;
        }
    };
    auto gen = [](const BigS& s, int, auto emit) {
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        for (int a = 0; a < 400; ++a) emit(a, s.code * 400 + a + 1, s.score + a, double(a));
    };
    auto app = [](BigS& s, int, cd::Key key, ll score) {
        s.code = key;
        s.score = score;
    };
    const int depth = 5;
    cd::Answer<int, ll> fb{std::vector<int>(depth, 0), 0};
    cd::Stats st;
    cd::Timer timer;
    cd::search(BigS(0, 0), timer, cd::Options{depth, 1, 100000, timer.ms() + 100}, fb, gen, app, st);
    CHECK_EQ(st.expanded, 1u);
    CHECK_EQ(st.stored, 401);
}
