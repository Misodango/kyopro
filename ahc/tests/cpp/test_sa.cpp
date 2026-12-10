// ahc/templates/sa.cpp (namespace ahc_sa) の単体テスト。
#include "sa.cpp"
#include "check.hpp"

#include <climits>
#include <cmath>
#include <stdexcept>
#include <thread>
#include <string>
#include <vector>

using namespace ahc_sa;

#if defined(_GLIBCXX_DEBUG) || defined(__SANITIZE_ADDRESS__)
inline constexpr bool kSlow = true;
#else
inline constexpr bool kSlow = false;
#endif

static void clear_env() {
    // 呼び出し側の環境に P_ が残っていても結果が変わらないようにする。
    unsetenv("P_TL");
    unsetenv("P_T0");
    unsetenv("P_T1");
    unsetenv("P_STEPS");
}

static Rng seeded(std::uint64_t k) {
    Rng r;
    r.x = (test_seed() + k) * 0x9E3779B97F4A7C15ULL | 1;
    for (int i = 0; i < 8; ++i) r.next();
    return r;
}

// ---------------------------------------------------------------- param / tuned

// param: P_<name> の解釈 (未設定/空/非数/後続文字/非有限 → fallback、前置空白・16進・指数は可)。
TEST(param_table) {
    {
        ScopedEnv e("P_XTEST", nullptr);
        CHECK_EQ(param("XTEST", 7.5), 7.5);
    }
    struct Case { const char* text; double expect; };
    const Case cases[] = {
        {"", 9}, {"abc", 9}, {"1.5", 1.5}, {" 2", 2}, {"2 ", 9}, {"0x10", 16}, {"1e3", 1000},
        {"inf", 9}, {"-inf", 9}, {"nan", 9}, {"-3", -3}, {"1e999", 9}, {"1.5x", 9},
    };
    for (const auto& c : cases) {
        ScopedEnv e("P_XTEST", c.text);
        double got = param("XTEST", 9);
        CHECK_MSG(got == c.expect, "text=\"" << c.text << "\" got " << got << " expect " << c.expect);
    }
}

// tuned: 既定値、P_TL/P_T0/P_T1 の上書き。
TEST(tuned_defaults_and_overrides) {
    clear_env();
    Config c = tuned(1900, 100, 1);
    CHECK_EQ(c.limit_ms, 1900.0);
    CHECK_EQ(c.hot, 100.0);
    CHECK_EQ(c.cold, 1.0);
    CHECK_EQ(c.poll, 256u);
    CHECK_EQ(c.steps, 0u);
    {
        ScopedEnv a("P_TL", "123"), b("P_T0", "7"), d("P_T1", "0.5");
        Config o = tuned(1900, 100, 1);
        CHECK_EQ(o.limit_ms, 123.0);
        CHECK_EQ(o.hot, 7.0);
        CHECK_EQ(o.cold, 0.5);
    }
    Config again = tuned(1900, 100, 1);
    CHECK_EQ(again.limit_ms, 1900.0);
}

// tuned: P_STEPS は 負/未設定 → 0、小数は切り捨て、巨大値は UINT_MAX に丸める。
TEST(tuned_steps) {
    clear_env();
    CHECK_EQ(tuned(1, 1, 1).steps, 0u);
    struct Case { const char* text; unsigned expect; };
    const Case cases[] = {{"0", 0}, {"100", 100}, {"-5", 0}, {"2.9", 2}, {"1e30", UINT_MAX},
                          {"4294967295", UINT_MAX}, {"abc", 0}, {"inf", 0}};
    for (const auto& c : cases) {
        ScopedEnv e("P_STEPS", c.text);
        unsigned got = tuned(1, 1, 1).steps;
        CHECK_MSG(got == c.expect, "P_STEPS=" << c.text << " got " << got);
    }
}

// tuned: poll=0 は 1 に直される。
TEST(tuned_poll_clamped) {
    clear_env();
    CHECK_EQ(tuned(1, 1, 1, 0).poll, 1u);
    CHECK_EQ(tuned(1, 1, 1, 7).poll, 7u);
}

// ---------------------------------------------------------------- Rng

