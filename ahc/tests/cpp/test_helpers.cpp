// ahc/templates/arg_index.hpp (ahc_choice), route_moves.hpp (ahc_route), contest_start.hpp (ahc_io) の単体テスト。
// R3: 3 つのヘッダを 2 回ずつ include してもコンパイルできる (include guard。#pragma once ではない)。
#include "arg_index.hpp"
#include "arg_index.hpp"
#include "route_moves.hpp"
#include "route_moves.hpp"
#include "contest_start.hpp"
#include "contest_start.hpp"
#include "sa.cpp"
#include "beam.cpp"
#include "chokudai.cpp"
#include "check.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>


namespace {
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
}  // namespace

// ---------------------------------------------------------------- include guards (R3)

// R3: 各ヘッダは include guard を持つ (2 回 include してここまでコンパイルできていること自体が検査)。
TEST(headers_have_include_guards) {
#if defined(AHC_ARG_INDEX_HPP) && defined(AHC_ROUTE_MOVES_HPP) && defined(AHC_CONTEST_START_HPP)
    CHECK(true);
#else
    CHECK_MSG(false, "include guard macro missing");
#endif
}

// ---------------------------------------------------------------- arg_index

using ahc_choice::argmax_index;
using ahc_choice::argmin_index;

// 同点は先の番号、固定ベクトルでの最小・最大。
TEST(arg_fixed_vectors) {
    const std::vector<int> v = {5, 3, 9, 3, 9};
    auto score = [&](int i) { return v[i]; };
    CHECK_EQ(argmin_index(5, score), 1);
    CHECK_EQ(argmax_index(5, score), 2);
    const std::vector<int> same = {4, 4, 4};
    auto s2 = [&](int i) { return same[i]; };
    CHECK_EQ(argmin_index(3, s2), 0);
    CHECK_EQ(argmax_index(3, s2), 0);
    CHECK_EQ(argmin_index(1, s2), 0);
    CHECK_EQ(argmax_index(1, s2), 0);
}

// allowed 述語: 許可された候補だけから選び、同点は許可された中で先の番号。
TEST(arg_allowed_predicate) {
    const std::vector<int> v = {5, 3, 9, 3, 9, 1};
    auto score = [&](int i) { return v[i]; };
    auto even = [](int i) { return i % 2 == 0; };
    CHECK_EQ(argmin_index(6, score, even), 0);  // 値 5, 9, 9
    CHECK_EQ(argmax_index(6, score, even), 2);  // 9 は 2 と 4、先の 2
    auto odd = [](int i) { return i % 2 == 1; };
    CHECK_EQ(argmin_index(6, score, odd), 5);  // 3, 3, 1
    CHECK_EQ(argmax_index(6, score, odd), 1);  // 3 と 3、先の 1
    auto only4 = [](int i) { return i == 4; };
    CHECK_EQ(argmin_index(6, score, only4), 4);
    CHECK_EQ(argmax_index(6, score, only4), 4);
}

// 合法な候補がない、count が 0 や負 → -1。評価は 1 回も呼ばれない。
TEST(arg_nothing_allowed_and_bad_count) {
    int calls = 0;
    auto score = [&](int) {
        ++calls;
        return 1;
    };
    auto none = [](int) { return false; };
    CHECK_EQ(argmin_index(5, score, none), -1);
    CHECK_EQ(argmax_index(5, score, none), -1);
    CHECK_EQ(calls, 0);
    CHECK_EQ(argmin_index(0, score), -1);
    CHECK_EQ(argmax_index(0, score), -1);
    CHECK_EQ(argmin_index(-3, score), -1);
    CHECK_EQ(argmax_index(-3, score), -1);
    CHECK_EQ(argmin_index(0, score, none), -1);
    CHECK_EQ(argmax_index(-3, score, none), -1);
    CHECK_EQ(calls, 0);
}