// 既定構築の Rng は同じ列を出す。
TEST(rng_deterministic) {
    Rng a, b;
    for (int i = 0; i < 1000; ++i) CHECK_EQ(a.next(), b.next());
}

// index(n) は [0, n)、index(1) は常に 0。
TEST(rng_index_range) {
    Rng r = seeded(1);
    const int ns[] = {1, 2, 3, 7, 1000, 1 << 30, INT_MAX};
    for (int n : ns) {
        for (int i = 0; i < 100000; ++i) {
            int v = r.index(n);
            if (!(0 <= v && v < n)) {
                CHECK_MSG(false, "n=" << n << " v=" << v);
                break;
            }
            if (n == 1 && v != 0) CHECK_MSG(false, "index(1) = " << v);
        }
    }
}

// index(10) はほぼ一様 (各バケツ 20000 ± 5%)。
TEST(rng_index_uniform) {
    Rng r = seeded(2);
    int cnt[10] = {};
    for (int i = 0; i < 200000; ++i) ++cnt[r.index(10)];
    for (int b = 0; b < 10; ++b) CHECK_MSG(cnt[b] >= 19000 && cnt[b] <= 21000, "bucket " << b << " = " << cnt[b]);
}

// unit() は [0, 1)、平均は約 0.5。
TEST(rng_unit) {
    Rng r = seeded(3);
    double sum = 0;
    bool ok = true;
    const int n = 1000000;
    for (int i = 0; i < n; ++i) {
        double u = r.unit();
        ok = ok && 0.0 <= u && u < 1.0;
        sum += u;
    }
    CHECK(ok);
    CHECK_NEAR(sum / n, 0.5, 0.01);
}

// ---------------------------------------------------------------- accept

// gain >= 0 は必ず受理し、乱数を消費しない。
TEST(accept_nonnegative_gain) {
    Rng r = seeded(4);
    const double gains[] = {0.0, -0.0, 1.0, 1e300, std::numeric_limits<double>::infinity()};
    const double ts[] = {0.0, -1.0, 1.0, 100.0, std::nan("")};
    for (double g : gains)
        for (double t : ts) {
            auto before = r.x;
            CHECK_MSG(accept(g, t, r), "gain=" << g << " t=" << t);
            CHECK_EQ(r.x, before);
        }
}

// t <= 0 / t が NaN / gain が NaN なら悪化は受理しない。t が不正なら乱数も消費しない。
TEST(accept_bad_temperature) {
    Rng r = seeded(5);
    const double ts[] = {0.0, -0.0, -1.0, std::nan("")};
    for (double t : ts) {
        auto before = r.x;
        CHECK_MSG(!accept(-1.0, t, r), "t=" << t);
        CHECK_EQ(r.x, before);
    }
    // gain が NaN: 受理しない (乱数を使うかどうかは規定しない)。
    for (int i = 0; i < 100; ++i) CHECK(!accept(std::nan(""), 1.0, r));
    CHECK(!accept(std::nan(""), 0.0, r));
}

// gain < -37 t は受理確率 0 とみなし、乱数を消費しない。
TEST(accept_far_below) {
    Rng r = seeded(6);
    const double ts[] = {1e-3, 1.0, 100.0, 1e6};
    for (double t : ts) {
        auto before = r.x;
        for (int i = 0; i < 1000; ++i) CHECK(!accept(-37.0 * t * 1.0000001, t, r));
        CHECK(!accept(-1e300, t, r));
        CHECK(!accept(-std::numeric_limits<double>::infinity(), t, r));
        CHECK_EQ(r.x, before);
    }
}

namespace {
struct NaiveCmp {
    long long cases = 0, mismatch = 0, state_mismatch = 0;
    Rng a, b;
    void run(double gain, double t) {
        ++cases;
        bool got = accept(gain, t, a);
        bool want = (b.next() >> 11) * 0x1.0p-53 < std::exp(gain / t);
        if (got != want) ++mismatch;
        if (a.x != b.x) {
            ++state_mismatch;
            b.x = a.x; // 以降の比較が連鎖して数が膨らむのを防ぐ。
        }
    }
};
} // namespace

// 表を使った判定は「乱数 u < exp(gain / t)」と厳密に等価で、乱数の消費も 1 回。
TEST(accept_equivalent_to_naive) {
    NaiveCmp c;
    c.a = seeded(7);
    c.b = c.a;
    Rng gen = seeded(8);
    const int n = kSlow ? 400000 : 2000000;
    for (int i = 0; i < n; ++i) {
        double t = 1e-3 * std::pow(1e9, gen.unit());
        double x = gen.unit() * 37.0;
        double gain = -t * x;
        if (!(gain < 0)) continue; // x が 0 になった場合は gain >= 0 で乱数を使わない
        c.run(gain, t);
    }
    CHECK_MSG(c.mismatch == 0 && c.state_mismatch == 0,
              "mismatch " << c.mismatch << " / " << c.cases << ", rng state mismatch " << c.state_mismatch);
}

// 表の境界 log(i/256) の数 ulp 以内でも元の判定と一致する。
TEST(accept_equivalent_at_table_boundaries) {
    NaiveCmp c;
    c.a = seeded(9);
    c.b = c.a;
    Rng gen = seeded(10);
    const int n = kSlow ? 20000 : 100000;
    for (int it = 0; it < n; ++it) {
        int i = 1 + gen.index(255);
        double t = 1e-3 * std::pow(1e9, gen.unit());
        double gain = t * std::log(i / 256.0);
        int k = gen.index(9) - 4;
        for (int s = 0; s < std::abs(k); ++s)
            gain = std::nextafter(gain, k < 0 ? -std::numeric_limits<double>::infinity() : 0.0);
        if (!(gain < 0)) continue;
        c.run(gain, t);
    }
    CHECK_MSG(c.mismatch == 0 && c.state_mismatch == 0,
              "mismatch " << c.mismatch << " / " << c.cases << ", rng state mismatch " << c.state_mismatch);
}

// gain/t = -0.1, -1, -3 の受理率が exp(gain/t) に一致する (±0.003)。
TEST(accept_statistics) {
    Rng r = seeded(11);
    const double ratios[] = {-0.1, -1.0, -3.0};
    for (double ratio : ratios) {
        const int n = 1000000;
        int acc = 0;
        for (int i = 0; i < n; ++i) acc += accept(ratio * 2.5, 2.5, r);
        double rate = double(acc) / n;
        CHECK_MSG(std::fabs(rate - std::exp(ratio)) <= 0.003, "ratio " << ratio << " rate " << rate);
    }
}

// ---------------------------------------------------------------- anneal

namespace {
Config steps_cfg(double hot, double cold, unsigned poll, unsigned steps) { return Config{1e12, hot, cold, poll, steps}; }
} // namespace

// 期限をすぎていれば step を一度も呼ばない。
TEST(anneal_expired_limit) {
    Timer timer;
    int calls = 0;
    auto step = [&](double) { ++calls; };
    anneal(timer, Config{0.0, 10, 1, 1, 0}, step);
    anneal(timer, Config{-1.0, 10, 1, 1, 0}, step);
    anneal(timer, Config{-1.0, 10, 1, 1, 100}, step);
    Timer old;
    old.start -= std::chrono::seconds(1);
    anneal(old, Config{10.0, 10, 1, 1, 0}, step);
    anneal(old, Config{10.0, 10, 1, 256, 1000}, step);
    CHECK_EQ(calls, 0);
}

// steps > 0 のとき step はちょうど steps 回呼ばれる (poll が割り切れなくても、poll=0 でも)。
TEST(anneal_steps_call_counts) {
    Timer timer;
    struct Case { unsigned poll, steps; };
    const Case cases[] = {{256, 1000}, {7, 100}, {256, 10}, {0, 50}, {1, 1}, {3, 3}, {1000, 999}};
    for (const auto& c : cases) {
        int calls = 0;
        anneal(timer, steps_cfg(10, 1, c.poll, c.steps), [&](double) { ++calls; });
        CHECK_MSG(calls == int(c.steps), "poll " << c.poll << " steps " << c.steps << " calls " << calls);
    }
}