// 各合法候補の評価はちょうど 1 回、許可されていない候補では呼ばれない (allowed も候補ごとに 1 回で足りる)。
TEST(arg_score_called_once_per_allowed) {
    for (int mode = 0; mode < 2; ++mode) {
        const int n = 9;
        std::vector<int> calls(n, 0), asked(n, 0);
        auto score = [&](int i) {
            ++calls[i];
            return (i * 7) % 5;
        };
        auto allowed = [&](int i) {
            ++asked[i];
            return i % 3 != 1;
        };
        int r = mode == 0 ? argmin_index(n, score, allowed) : argmax_index(n, score, allowed);
        CHECK(r >= 0);
        for (int i = 0; i < n; ++i) {
            CHECK_MSG(calls[i] == (i % 3 != 1 ? 1 : 0), "mode " << mode << " i " << i << " calls " << calls[i]);
            CHECK_MSG(asked[i] == 1, "mode " << mode << " i " << i << " asked " << asked[i]);
        }
    }
    // allowed を省いた場合も全候補 1 回ずつ。
    std::vector<int> calls(6, 0);
    auto score = [&](int i) {
        ++calls[i];
        return -i;
    };
    CHECK_EQ(argmin_index(6, score), 5);
    for (int c : calls) CHECK_EQ(c, 1);
}

// 呼び出し可能な型: 左辺値ラムダ・右辺値ラムダ・std::function・mutable ラムダ・const ラムダ。
TEST(arg_callable_kinds) {
    const std::vector<int> v = {4, 1, 7, 1, 7};
    auto lv = [&](int i) { return v[i]; };
    CHECK_EQ(argmin_index(5, lv), 1);
    CHECK_EQ(argmax_index(5, lv), 2);
    CHECK_EQ(argmin_index(5, [&](int i) { return v[i]; }), 1);
    CHECK_EQ(argmax_index(5, [&](int i) { return v[i]; }), 2);
    const auto clv = [&](int i) { return v[i]; };
    CHECK_EQ(argmin_index(5, clv), 1);
    std::function<int(int)> fn = [&](int i) { return v[i]; };
    CHECK_EQ(argmin_index(5, fn), 1);
    CHECK_EQ(argmax_index(5, std::function<int(int)>(fn)), 2);
    std::function<bool(int)> ok = [](int i) { return i >= 2; };
    CHECK_EQ(argmin_index(5, fn, ok), 3);
    CHECK_EQ(argmax_index(5, fn, ok), 2);
    CHECK_EQ(argmin_index(5, lv, std::function<bool(int)>(ok)), 3);
    CHECK_EQ(argmax_index(5, [&](int i) { return v[i]; }, [](int i) { return i != 2; }), 4);
    int n = 0;
    auto counting = [&n, &v](int i) mutable {
        ++n;
        return v[i];
    };
    CHECK_EQ(argmin_index(5, counting), 1);
    CHECK_EQ(n, 5);
    // double 評価値。
    CHECK_EQ(argmin_index(3, [](int i) { return 0.5 * (3 - i); }), 2);
    CHECK_EQ(argmax_index(3, [](int i) { return 0.5 * (3 - i); }), 0);
}

// std::pair<int,int> の評価値は辞書順。
TEST(arg_pair_scores_lexicographic) {
    const std::vector<std::pair<int, int>> v = {{2, 5}, {1, 9}, {1, 3}, {2, 1}, {1, 3}};
    auto score = [&](int i) { return v[i]; };
    CHECK_EQ(argmin_index(5, score), 2);  // (1,3) が 2 と 4、先の 2
    CHECK_EQ(argmax_index(5, score), 0);  // (2,5)
    auto skip0 = [](int i) { return i != 0; };
    CHECK_EQ(argmax_index(5, score, skip0), 3);  // (2,1)
    CHECK_EQ(argmin_index(5, score, [](int i) { return i != 2; }), 4);
}