// 温度は log 空間で hot → cold に補間する。progress = i / N。
TEST(anneal_schedule_exponential) {
    Timer timer;
    const int N = 1000;
    std::vector<double> ts, ps;
    anneal(timer, steps_cfg(100, 1, 1, N), [&](double t, double p) { ts.push_back(t); ps.push_back(p); });
    REQUIRE(int(ts.size()) == N);
    CHECK_NEAR(ts[0], 100.0, 1e-9);
    for (int i = 0; i < N; ++i) {
        double want = std::exp(std::log(100.0) + (std::log(1.0) - std::log(100.0)) * i / N);
        CHECK_MSG(std::fabs(ts[i] - want) <= 1e-12 * want, "i=" << i << " t=" << ts[i] << " want " << want);
        // exp(log(100)) は 1 ulp ずれることがあるので上限は相対 1e-12 の余裕を持たせる。
        CHECK_MSG(ts[i] > 1.0 && ts[i] <= 100.0 * (1 + 1e-12), "i=" << i << " t=" << ts[i]);
        // progress = i/N (実装は i * (1.0/N) なので最後の 1 ulp 程度は許す)。
        CHECK_MSG(std::fabs(ps[i] - double(i) / N) <= 1e-15, "i=" << i << " p=" << ps[i]);
        CHECK(0.0 <= ps[i] && ps[i] < 1.0);
        if (i) {
            CHECK_MSG(ts[i] < ts[i - 1], "i=" << i);
            CHECK_MSG(ps[i] > ps[i - 1], "i=" << i);
        }
    }
    CHECK_EQ(ps[0], 0.0);
}

// t と progress は poll 回ごとにまとめて更新される。
TEST(anneal_poll_blocks) {
    Timer timer;
    std::vector<double> ts, ps;
    anneal(timer, steps_cfg(100, 1, 10, 100), [&](double t, double p) { ts.push_back(t); ps.push_back(p); });
    REQUIRE(ts.size() == 100u);
    for (int i = 0; i < 100; ++i) {
        int b = i / 10 * 10;
        CHECK(ts[i] == ts[b]);
        CHECK(ps[i] == ps[b]);
        if (i % 10 == 0 && i) {
            CHECK(ts[i] != ts[i - 1]);
            CHECK(ps[i] != ps[i - 1]);
        }
    }
}

// hot == cold なら温度は一定。hot < cold は昇温 (仕様として固定する)。
TEST(anneal_constant_and_reheating) {
    Timer timer;
    int calls = 0;
    bool all5 = true;
    anneal(timer, steps_cfg(5, 5, 1, 200), [&](double t) { ++calls; all5 = all5 && t == 5.0; });
    CHECK_EQ(calls, 200);
    CHECK(all5);
    std::vector<double> ts;
    anneal(timer, steps_cfg(1, 100, 1, 100), [&](double t) { ts.push_back(t); });
    REQUIRE(ts.size() == 100u);
    CHECK_NEAR(ts[0], 1.0, 1e-12);
    for (size_t i = 1; i < ts.size(); ++i) CHECK(ts[i] > ts[i - 1]);
    CHECK(ts.back() < 100.0);
}

// hot/cold が 0・負・NaN・inf のどれかなら温度は常に 0。
TEST(anneal_degenerate_temperature_is_zero) {
    Timer timer;
    const double inf = std::numeric_limits<double>::infinity();
    const double nan = std::nan("");
    const double pairs[][2] = {{0, 1}, {1, 0}, {0, 0}, {-1, 1}, {1, -1}, {nan, 1}, {1, nan}, {inf, 1}, {1, inf}, {-inf, 1}, {10, -0.0}};
    for (const auto& p : pairs) {
        int calls = 0;
        bool zero = true;
        anneal(timer, steps_cfg(p[0], p[1], 1, 50), [&](double t) { ++calls; zero = zero && t == 0.0; });
        CHECK_MSG(calls == 50 && zero, "hot=" << p[0] << " cold=" << p[1]);
    }
}

// step の型: (t)、(t, progress)、mutable ラムダ、auto 引数 1 つのジェネリックラムダ。
TEST(anneal_step_signatures) {
    Timer timer;
    int a = 0, b = 0, c = 0, d = 0;
    anneal(timer, steps_cfg(10, 1, 4, 20), [&](double) { ++a; });
    anneal(timer, steps_cfg(10, 1, 4, 20), [&](double, double) { ++b; });
    int state = 0;
    anneal(timer, steps_cfg(10, 1, 4, 20), [&, n = 0](double) mutable { ++n; state = n; ++c; });
    anneal(timer, steps_cfg(10, 1, 4, 20), [&](auto t) { static_assert(std::is_same_v<decltype(t), double>); ++d; });
    CHECK_EQ(a, 20);
    CHECK_EQ(b, 20);
    CHECK_EQ(c, 20);
    CHECK_EQ(d, 20);
    // anneal は step を値で受け取るので mutable ラムダの内部状態は呼び出し側から見えない。ただし中では進む。
    CHECK_EQ(state, 20);
}

// 時間モード: 期限で戻り、step は 1 回以上呼ばれ、progress は [0, 1)。
TEST(anneal_time_mode) {
    Timer timer;
    double limit = timer.ms() + 30;
    long long calls = 0;
    bool prog_ok = true, temp_ok = true;
    anneal(timer, Config{limit, 100, 1, 16, 0}, [&](double t, double p) {
        ++calls;
        prog_ok = prog_ok && 0.0 <= p && p < 1.0;
        temp_ok = temp_ok && t > 0.99 && t <= 100.0;
    });
    CHECK_LE(timer.ms(), limit + 1000);
    CHECK_GE(timer.ms(), limit);
    CHECK_GE(calls, 1);
    CHECK(prog_ok);
    CHECK(temp_ok);
}

// step の例外は anneal から外へ伝わる。
TEST(anneal_exception_propagates) {
    Timer timer;
    int calls = 0;
    CHECK_THROWS(anneal(timer, steps_cfg(10, 1, 1, 100), [&](double) { if (++calls == 5) throw std::runtime_error("x"); }),
                 std::runtime_error);
    CHECK_EQ(calls, 5);
}

// ---------------------------------------------------------------- search_forward / search_reversible

namespace {
constexpr int kN = 20;

template <class S>
struct ToyMove {
    int i;
    int d;
    S delta;
};

template <class S>
struct ToyA {
    std::vector<int> x, target;
    S score{};
    long long proposals = 0;  // 非 null の propose の数
    bool decreased = false;
    S max_after_apply{};
    explicit ToyA(Rng& g) : x(kN, 0), target(kN) {
        for (auto& v : target) v = g.index(11) - 5;
        score = full();
        max_after_apply = score;
    }
    S full() const {
        S s = 0;
        for (int i = 0; i < kN; ++i) s -= std::abs(x[i] - target[i]);
        return s;
    }
    std::vector<int> answer() const { return x; }
    std::optional<ToyMove<S>> propose(Rng& rng) {
        if (rng.index(10) == 0) return std::nullopt;
        ++proposals;
        int i = rng.index(kN);
        int d = rng.index(2) ? 1 : -1;
        S delta = S(std::abs(x[i] - target[i]) - std::abs(x[i] + d - target[i]));
        return ToyMove<S>{i, d, delta};
    }
    void apply(const ToyMove<S>& m) {
        x[m.i] += m.d;
        score += m.delta;
        if (m.delta < 0) decreased = true;
        max_after_apply = std::max(max_after_apply, score);
    }
};

template <class S>
struct ToyAHook : ToyA<S> {
    using ToyA<S>::ToyA;
    long long bests = 0;
    void on_best(const ToyMove<S>&) { ++bests; }
};

template <class S>
S recompute(const std::vector<int>& x, const std::vector<int>& target) {
    S s = 0;
    for (int i = 0; i < kN; ++i) s -= std::abs(x[i] - target[i]);
    return s;
}

Stats garbage_stats() {
    Stats s;
    s.attempts = 111; s.scored = 222; s.accepted = 333; s.improvements = 444;
    s.initial_score = 555; s.best_score = 666;
    return s;
}
} // namespace