// ランダムなベクトルを素朴なループと比較 (同点が多い値域を使う)。
TEST(arg_random_vs_naive) {
    Rng rng(1);
    for (int iter = 0; iter < 1000; ++iter) {
        const int n = rng.uniform(0, 12);
        const int range = iter % 3 == 0 ? 2 : (iter % 3 == 1 ? 6 : 1000);
        std::vector<int> v(n);
        std::vector<char> ok(n);
        std::vector<std::pair<int, int>> pv(n);
        for (int i = 0; i < n; ++i) {
            v[i] = rng.uniform(-range, range);
            ok[i] = iter % 5 == 0 ? 1 : static_cast<char>(rng.uniform(0, 3) != 0);
            pv[i] = {rng.uniform(0, 2), rng.uniform(0, 2)};
        }
        int nmin = -1, nmax = -1, pmin = -1, pmax = -1;
        for (int i = 0; i < n; ++i) {
            if (!ok[i]) continue;
            if (nmin < 0 || v[i] < v[nmin]) nmin = i;
            if (nmax < 0 || v[i] > v[nmax]) nmax = i;
            if (pmin < 0 || pv[i] < pv[pmin]) pmin = i;
            if (pmax < 0 || pv[i] > pv[pmax]) pmax = i;
        }
        auto sc = [&](int i) { return v[i]; };
        auto psc = [&](int i) { return pv[i]; };
        auto al = [&](int i) { return ok[i] != 0; };
        CHECK_MSG(argmin_index(n, sc, al) == nmin, "iter " << iter);
        CHECK_MSG(argmax_index(n, sc, al) == nmax, "iter " << iter);
        CHECK_MSG(argmin_index(n, psc, al) == pmin, "iter " << iter);
        CHECK_MSG(argmax_index(n, psc, al) == pmax, "iter " << iter);
    }
}

// R4: NaN の扱い。最初に許可された候補が NaN ならそれが選ばれ (min も max も)、後の候補の NaN は選ばれない。
TEST(arg_nan_behaviour) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    // 先頭が NaN: 後ろにもっと良い値があっても NaN が残る。
    {
        const std::vector<double> v = {nan, 1.0, -5.0, 9.0};
        auto sc = [&](int i) { return v[i]; };
        CHECK_EQ(argmin_index(4, sc), 0);
        CHECK_EQ(argmax_index(4, sc), 0);
    }
    // 許可された最初の候補が NaN (index 0 は不許可)。
    {
        const std::vector<double> v = {-100.0, 100.0, nan, 1.0, 50.0};
        auto sc = [&](int i) { return v[i]; };
        auto al = [](int i) { return i >= 2; };
        CHECK_EQ(argmin_index(5, sc, al), 2);
        CHECK_EQ(argmax_index(5, sc, al), 2);
    }
    // 後の NaN は選ばれない。
    {
        const std::vector<double> v = {3.0, nan, 1.0, nan, 2.0, nan};
        auto sc = [&](int i) { return v[i]; };
        CHECK_EQ(argmin_index(6, sc), 2);
        CHECK_EQ(argmax_index(6, sc), 0);
    }
    // 先頭が NaN でない・NaN だけが後ろにある (最後の候補が NaN)。
    {
        const std::vector<double> v = {2.0, 7.0, nan};
        auto sc = [&](int i) { return v[i]; };
        CHECK_EQ(argmin_index(3, sc), 0);
        CHECK_EQ(argmax_index(3, sc), 1);
    }
    // 不許可の NaN は評価されもしない。
    {
        const std::vector<double> v = {nan, 4.0, 2.0};
        auto sc = [&](int i) { return v[i]; };
        auto al = [](int i) { return i != 0; };
        CHECK_EQ(argmin_index(3, sc, al), 2);
        CHECK_EQ(argmax_index(3, sc, al), 1);
    }
    // すべて NaN: 最初の許可された候補。
    {
        auto sc = [&](int) { return nan; };
        CHECK_EQ(argmin_index(4, sc), 0);
        CHECK_EQ(argmax_index(4, sc, [](int i) { return i >= 1; }), 1);
    }
}

// ---------------------------------------------------------------- route_moves

using ahc_route::best_ordered_insertion;
using ahc_route::Insertion;
using ahc_route::insert_pair;
using ahc_route::symmetric_distance;