// 山登り (hot=cold=0): 試行数・採点数の統計、単調性、最適解への到達。
TEST(search_forward_hill_climb) {
    Timer timer;
    Rng g = seeded(20), rng = seeded(21);
    ToyA<long long> st(g);
    long long init = st.score;
    Stats stats = garbage_stats();
    auto ans = search_forward(st, timer, steps_cfg(0, 0, 256, 20000), rng, stats);
    CHECK_EQ(stats.attempts, 20000u);
    CHECK_EQ(static_cast<long long>(stats.scored), st.proposals);
    CHECK_LE(stats.accepted, stats.scored);
    CHECK_LE(stats.improvements, stats.accepted);
    CHECK_EQ(stats.initial_score, (long double)init);
    CHECK_EQ(stats.best_score, (long double)recompute<long long>(ans, st.target));
    CHECK_EQ(recompute<long long>(ans, st.target), 0LL);
    CHECK(!st.decreased);
    CHECK_EQ(st.score, 0LL);
    CHECK_GT(stats.improvements, 0u);
}

// 焼きなまし: 返る解は「採用後の状態の中の最大点」。最終状態は悪くてもよい。
TEST(search_forward_returns_best_seen) {
    for (int trial = 0; trial < 5; ++trial) {
        Timer timer;
        Rng g = seeded(30 + trial), rng = seeded(40 + trial);
        ToyA<long long> st(g);
        Stats stats = garbage_stats();
        auto ans = search_forward(st, timer, steps_cfg(3, 0.1, 256, 20000), rng, stats);
        long long re = recompute<long long>(ans, st.target);
        CHECK_MSG((long double)re == stats.best_score, "trial " << trial << " re " << re << " best " << stats.best_score);
        CHECK_MSG(re == st.max_after_apply, "trial " << trial << " re " << re << " max " << st.max_after_apply);
        CHECK_LE(st.score, re);
        CHECK_EQ(stats.attempts, 20000u);
        CHECK_EQ(static_cast<long long>(stats.scored), st.proposals);
    }
}

// on_best は improvements 回ちょうど呼ばれ、持たない State もコンパイルできる。
TEST(search_forward_on_best_hook) {
    Timer timer;
    Rng g = seeded(50), rng = seeded(51);
    ToyAHook<long long> st(g);
    Stats stats;
    search_forward(st, timer, steps_cfg(3, 0.1, 256, 10000), rng, stats);
    CHECK_EQ(static_cast<std::uint64_t>(st.bests), stats.improvements);
    CHECK_GT(stats.improvements, 0u);
    // フックなし
    Rng g2 = seeded(50), rng2 = seeded(51);
    ToyA<long long> st2(g2);
    Stats stats2;
    search_forward(st2, timer, steps_cfg(3, 0.1, 256, 10000), rng2, stats2);
    CHECK_EQ(stats2.improvements, stats.improvements);
}

// 同点 (score == best_score) は改善ではない: improvements / best_score / on_best / answer() は据え置き。
namespace {
struct TieMove { long long delta; };
struct TieFwd {
    long long score = 5, moves = 0, bests = 0;
    long long answer() const { return moves; }
    std::optional<TieMove> propose(Rng&) { return TieMove{0}; }
    void apply(const TieMove& m) { ++moves; score += m.delta; }
    void on_best(const TieMove&) { ++bests; }
};
struct TieRev {
    long long score = 5, moves = 0, bests = 0;
    long long answer() const { return moves; }
    std::optional<TieMove> trial(Rng&) { return TieMove{0}; }
    void commit(const TieMove& m) { ++moves; score += m.delta; }
    void undo(const TieMove&) {}
    void on_best(const TieMove&) { ++bests; }
};
}  // namespace

TEST(search_ties_are_not_improvements) {
    Timer timer;
    {
        Rng rng = seeded(60);
        TieFwd st;
        Stats stats;
        long long ans = search_forward(st, timer, steps_cfg(0, 0, 256, 200), rng, stats);
        CHECK_EQ(stats.accepted, 200u);
        CHECK_EQ(st.moves, 200LL);
        CHECK_EQ(stats.improvements, 0u);
        CHECK_EQ(st.bests, 0LL);
        CHECK_EQ(ans, 0LL);
        CHECK(stats.best_score == 5);
    }
    {
        Rng rng = seeded(61);
        TieRev st;
        Stats stats;
        long long ans = search_reversible(st, timer, steps_cfg(0, 0, 256, 200), rng, stats);
        CHECK_EQ(stats.accepted, 200u);
        CHECK_EQ(stats.improvements, 0u);
        CHECK_EQ(st.bests, 0LL);
        CHECK_EQ(ans, 0LL);
        CHECK(stats.best_score == 5);
    }
}