namespace {
// p の gap i の後ろに P、gap j の後ろに Q を入れた経路 (i == j なら p[i], P, Q, p[i+1])。
std::vector<int> with_pair(const std::vector<int>& p, int i, int j, int P, int Q) {
    std::vector<int> r;
    for (int k = 0; k < static_cast<int>(p.size()); ++k) {
        r.push_back(p[k]);
        if (k == i) r.push_back(P);
        if (k == j) r.push_back(Q);
    }
    return r;
}

template <class Cost, class Dist>
Cost path_length(const std::vector<int>& p, Dist& dist) {
    Cost s{};
    for (std::size_t k = 0; k + 1 < p.size(); ++k) s += dist(p[k], p[k + 1]);
    return s;
}

// 全ての i <= j を試した最小の増分。
template <class Cost, class Dist>
Cost brute_min(const std::vector<int>& p, int P, int Q, Dist& dist) {
    const Cost base = path_length<Cost>(p, dist);
    bool first = true;
    Cost best{};
    const int n = static_cast<int>(p.size());
    for (int i = 0; i + 1 < n; ++i)
        for (int j = i; j + 1 < n; ++j) {
            Cost c = path_length<Cost>(with_pair(p, i, j, P, Q), dist) - base;
            if (first || c < best) best = c, first = false;
        }
    return best;
}

template <class Cost, class Dist>
void check_insertion(const std::vector<int>& p, int P, int Q, Dist& dist, const Insertion<Cost>& got, double eps,
                     const char* what, int iter) {
    const int n = static_cast<int>(p.size());
    const Cost want = brute_min<Cost>(p, P, Q, dist);
    CHECK_MSG(std::fabs(static_cast<double>(got.cost) - static_cast<double>(want)) <= eps,
              what << " iter " << iter << ": cost " << got.cost << " vs brute " << want);
    const bool gaps_ok = 0 <= got.pickup_gap && got.pickup_gap <= got.delivery_gap && got.delivery_gap <= n - 2;
    CHECK_MSG(gaps_ok, what << " iter " << iter << ": gaps " << got.pickup_gap << "," << got.delivery_gap);
    if (!gaps_ok) return;
    const Cost real = path_length<Cost>(with_pair(p, got.pickup_gap, got.delivery_gap, P, Q), dist) -
                      path_length<Cost>(p, dist);
    CHECK_MSG(std::fabs(static_cast<double>(real) - static_cast<double>(got.cost)) <= eps,
              what << " iter " << iter << ": gaps give " << real << " but cost says " << got.cost);
}

constexpr int kNodes = 10;
}  // namespace

// 非対称な int 距離 (行列は三角不等式を満たさなくてよい)。経路は同じ点を何度も通ってよい。
TEST(route_asymmetric_int_vs_brute) {
    Rng rng(2);
    for (int iter = 0; iter < 2500; ++iter) {
        const int range = iter % 2 == 0 ? 99 : 3;  // 小さい値域で同点を増やす
        int m[kNodes][kNodes];
        for (auto& row : m)
            for (int& x : row) x = rng.uniform(0, range);
        auto dist = [&](int a, int b) { return m[a][b]; };
        const int n = rng.uniform(2, 8);
        std::vector<int> p(n);
        for (int& x : p) x = rng.uniform(0, kNodes - 1);
        const int P = rng.uniform(0, kNodes - 1), Q = rng.uniform(0, kNodes - 1);
        check_insertion<int>(p, P, Q, dist, best_ordered_insertion(p, P, Q, dist), 0, "asym-int", iter);
    }
}

// 対称な int 距離。symmetric_distance を付けても付けなくても同じ費用になる。
TEST(route_symmetric_int_with_and_without_tag) {
    Rng rng(3);
    for (int iter = 0; iter < 2500; ++iter) {
        const int range = iter % 2 == 0 ? 99 : 3;
        int m[kNodes][kNodes];
        for (int a = 0; a < kNodes; ++a)
            for (int b = a; b < kNodes; ++b) m[a][b] = m[b][a] = rng.uniform(0, range);
        auto dist = [&](int a, int b) { return m[a][b]; };
        const int n = rng.uniform(2, 8);
        std::vector<int> p(n);
        for (int& x : p) x = rng.uniform(0, kNodes - 1);
        const int P = rng.uniform(0, kNodes - 1), Q = rng.uniform(0, kNodes - 1);
        auto tagged = best_ordered_insertion(p, P, Q, dist, symmetric_distance);
        auto plain = best_ordered_insertion(p, P, Q, dist);
        check_insertion<int>(p, P, Q, dist, tagged, 0, "sym-int-tagged", iter);
        check_insertion<int>(p, P, Q, dist, plain, 0, "sym-int-plain", iter);
        CHECK_MSG(tagged.cost == plain.cost, "iter " << iter << ": " << tagged.cost << " vs " << plain.cost);
    }
}