// score / delta が double でも動く。
TEST(search_forward_double_score) {
    Timer timer;
    Rng g = seeded(60), rng = seeded(61);
    ToyA<double> st(g);
    Stats stats;
    auto ans = search_forward(st, timer, steps_cfg(0, 0, 256, 20000), rng, stats);
    CHECK_EQ(recompute<double>(ans, st.target), 0.0);
    CHECK_EQ(stats.best_score, (long double)0);
    CHECK_EQ(stats.attempts, 20000u);
    CHECK(!st.decreased);
}

// search は呼ぶたびに stats を初期化する (汚れた値や前回の値は残らない)。
TEST(search_resets_stats) {
    Timer timer;
    Rng g = seeded(70), rng = seeded(71);
    ToyA<long long> st(g);
    Stats stats = garbage_stats();
    search_forward(st, timer, steps_cfg(0, 0, 256, 100), rng, stats);
    CHECK_EQ(stats.attempts, 100u);
    search_forward(st, timer, steps_cfg(0, 0, 256, 50), rng, stats);
    CHECK_EQ(stats.attempts, 50u);
    // 期限切れ: 1 回も回らなくても stats は初期化され、初期解がそのまま返る。
    Stats s2 = garbage_stats();
    auto before = st.x;
    auto ans = search_forward(st, timer, Config{-1.0, 0, 0, 1, 0}, rng, s2);
    CHECK_EQ(s2.attempts, 0u);
    CHECK_EQ(s2.scored, 0u);
    CHECK_EQ(s2.accepted, 0u);
    CHECK_EQ(s2.improvements, 0u);
    CHECK_EQ(s2.initial_score, (long double)st.score);
    CHECK_EQ(s2.best_score, s2.initial_score);
    CHECK(ans == before);
}

namespace {
struct ToyB {
    std::vector<int> x, target;
    long long score = 0;
    long long commits = 0, undos = 0, proposals = 0;
    struct Move { int i, d; long long delta; };
    explicit ToyB(Rng& g) : x(kN, 0), target(kN) {
        for (auto& v : target) v = g.index(11) - 5;
        score = recompute<long long>(x, target);
    }
    std::vector<int> answer() const { return x; }
    std::optional<Move> trial(Rng& rng) {
        if (rng.index(10) == 0) return std::nullopt; // 状態は変えていない
        ++proposals;
        int i = rng.index(kN);
        int d = rng.index(2) ? 1 : -1;
        long long before = std::abs(x[i] - target[i]);
        x[i] += d;
        long long delta = before - std::abs(x[i] - target[i]);
        return Move{i, d, delta};
    }
    void commit(const Move& m) { score += m.delta; ++commits; }
    void undo(const Move& m) { x[m.i] -= m.d; ++undos; }
};
} // namespace

// search_reversible: 受理 → commit、棄却 → undo。状態の点数は全再計算と一致。
TEST(search_reversible_counts_and_consistency) {
    for (int trial = 0; trial < 3; ++trial) {
        Timer timer;
        Rng g = seeded(80 + trial), rng = seeded(90 + trial);
        ToyB st(g);
        Stats stats = garbage_stats();
        Config cfg = trial == 0 ? steps_cfg(0, 0, 256, 20000) : steps_cfg(3, 0.1, 64, 20000);
        auto ans = search_reversible(st, timer, cfg, rng, stats);
        CHECK_EQ(stats.attempts, 20000u);
        CHECK_EQ(static_cast<long long>(stats.scored), st.proposals);
        CHECK_EQ(static_cast<std::uint64_t>(st.commits), stats.accepted);
        CHECK_EQ(static_cast<std::uint64_t>(st.undos), stats.scored - stats.accepted);
        CHECK_EQ(st.score, recompute<long long>(st.x, st.target));
        CHECK_EQ(stats.best_score, (long double)recompute<long long>(ans, st.target));
        CHECK_LE(stats.improvements, stats.accepted);
        if (trial == 0) CHECK_EQ(recompute<long long>(ans, st.target), 0LL);
    }
}