// double 距離 (非対称、対称+タグ)。誤差 1e-9 以内。
TEST(route_double_distances) {
    Rng rng(4);
    for (int iter = 0; iter < 2500; ++iter) {
        double m[kNodes][kNodes];
        const bool symmetric = iter % 2 == 1;
        for (int a = 0; a < kNodes; ++a)
            for (int b = 0; b < kNodes; ++b) {
                if (symmetric && b < a) m[a][b] = m[b][a];
                else m[a][b] = static_cast<double>(rng.next() % 100000) / 1000.0;
            }
        auto dist = [&](int a, int b) -> double { return m[a][b]; };
        const int n = rng.uniform(2, 8);
        std::vector<int> p(n);
        for (int& x : p) x = rng.uniform(0, kNodes - 1);
        const int P = rng.uniform(0, kNodes - 1), Q = rng.uniform(0, kNodes - 1);
        if (symmetric)
            check_insertion<double>(p, P, Q, dist, best_ordered_insertion(p, P, Q, dist, symmetric_distance), 1e-9,
                                    "sym-double", iter);
        check_insertion<double>(p, P, Q, dist, best_ordered_insertion(p, P, Q, dist), 1e-9, "double", iter);
    }
}

// 経路が 0 点・1 点なら挿入できない: 隙間は -1、費用は max のまま。
TEST(route_short_paths) {
    auto dist = [](int a, int b) { return a + b; };
    for (int size = 0; size <= 1; ++size) {
        std::vector<int> p(size, 3);
        auto r = best_ordered_insertion(p, 1, 2, dist);
        CHECK_EQ(r.pickup_gap, -1);
        CHECK_EQ(r.delivery_gap, -1);
        CHECK_EQ(r.cost, std::numeric_limits<int>::max());
        auto s = best_ordered_insertion(p, 1, 2, dist, symmetric_distance);
        CHECK_EQ(s.pickup_gap, -1);
        CHECK_EQ(s.delivery_gap, -1);
        CHECK_EQ(s.cost, std::numeric_limits<int>::max());
    }
    auto ddist = [](int a, int b) -> double { return a + b; };
    auto r = best_ordered_insertion(std::vector<int>{}, 1, 2, ddist);
    CHECK_EQ(r.pickup_gap, -1);
    CHECK_EQ(r.cost, std::numeric_limits<double>::max());
    // 2 点の経路の隙間は 0 だけ。
    auto two = best_ordered_insertion(std::vector<int>{0, 5}, 1, 2, dist);
    CHECK_EQ(two.pickup_gap, 0);
    CHECK_EQ(two.delivery_gap, 0);
}

// insert_pair: 同じ隙間なら [.., a, P, Q, b, ..]、別の隙間なら p[i] の後ろに P、p[j] の後ろに Q。
TEST(route_insert_pair_layout) {
    {
        std::vector<int> p = {1, 2, 3, 4};
        insert_pair(p, 8, 9, Insertion<int>{0, 1, 1});
        CHECK((p == std::vector<int>{1, 2, 8, 9, 3, 4}));
    }
    {
        std::vector<int> p = {1, 2, 3, 4};
        insert_pair(p, 8, 9, Insertion<int>{0, 0, 2});
        CHECK((p == std::vector<int>{1, 8, 2, 3, 9, 4}));
    }
    {
        std::vector<int> p = {1, 2, 3, 4};
        insert_pair(p, 8, 9, Insertion<int>{0, 0, 0});
        CHECK((p == std::vector<int>{1, 8, 9, 2, 3, 4}));
        std::vector<int> q = {1, 2, 3, 4};
        insert_pair(q, 8, 9, Insertion<int>{0, 2, 2});
        CHECK((q == std::vector<int>{1, 2, 3, 8, 9, 4}));
    }
    {
        std::vector<int> p = {1, 2};
        insert_pair(p, 8, 9, Insertion<int>{0, 0, 0});
        CHECK((p == std::vector<int>{1, 8, 9, 2}));
    }
    // 全ての (i, j) について with_pair と一致。
    for (int n = 2; n <= 6; ++n) {
        std::vector<int> base(n);
        for (int k = 0; k < n; ++k) base[k] = k * 10;
        for (int i = 0; i + 1 < n; ++i)
            for (int j = i; j + 1 < n; ++j) {
                std::vector<int> p = base;
                insert_pair(p, 71, 72, Insertion<int>{0, i, j});
                CHECK_MSG(p == with_pair(base, i, j, 71, 72), "n " << n << " i " << i << " j " << j);
            }
    }
}