// ---------------------------------------------------------------- optional parts

// weighted_index: 全 0 は N、重み 0 は選ばれない、頻度は重みに比例。
TEST(weighted_index_behaviour) {
    Rng r = seeded(100);
    CHECK_EQ(weighted_index(r, std::array<unsigned, 3>{0, 0, 0}), size_t(3));
    for (int i = 0; i < 100000; ++i) {
        size_t k = weighted_index(r, std::array<unsigned, 4>{0, 5, 0, 1});
        if (k != 1 && k != 3) {
            CHECK_MSG(false, "got " << k);
            break;
        }
    }
    const int n = 200000;
    int cnt[3] = {};
    for (int i = 0; i < n; ++i) ++cnt[weighted_index(r, std::array<unsigned, 3>{6, 3, 1})];
    CHECK_NEAR(cnt[0] / double(n), 0.6, 0.015);
    CHECK_NEAR(cnt[1] / double(n), 0.3, 0.015);
    CHECK_NEAR(cnt[2] / double(n), 0.1, 0.015);
}

// weighted_index: 重みの合計が 32 bit を超えても (2^32 ちょうどでも) 分布が歪まず、N を返さない。
TEST(weighted_index_large_weights) {
    Rng r = seeded(101);
    const int n = 20000;
    int cnt[3] = {};
    for (int i = 0; i < n; ++i) ++cnt[weighted_index(r, std::array<unsigned, 2>{3000000000u, 3000000000u})];
    CHECK_EQ(cnt[2], 0);
    CHECK_NEAR(cnt[0] / double(n), 0.5, 0.03);
    int cnt2[3] = {};
    for (int i = 0; i < n; ++i) ++cnt2[weighted_index(r, std::array<unsigned, 2>{0x80000000u, 0x80000000u})];
    CHECK_EQ(cnt2[2], 0);
    CHECK_NEAR(cnt2[0] / double(n), 0.5, 0.03);
}

// anneal: steps を指定しても時計の期限は守る (steps が巨大でも期限で止まる)。
TEST(anneal_steps_still_honours_deadline) {
    struct Runaway {};
    Timer timer;
    Config cfg{timer.ms() + 30, 10, 1, 1, UINT_MAX};
    long long calls = 0;
    bool ran_away = false;
    try {
        anneal(timer, cfg, [&](double) {
            // 期限を無視する実装が暴走しても、テストが終わるように 2000 回で打ち切る。
            if (++calls >= 2000) throw Runaway{};
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        });
    } catch (const Runaway&) { ran_away = true; }
    CHECK(!ran_away);
    CHECK_GT(calls, 0LL);
    CHECK_LT(calls, 2000LL);
    CHECK_GE(timer.ms(), cfg.limit_ms);
}

// temperature_for_loss(loss, p): exp(-loss / T) == p。
TEST(temperature_for_loss_inverse) {
    double T = temperature_for_loss(100, 0.3);
    CHECK_GT(T, 0.0);
    CHECK_NEAR(std::exp(-100 / T) / 0.3, 1.0, 1e-12);
    double T2 = temperature_for_loss(0.5, 0.9);
    CHECK_NEAR(std::exp(-0.5 / T2) / 0.9, 1.0, 1e-12);
}

// UndoLog: 同じセルへの複数回の set、複数セル、commit 後 undo、履歴が空になること。
TEST(undolog_behaviour) {
    UndoLog<int> log;
    int a = 1, b = 2, c = 3;
    log.set(a, 10);
    log.set(a, 20);
    CHECK_EQ(a, 20);
    log.undo();
    CHECK_EQ(a, 1);
    CHECK(log.history.empty());

    log.set(a, 11);
    log.set(b, 22);
    log.set(c, 33);
    log.set(b, 222);
    log.undo();
    CHECK_EQ(a, 1);
    CHECK_EQ(b, 2);
    CHECK_EQ(c, 3);
    CHECK(log.history.empty());

    log.set(a, 5);
    log.set(b, 6);
    log.commit();
    CHECK(log.history.empty());
    log.undo();
    CHECK_EQ(a, 5);
    CHECK_EQ(b, 6);
    CHECK(log.history.empty());
}