// best_ordered_insertion の結果をそのまま insert_pair に渡すと、実際の経路長の増分が best.cost に一致する。
TEST(route_insert_pair_achieves_cost) {
    Rng rng(5);
    for (int iter = 0; iter < 1000; ++iter) {
        int m[kNodes][kNodes];
        for (auto& row : m)
            for (int& x : row) x = rng.uniform(0, 50);
        auto dist = [&](int a, int b) { return m[a][b]; };
        const int n = rng.uniform(2, 8);
        std::vector<int> p(n);
        for (int& x : p) x = rng.uniform(0, kNodes - 1);
        const int P = rng.uniform(0, kNodes - 1), Q = rng.uniform(0, kNodes - 1);
        auto best = best_ordered_insertion(p, P, Q, dist);
        std::vector<int> q = p;
        insert_pair(q, P, Q, best);
        CHECK_MSG(q == with_pair(p, best.pickup_gap, best.delivery_gap, P, Q), "iter " << iter);
        CHECK_MSG(path_length<int>(q, dist) - path_length<int>(p, dist) == best.cost, "iter " << iter);
        CHECK_EQ(q.size(), p.size() + 2);
    }
}

// 不正な隙間 (pickup_gap < 0、delivery < pickup、delivery_gap + 1 >= size) は std::out_of_range で、経路は変わらない。
TEST(route_insert_pair_invalid_gaps) {
    const std::vector<int> orig = {1, 2, 3, 4};
    struct Case { int pickup, delivery; };
    const Case bad[] = {{-1, 0}, {-1, -1}, {-1, 2}, {2, 1}, {1, 0}, {0, 3}, {3, 3}, {0, 4}, {2, 7}, {-5, -5}};
    for (const auto& c : bad) {
        std::vector<int> p = orig;
        CHECK_THROWS(insert_pair(p, 8, 9, Insertion<int>{0, c.pickup, c.delivery}), std::out_of_range);
        CHECK_MSG(p == orig, "path changed for " << c.pickup << "," << c.delivery);
    }
    // 境界: delivery_gap == size - 2 は有効。
    {
        std::vector<int> p = orig;
        CHECK_NOTHROW(insert_pair(p, 8, 9, Insertion<int>{0, 2, 2}));
        CHECK_EQ(p.size(), 6u);
    }
    // 空・1 点の経路と、best_ordered_insertion の失敗結果 (隙間 -1) をそのまま渡した場合。
    for (int size_i = 0; size_i <= 1; ++size_i) {
        volatile int opaque = size_i;  // g++ -O2 がループを展開して path[1] を偽陽性で警告するのを避ける
        std::vector<int> p(static_cast<std::size_t>(opaque), 5);
        const std::vector<int> before = p;
        auto none = best_ordered_insertion(p, 1, 2, [](int a, int b) { return a + b; });
        CHECK_THROWS(insert_pair(p, 1, 2, none), std::out_of_range);
        CHECK(p == before);
        CHECK_THROWS(insert_pair(p, 1, 2, Insertion<int>{0, 0, 0}), std::out_of_range);
        CHECK(p == before);
    }
}

// ---------------------------------------------------------------- contest_start

// contest_start<Timer>() は各探索器の Timer を返し、直後の ms() は [0, 1000)。
TEST(contest_start_returns_fresh_timers) {
    static_assert(std::is_same_v<decltype(ahc_io::contest_start<ahc_sa::Timer>()), ahc_sa::Timer>);
    static_assert(std::is_same_v<decltype(ahc_io::contest_start<ahc_beam::Timer>()), ahc_beam::Timer>);
    static_assert(std::is_same_v<decltype(ahc_io::contest_start<ahc_chokudai::Timer>()), ahc_chokudai::Timer>);
    auto a = ahc_io::contest_start<ahc_sa::Timer>();
    CHECK_GE(a.ms(), 0.0);
    CHECK_LT(a.ms(), 1000.0);
    auto b = ahc_io::contest_start<ahc_beam::Timer>();
    CHECK_GE(b.ms(), 0.0);
    CHECK_LT(b.ms(), 1000.0);
    auto c = ahc_io::contest_start<ahc_chokudai::Timer>();
    CHECK_GE(c.ms(), 0.0);
    CHECK_LT(c.ms(), 1000.0);
    // cin.tie が外れている (入出力の高速化の設定)。
    CHECK(std::cin.tie() == nullptr);
}
