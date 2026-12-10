// ahc/templates/beam.cpp (namespace ahc_beam) の単体テスト。
//
// 中心は「合成問題 + 素朴な参照実装」との照合 (random_*)。盤面は { key, depth }、候補の hash がそのまま
// 次の盤面の key なので hash が同じなら盤面も同じ (dedup の前提と同じ)。generate は (key, turn) だけから
// splitmix64 で決まる。参照実装は「各層で候補を rank 降順に安定ソートして、hash ごとに先頭だけ取り width 個まで」
// と素朴に書いてある。選択の境界で rank が厳密に同点 (別 hash) の場合は std::nth_element の順序に依存するので
// そのケースはスキップする (スキップ数は数えて、多すぎたら失敗)。
#include "beam.cpp"
#include "check.hpp"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace ahc_beam;
using namespace std::chrono_literals;

#if defined(__SANITIZE_ADDRESS__)
#define BT_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define BT_ASAN 1
#endif
#endif

#if defined(_GLIBCXX_DEBUG) || defined(BT_ASAN)
inline constexpr bool kSlow = true;
#else
inline constexpr bool kSlow = false;
#endif
inline constexpr int kCases = kSlow ? 40 : 400;

// ---------------------------------------------------------------- 合成問題

inline Hash fin(Hash z) {
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}
inline Hash sm(Hash x) { return fin(x + 0x9E3779B97F4A7C15ULL); }
inline Hash mix3(Hash a, Hash b, Hash c) { return sm(sm(sm(a) ^ b) ^ c); }

struct Gen {  // テスト用の簡単な乱数 (ahc_beam::Rng とは独立)
    Hash x;
    explicit Gen(Hash seed) : x(seed) {}
    Hash next() { return fin(x += 0x9E3779B97F4A7C15ULL); }
    int below(int n) { return static_cast<int>(next() % static_cast<Hash>(n)); }
};

struct St { Hash key = 0; int depth = 0; };
struct Mv {
    Hash hash = 0;
    double rank = 0;
    Hash parent = 0;
    bool operator==(const Mv&) const = default;
};
using HR = std::pair<Hash, double>;  // (hash, rank)

struct Prob {
    int M = 4;          // 1 親あたり最大 M 個
    int lo = 0;         // 最小個数 (0 なら 0 個の親もある)
    Hash H = 0;         // hash = mix % H。0 なら 64bit そのまま (0 と UINT64_MAX も時々出す)
    int res = 0;        // 0 なら rank は 53bit の小数。正なら 0..res-1 の整数 (同点が多い)
    int dead_turn = 0;  // この手番では誰も候補を出さない (0 なら無し)
};

template <class Emit>
inline void gen(const Prob& P, const St& s, int turn, Emit&& emit) {
    int m = P.lo + static_cast<int>(mix3(s.key, static_cast<Hash>(turn), 0x1111) % static_cast<Hash>(P.M - P.lo + 1));
    if (turn == P.dead_turn) m = 0;
    for (int j = 0; j < m; ++j) {
        Hash h = mix3(s.key, static_cast<Hash>(turn), static_cast<Hash>(2 * j + 1));
        Hash r = mix3(s.key, static_cast<Hash>(turn), static_cast<Hash>(2 * j + 2));
        Hash hash = P.H ? h % P.H : h;
        if (!P.H && (h >> 58) == 0) hash = (h & 1) ? ~Hash{0} : Hash{0};
        double rank = P.res ? static_cast<double>(r % static_cast<Hash>(P.res)) : static_cast<double>(r >> 11) * 0x1p-53;
        emit(rank, hash, Mv{hash, rank, s.key});
    }
}

struct Applied { int turn; Hash parent, hash; double rank; };
struct Trial {
    Result<Mv, double> res;
    std::vector<Applied> applied;
    std::uint64_t calls = 0, emitted = 0;
    int bad_depth = 0;
};
struct Hooks {
    std::function<void(int turn, Hash key)> on_generate;
    std::function<void(int turn)> on_apply;
};

template <class... Rest>
inline Trial run_trial(const Prob& P, Options opt, Hash root, const Hooks& hooks, Rest&&... rest) {
    Trial t;
    auto generate = [&](St const& s, int turn, int, auto&& emit) {
        ++t.calls;
        if (hooks.on_generate) hooks.on_generate(turn, s.key);
        gen(P, s, turn, [&](double rank, Hash h, Mv m) {
            ++t.emitted;
            emit(rank, h, m);
        });
    };
    auto apply = [&](St& s, int turn, auto const& c) {
        if (hooks.on_apply) hooks.on_apply(turn);
        if (s.depth != turn - 1) ++t.bad_depth;
        t.applied.push_back({turn, s.key, c.hash, c.rank});
        s.key = c.hash;
        s.depth = turn;
    };
    t.res = search<Mv, double>(St{root, 0}, opt, generate, apply, std::forward<Rest>(rest)...);
    return t;
}
inline const Hooks kNoHooks;

inline Options make_opt(int width, int shortlist, int depth) {
    Options o;
    o.width = width;
    o.shortlist = shortlist;
    o.depth = depth;
    o.deadline = Clock::time_point::max();
    return o;
}

// ---------------------------------------------------------------- 参照実装

enum class Mode { Unique, All, Endpoint };
struct Ref {
    std::vector<std::vector<HR>> layers;  // 各手番で採用された (hash, rank)
    bool skip = false;                    // 境界で厳密な同点があって結果が一意でない
};

inline Ref reference(const Prob& P, int width, int depth, Hash root, Mode mode, int K = 1, std::size_t E = 1) {
    Ref out;
    std::vector<Hash> layer{root};
    const std::size_t w = static_cast<std::size_t>(width);
    for (int turn = 1; turn <= depth; ++turn) {
        std::vector<HR> cand;
        for (Hash key : layer) gen(P, St{key, 0}, turn, [&](double r, Hash h, Mv) { cand.emplace_back(h, r); });
        if (cand.empty()) break;
        std::stable_sort(cand.begin(), cand.end(), [](const HR& a, const HR& b) { return a.second > b.second; });
        std::vector<HR> kept;
        if (mode == Mode::Unique) {
            std::unordered_set<Hash> seen;
            std::size_t i = 0;
            for (; i < cand.size() && kept.size() < w; ++i)
                if (seen.insert(cand[i].first).second) kept.push_back(cand[i]);
            for (; i < cand.size(); ++i)
                if (!seen.count(cand[i].first)) {
                    if (cand[i].second == kept.back().second) out.skip = true;
                    break;
                }
        } else if (mode == Mode::All) {
            const std::size_t n = std::min(w, cand.size());
            kept.assign(cand.begin(), cand.begin() + n);
            if (cand.size() > w && cand[w - 1].second == cand[w].second)
                for (const auto& c : cand)
                    if (c.second == cand[w].second && c.first != cand[w].first) out.skip = true;
        } else {
            std::map<std::size_t, std::vector<Hash>> bucket;
            for (const auto& c : cand) {
                if (kept.size() == w) break;
                auto& b = bucket[static_cast<std::size_t>(c.first % E)];
                if (static_cast<int>(b.size()) >= K || std::find(b.begin(), b.end(), c.first) != b.end()) continue;
                b.push_back(c.first);
                kept.push_back(c);
            }
            for (std::size_t i = 0; i + 1 < cand.size(); ++i)
                if (cand[i].second == cand[i + 1].second && cand[i].first != cand[i + 1].first) out.skip = true;
        }
        if (out.skip) return out;
        layer.clear();
        for (const auto& c : kept) layer.push_back(c.first);
        out.layers.push_back(std::move(kept));
    }
    return out;
}

// path が root から (P の generate が実際に出す手で) 繋がっているか確認し、最後の盤面の key を返す。
inline Hash check_path(const Prob& P, Hash root, const std::vector<Mv>& path, const std::string& tag) {
    Hash key = root;
    for (std::size_t i = 0; i < path.size(); ++i) {
        CHECK_MSG(path[i].parent == key, tag << ": action " << i << " parent " << path[i].parent << " expect " << key);
        bool found = false;
        gen(P, St{key, 0}, static_cast<int>(i) + 1, [&](double, Hash, Mv m) { if (m == path[i]) found = true; });
        CHECK_MSG(found, tag << ": action " << i << " was not emitted by generate");
        key = path[i].hash;
    }
    return key;
}

inline void verify(const Prob& P, const Trial& t, const Ref& ref, int depth, Hash root, const std::string& tag) {
    const auto& r = t.res;
    const std::size_t reached = ref.layers.size();
    CHECK_MSG(r.depth_reached == static_cast<int>(reached), tag << ": depth_reached " << r.depth_reached << " expect " << reached);
    CHECK_MSG(r.complete == (static_cast<int>(reached) == depth), tag << ": complete " << r.complete);
    CHECK_MSG(!r.timed_out, tag << ": timed_out");
    CHECK_MSG(t.bad_depth == 0, tag << ": apply received a state with a wrong depth");
    std::vector<std::vector<HR>> got(static_cast<std::size_t>(std::max(depth, 0)));
    std::vector<std::set<Hash>> parents(got.size());
    for (const auto& a : t.applied) {
        if (a.turn < 1 || a.turn > depth) {
            CHECK_MSG(false, tag << ": apply called with turn " << a.turn);
            continue;
        }
        got[a.turn - 1].emplace_back(a.hash, a.rank);
        parents[a.turn - 1].insert(a.parent);
    }
    std::set<Hash> prev{root};
    std::size_t total = 0;
    for (std::size_t k = 0; k < got.size(); ++k) {
        std::vector<HR> expect = k < reached ? ref.layers[k] : std::vector<HR>{};
        std::sort(got[k].begin(), got[k].end());
        std::sort(expect.begin(), expect.end());
        CHECK_MSG(got[k] == expect, tag << ": turn " << k + 1 << " applied " << got[k].size() << " expect " << expect.size());
        for (Hash p : parents[k]) CHECK_MSG(prev.count(p), tag << ": turn " << k + 1 << " applied to a board not in the previous layer");
        prev.clear();
        for (const auto& e : expect) prev.insert(e.first);
        total += got[k].size();
    }
    CHECK_MSG(r.history.size() == total, tag << ": history " << r.history.size() << " vs applied " << total);
    CHECK_MSG(r.stats.parents == t.calls, tag << ": stats.parents " << r.stats.parents << " vs calls " << t.calls);
    CHECK_MSG(r.stats.candidates == t.emitted, tag << ": stats.candidates " << r.stats.candidates << " vs emitted " << t.emitted);
    CHECK_MSG(r.stats.copied == total, tag << ": stats.copied " << r.stats.copied << " vs applied " << total);
    if (reached == 0) {
        CHECK_MSG(!r.final_rank, tag << ": final_rank set at depth 0");
        CHECK_MSG(r.final_trace == 0 && r.restore(r.final_trace).empty(), tag << ": final_trace at depth 0");
        return;
    }
    const auto& last = ref.layers.back();
    double best = last.front().second;
    for (const auto& c : last) best = std::max(best, c.second);
    REQUIRE(r.final_rank.has_value());
    CHECK_MSG(*r.final_rank == best, tag << ": final_rank " << *r.final_rank << " expect " << best);
    auto path = r.restore(r.final_trace);
    CHECK_MSG(path.size() == reached, tag << ": path length " << path.size() << " expect " << reached);
    Hash end = check_path(P, root, path, tag);
    bool ok = false;
    for (const auto& c : last)
        if (c.second == best && c.first == end) ok = true;
    CHECK_MSG(ok, tag << ": final board " << end << " is not a best last-layer candidate");
    if (!path.empty()) CHECK_MSG(path.back().rank == best, tag << ": last action rank " << path.back().rank << " vs " << best);
}

// ---------------------------------------------------------------- ランダムケース

struct Case {
    Prob P;
    int width = 1, shortlist = 0, depth = 0;
    Hash root = 0;
};
inline Case random_case(Gen& g) {
    static const int widths[] = {1, 2, 3, 7, 50, 50, 7, 3, 1000000, INT_MAX};
    static const int shortlists[] = {0, 1, 2, 3, 1000};
    static const Hash hs[] = {1, 2, 5, 50, 0, 0};
    Case c;
    c.width = widths[g.below(10)];
    c.shortlist = shortlists[g.below(5)];
    c.P.H = hs[g.below(6)];
    c.depth = g.below(13);
    c.P.M = g.below(9);
    c.P.lo = g.below(4) == 0 ? std::min(1, c.P.M) : 0;
    c.P.res = g.below(8) == 0 ? 8 + g.below(24) : 0;
    c.P.dead_turn = g.below(12) == 0 ? 1 + g.below(5) : 0;
    c.root = g.below(6) == 0 ? 0 : g.next();
    if (c.width >= 1000) {  // 層が増え続けるので小さくする
        c.depth = std::min(c.depth, 5);
        c.P.M = std::min(c.P.M, 6);
        c.P.lo = std::min(c.P.lo, c.P.M);
    }
    return c;
}
inline std::string describe(const Case& c, int idx) {
    std::ostringstream os;
    os << "case " << idx << " (seed " << test_seed() << ") width=" << c.width << " shortlist=" << c.shortlist
       << " depth=" << c.depth << " M=" << c.P.M << " lo=" << c.P.lo << " H=" << c.P.H << " res=" << c.P.res
       << " dead_turn=" << c.P.dead_turn << " root=" << c.root;
    return os.str();
}

struct Tally { int total = 0, skipped = 0; };
inline void finish_tally(const char* name, const Tally& t) {
    std::cout << "  " << name << ": " << t.total << " cases, " << t.skipped << " skipped (rank tie at the boundary)" << std::endl;
    CHECK_MSG(t.total > 0 && t.skipped * 2 <= t.total, name << ": too many skipped cases: " << t.skipped << " / " << t.total);
}

// 既定の admit (UniqueHash): 参照の「hash ごとに最良だけ」と一致する。
TEST(random_unique_hash_vs_reference) {
    Tally tally;
    for (int idx = 0; idx < kCases; ++idx) {
        Gen g(sm(test_seed() * 1000003 + static_cast<Hash>(idx)));
        Case c = random_case(g);
        std::string tag = "unique " + describe(c, idx);
        ++tally.total;
        Ref ref = reference(c.P, c.width, c.depth, c.root, Mode::Unique);
        if (ref.skip) { ++tally.skipped; continue; }
        Trial t = run_trial(c.P, make_opt(c.width, c.shortlist, c.depth), c.root, kNoHooks);
        verify(c.P, t, ref, c.depth, c.root, tag);
    }
    finish_tally("random_unique_hash_vs_reference", tally);
}

// 何でも通す custom admit (sort 経路): dedup 無しの参照と一致する。
TEST(random_custom_accept_all_vs_reference) {
    Tally tally;
    for (int idx = 0; idx < kCases; ++idx) {
        Gen g(sm(test_seed() * 1000003 + static_cast<Hash>(idx) + 77777));
        Case c = random_case(g);
        if (c.width > 50) c.width = 1 + g.below(50);  // dedup 無しだと層が指数的に増えるので width を抑える
        std::string tag = "accept_all " + describe(c, idx);
        ++tally.total;
        Ref ref = reference(c.P, c.width, c.depth, c.root, Mode::All);
        if (ref.skip) { ++tally.skipped; continue; }
        Trial t = run_trial(c.P, make_opt(c.width, c.shortlist, c.depth), c.root, kNoHooks, HigherRank{},
                            [](int, auto const&) { return true; });
        verify(c.P, t, ref, c.depth, c.root, tag);
    }
    finish_tally("random_custom_accept_all_vs_reference", tally);
}

// hash で dedup する custom admit (unordered_set を手番ごとに作り直す): UniqueHash と同じ結果になる。
TEST(random_custom_dedup_equals_unique_hash) {
    Tally tally;
    for (int idx = 0; idx < kCases; ++idx) {
        Gen g(sm(test_seed() * 1000003 + static_cast<Hash>(idx) + 31337));
        Case c = random_case(g);
        std::string tag = "custom_dedup " + describe(c, idx);
        ++tally.total;
        Ref ref = reference(c.P, c.width, c.depth, c.root, Mode::Unique);
        if (ref.skip) { ++tally.skipped; continue; }
        auto admit = [seen = std::unordered_set<Hash>{}, last = 0](int turn, auto const& cand) mutable {
            if (turn != last) { seen.clear(); last = turn; }
            return seen.insert(cand.hash).second;
        };
        Trial t = run_trial(c.P, make_opt(c.width, c.shortlist, c.depth), c.root, kNoHooks, HigherRank{}, admit);
        verify(c.P, t, ref, c.depth, c.root, tag);
    }
    finish_tally("random_custom_dedup_equals_unique_hash", tally);
}

template <std::size_t K>
inline Trial run_endpoint(const Case& c, std::size_t E) {
    EndpointDiversity<K> div(E);  // 名前付きオブジェクトに対して admission を呼ぶ
    return run_trial(c.P, make_opt(c.width, c.shortlist, c.depth), c.root, kNoHooks, HigherRank{},
                     div.admission([E](auto const& cand) { return static_cast<std::size_t>(cand.hash % E); }));
}

// EndpointDiversity<K>: 終点 (hash % E) ごとに最大 K 個、同じ終点では hash の重複なし。
TEST(random_endpoint_diversity_vs_reference) {
    Tally tally;
    static const std::size_t Es[] = {1, 3, 10};
    for (int idx = 0; idx < kCases; ++idx) {
        Gen g(sm(test_seed() * 1000003 + static_cast<Hash>(idx) + 424242));
        Case c = random_case(g);
        c.P.res = 0;  // 同点の判定を厳しくしているので rank は 53bit のみ
        const int K = 1 + g.below(3);
        const std::size_t E = Es[g.below(3)];
        std::string tag = "endpoint K=" + std::to_string(K) + " E=" + std::to_string(E) + " " + describe(c, idx);
        ++tally.total;
        Ref ref = reference(c.P, c.width, c.depth, c.root, Mode::Endpoint, K, E);
        if (ref.skip) { ++tally.skipped; continue; }
        Trial t = K == 1 ? run_endpoint<1>(c, E) : K == 2 ? run_endpoint<2>(c, E) : run_endpoint<3>(c, E);
        verify(c.P, t, ref, c.depth, c.root, tag);
    }
    finish_tally("random_endpoint_diversity_vs_reference", tally);
}

// R3(a): hash の重複が多く、width が distinct hash 数より大きい / 小さい場合で shortlist 1..3 (複数チャンクを含む)。
TEST(unique_heavy_duplicates_grid) {
    const Hash roots[] = {0, 12345, 0xFFFFFFFFFFFFFFFFULL};
    for (Hash H : {Hash{1}, Hash{2}, Hash{5}, Hash{50}, Hash{60}, Hash{200}})
        for (int shortlist : {0, 1, 2, 3})
            for (int width : {1, 2, 7, 50, 1000})
                for (Hash root : roots) {
                    Prob P;
                    P.M = 8; P.lo = 8; P.H = H;
                    const int depth = 6;
                    std::ostringstream os;
                    os << "heavy H=" << H << " shortlist=" << shortlist << " width=" << width << " root=" << root;
                    Ref ref = reference(P, width, depth, root, Mode::Unique);
                    if (ref.skip) continue;
                    Trial t = run_trial(P, make_opt(width, shortlist, depth), root, kNoHooks);
                    verify(P, t, ref, depth, root, os.str());
                }
}

// 手で計算できる小さな例 (合成問題と参照実装の取り違いを避ける)。hash が同じ候補は rank の高い方が残る。
TEST(handcrafted_dedup_example) {
    auto mv = [](Hash h, double r, Hash p) { return Mv{h, r, p}; };
    int calls = 0;
    auto generate = [&](St const& s, int turn, int, auto&& emit) {
        ++calls;
        if (turn == 1) {
            emit(5.0, 1, mv(1, 5.0, s.key));
            emit(4.0, 2, mv(2, 4.0, s.key));
            emit(4.5, 1, mv(1, 4.5, s.key));  // hash 1 の重複 (rank が低い)
            emit(3.0, 3, mv(3, 3.0, s.key));
        } else if (s.key == 1) {
            emit(10.0, 7, mv(7, 10.0, s.key));
        } else if (s.key == 2) {
            emit(9.0, 7, mv(7, 9.0, s.key));
            emit(8.0, 8, mv(8, 8.0, s.key));
        }
    };
    auto apply = [](St& s, int turn, auto const& c) { s.key = c.hash; s.depth = turn; };
    Options opt = make_opt(2, 3, 2);
    auto r = search<Mv, double>(St{0, 0}, opt, generate, apply);
    CHECK(r.complete);
    CHECK_EQ(r.depth_reached, 2);
    REQUIRE(r.final_rank.has_value());
    CHECK_EQ(*r.final_rank, 10.0);
    auto path = r.restore(r.final_trace);
    REQUIRE(path.size() == 2);
    CHECK(path[0] == mv(1, 5.0, 0));
    CHECK(path[1] == mv(7, 10.0, 1));
    CHECK_EQ(calls, 3);  // root + hash 1 + hash 2
    CHECK_EQ(r.stats.parents, 3u);
    CHECK_EQ(r.stats.candidates, 4u + 3u);
    CHECK_EQ(r.stats.copied, 4u);
    CHECK_EQ(r.stats.duplicates, 2u);  // turn 1 の hash 1 と turn 2 の hash 7
    CHECK_EQ(r.history.size(), 4u);
}

// ---------------------------------------------------------------- 期限と finish_margin

// 期限が過ぎている: generate を 1 回も呼ばず timed_out で返る。
TEST(deadline_already_passed) {
    Prob P;
    P.lo = 1;
    Options opt = make_opt(10, 3, 5);
    opt.deadline = Clock::now() - 1ms;
    Trial t = run_trial(P, opt, 1, kNoHooks);
    CHECK(t.res.timed_out);
    CHECK(!t.res.complete);
    CHECK_EQ(t.res.depth_reached, 0);
    CHECK(!t.res.final_rank.has_value());
    CHECK(t.res.restore(t.res.final_trace).empty());
    CHECK_EQ(t.calls, 0u);
    CHECK(t.applied.empty());
}

// Timer::deadline: 0 以下 / NaN は start、1000ms は start + 1000ms、巨大値は time_point::max。
TEST(timer_deadline_values) {
    ScopedEnv e("P_TL", nullptr);
    Timer t;
    CHECK(t.deadline(0) == t.start);
    CHECK(t.deadline(-5) == t.start);
    CHECK(t.deadline(std::nan("")) == t.start);
    CHECK(t.deadline(-std::numeric_limits<double>::infinity()) == t.start);
    auto ms = [&](Clock::time_point p) { return std::chrono::duration<double, std::milli>(p - t.start).count(); };
    CHECK_NEAR(ms(t.deadline(1000)), 1000.0, 1e-3);
    CHECK_NEAR(ms(t.deadline(0.5)), 0.5, 1e-3);
    CHECK_NEAR(ms(t.deadline(1e9)), 1e9, 1e-3);
    CHECK(t.deadline(1e300) == Clock::time_point::max());
    CHECK(t.deadline(1e13) == Clock::time_point::max());
    CHECK(t.deadline(std::numeric_limits<double>::infinity()) == Clock::time_point::max());
    // 既定値: P_TL 未設定なら 2000 - time_reserve_ms、P_TL があればそれ、読めなければ既定値。
    CHECK_NEAR(ms(t.deadline()), 2000.0 - time_reserve_ms, 1e-3);
    {
        ScopedEnv a("P_TL", "500");
        CHECK_NEAR(ms(t.deadline()), 500.0, 1e-3);
    }
    {
        ScopedEnv a("P_TL", "abc");
        CHECK_NEAR(ms(t.deadline()), 2000.0 - time_reserve_ms, 1e-3);
    }
    {
        ScopedEnv a("P_TL", "0");
        CHECK(t.deadline() == t.start);
    }
    CHECK_GE(t.ms(), 0.0);
}

// 途中で期限切れ: 3 手番目の generate が 400ms 眠る (1 回だけ)。2 手番目までの結果が有効なまま残る。
TEST(mid_search_timeout) {
    Prob P;
    P.M = 3; P.lo = 1; P.H = 0;
    const Hash root = 99;
    Options opt = make_opt(5, 3, 8);
    opt.finish_margin = 0ms;
    opt.deadline = Clock::now() + 200ms;
    bool slept = false;
    Hooks hooks;
    hooks.on_generate = [&](int turn, Hash) {
        if (turn == 3 && !slept) {
            slept = true;
            std::this_thread::sleep_for(400ms);
        }
    };
    Trial t = run_trial(P, opt, root, hooks);
    const auto& r = t.res;
    CHECK(slept);
    CHECK(r.timed_out);
    CHECK(!r.complete);
    CHECK_EQ(r.depth_reached, 2);
    REQUIRE(r.final_rank.has_value());
    double best2 = -1;
    for (const auto& a : t.applied) {
        CHECK_LE(a.turn, 2);
        if (a.turn == 2) best2 = std::max(best2, a.rank);
    }
    CHECK_EQ(*r.final_rank, best2);
    auto path = r.restore(r.final_trace);
    CHECK_EQ(path.size(), 2u);
    Hash end = check_path(P, root, path, "mid_search_timeout");
    CHECK_EQ(path.back().rank, best2);
    CHECK_EQ(end, path.back().hash);
    CHECK_EQ(r.stats.copied, t.applied.size());
}

// 親のループの途中で期限切れ (2 手番目の最初の親の generate が期限を越えて眠る): それまでに出た候補も
// stats.candidates に数える (emit した総数と一致する)。1 手番目は完了したまま残る。
TEST(timeout_inside_parent_loop_counts_candidates) {
    Prob P;
    P.M = 3; P.lo = 3; P.H = 0;  // どの盤面も 3 個出す
    Options opt = make_opt(3, 3, 4);
    opt.finish_margin = 0ms;
    opt.deadline = Clock::now() + 250ms;
    bool slept = false;
    Hooks hooks;
    hooks.on_generate = [&](int turn, Hash) {
        if (turn == 2 && !slept) {
            slept = true;
            std::this_thread::sleep_for(500ms);
        }
    };
    Trial t = run_trial(P, opt, 7, hooks);
    CHECK(slept);
    CHECK(t.res.timed_out);
    CHECK(!t.res.complete);
    CHECK_EQ(t.res.depth_reached, 1);
    CHECK_EQ(t.calls, 2u);  // 根と、2 手番目の最初の親だけ
    CHECK_EQ(t.emitted, 6u);
    CHECK_EQ(t.res.stats.candidates, t.emitted);
}

// 最後の apply の途中 (1 個目ではなく 2 個目) で期限を越えたら、その層は完了にせず timed_out にする。
// final_rank / depth_reached / final_trace は前の層のまま。
TEST(timeout_during_last_apply_is_not_a_complete_layer) {
    Prob P;
    P.M = 3; P.lo = 3; P.H = 0;
    Options opt = make_opt(3, 3, 2);
    opt.finish_margin = 0ms;
    opt.deadline = Clock::now() + 250ms;
    int applies_in_last = 0;
    Hooks hooks;
    hooks.on_apply = [&](int turn) {
        if (turn == 2 && ++applies_in_last == 2) std::this_thread::sleep_for(500ms);
    };
    Trial t = run_trial(P, opt, 7, hooks);
    const auto& r = t.res;
    CHECK_GE(applies_in_last, 2);
    CHECK(r.timed_out);
    CHECK(!r.complete);
    CHECK_EQ(r.depth_reached, 1);
    REQUIRE(r.final_rank.has_value());
    auto path = r.restore(r.final_trace);
    CHECK_EQ(path.size(), 1u);
}

// finish_margin に最初から入っている: 幅 1 に切り替わり、各手番で generate は 1 回 (親 0 だけ)。
TEST(finish_margin_forced_from_start) {
    Prob P;
    P.M = 4; P.lo = 1; P.H = 0;  // どの盤面も 1 個以上の候補を出す
    const Hash root = 5;
    Options opt = make_opt(50, 3, 6);
    opt.deadline = Clock::now() + 60s;
    opt.finish_margin = 100s;
    Trial t = run_trial(P, opt, root, kNoHooks);
    const auto& r = t.res;
    CHECK(r.complete);
    CHECK(!r.timed_out);
    CHECK_EQ(r.depth_reached, 6);
    CHECK_EQ(t.calls, 6u);
    CHECK_EQ(r.stats.parents, 6u);
    CHECK_EQ(r.stats.copied, 6u);
    CHECK_EQ(t.applied.size(), 6u);
    auto path = r.restore(r.final_trace);
    CHECK_EQ(path.size(), 6u);
    check_path(P, root, path, "finish_margin_forced");
    // 幅 1 なので各手番の採用は、その手番の候補の最良 1 個。
    for (const auto& a : t.applied) {
        double best = -1;
        gen(P, St{a.parent, 0}, a.turn, [&](double rank, Hash, Mv) { best = std::max(best, rank); });
        CHECK_EQ(a.rank, best);
    }
}

// finish_margin = 0 は無効: 同じ設定でも全ての親に generate を呼び、参照実装と一致する。
TEST(finish_margin_zero_disables_it) {
    Prob P;
    P.M = 4; P.lo = 1; P.H = 0;
    const Hash root = 5;
    const int depth = 6, width = 50;
    Options opt = make_opt(width, 3, depth);
    opt.deadline = Clock::now() + 60s;
    opt.finish_margin = 0ms;
    Trial t = run_trial(P, opt, root, kNoHooks);
    Ref ref = reference(P, width, depth, root, Mode::Unique);
    REQUIRE(!ref.skip);
    verify(P, t, ref, depth, root, "finish_margin_zero");
    std::uint64_t expect_calls = 1;
    for (int k = 0; k + 1 < depth; ++k) expect_calls += ref.layers[k].size();
    CHECK_EQ(t.calls, expect_calls);
    CHECK_GT(t.calls, static_cast<std::uint64_t>(depth));
}

// R4: finish_margin に入った手番で親 0 が行き止まりでも、次の親へ進んで候補が 0 にならない。
// 根は A(3) B(2) C(1) を出し、A は以後手が無い。1 手目の apply で 300ms 眠り、2 手目から margin モードになる。
TEST(finish_margin_dead_first_parent) {
    Timer timer;
    const Hash A = 1001, B = 1002, C = 1003;
    const Hash root = 0;
    int calls = 0;
    auto generate = [&](St const& s, int turn, int, auto&& emit) {
        ++calls;
        if (turn == 1) {
            emit(3.0, A, Mv{A, 3.0, root});
            emit(2.0, B, Mv{B, 2.0, root});
            emit(1.0, C, Mv{C, 1.0, root});
            return;
        }
        if (s.key == A) return;  // 行き止まり
        Hash h = mix3(s.key, static_cast<Hash>(turn), 5);
        double rank = static_cast<double>(h >> 11) * 0x1p-53;
        emit(rank, h, Mv{h, rank, s.key});
    };
    bool slept = false;
    auto apply = [&](St& s, int turn, auto const& c) {
        if (!slept) {
            slept = true;
            std::this_thread::sleep_for(300ms);
        }
        s.key = c.hash;
        s.depth = turn;
    };
    Options opt = make_opt(3, 3, 5);
    opt.deadline = timer.deadline(2000);
    opt.finish_margin = 1800ms;
    auto r = search<Mv, double>(St{root, 0}, opt, generate, apply);
    CHECK(slept);
    CHECK(r.complete);
    CHECK(!r.timed_out);
    CHECK_EQ(r.depth_reached, 5);
    auto path = r.restore(r.final_trace);
    REQUIRE(path.size() == 5);
    CHECK_EQ(path[0].hash, B);
    CHECK_EQ(calls, 6);  // 1 手目: 根 / 2 手目: A と B / 3..5 手目: 1 つずつ
}

// ---------------------------------------------------------------- 入力検証・縮退

TEST(options_validation) {
    Prob P;
    P.lo = 1;
    Options o = make_opt(10, 3, 4);
    o.width = 0;
    CHECK_THROWS(run_trial(P, o, 1, kNoHooks), std::invalid_argument);
    o.width = -1;
    CHECK_THROWS(run_trial(P, o, 1, kNoHooks), std::invalid_argument);
    o = make_opt(10, 3, -1);
    CHECK_THROWS(run_trial(P, o, 1, kNoHooks), std::invalid_argument);
    o = make_opt(10, -1, 4);
    CHECK_THROWS(run_trial(P, o, 1, kNoHooks), std::invalid_argument);
    o = make_opt(INT_MIN, 3, 4);
    CHECK_THROWS(run_trial(P, o, 1, kNoHooks), std::invalid_argument);
    CHECK_NOTHROW(run_trial(P, make_opt(1, 0, 0), 1, kNoHooks));
}

// depth 0: generate を呼ばずに complete で返る。
TEST(depth_zero) {
    Prob P;
    P.lo = 1;
    Trial t = run_trial(P, make_opt(10, 3, 0), 1, kNoHooks);
    CHECK(t.res.complete);
    CHECK(!t.res.timed_out);
    CHECK_EQ(t.res.depth_reached, 0);
    CHECK(!t.res.final_rank.has_value());
    CHECK(t.res.history.empty());
    CHECK_EQ(t.res.final_trace, 0);
    CHECK_EQ(t.calls, 0u);
}

// どの親も候補を出さない手番: complete にも timed_out にもならず、前の層の最良経路が残る。
TEST(layer_without_candidates) {
    for (int dead : {1, 2, 3, 5}) {
        Prob P;
        P.M = 4; P.lo = 1; P.H = 0; P.dead_turn = dead;
        const Hash root = 7;
        const int depth = 6, width = 4;
        Ref ref = reference(P, width, depth, root, Mode::Unique);
        REQUIRE(!ref.skip);
        CHECK_EQ(ref.layers.size(), static_cast<std::size_t>(dead - 1));
        Trial t = run_trial(P, make_opt(width, 3, depth), root, kNoHooks);
        CHECK(!t.res.complete);
        CHECK(!t.res.timed_out);
        CHECK_EQ(t.res.depth_reached, dead - 1);
        verify(P, t, ref, depth, root, "dead_turn=" + std::to_string(dead));
    }
}

// custom admit が 2 手目の候補を全部拒否: depth_reached == 1 で打ち切り。
TEST(admit_rejects_everything) {
    Prob P;
    P.M = 4; P.lo = 2; P.H = 0;
    const Hash root = 3;
    Trial t = run_trial(P, make_opt(5, 3, 5), root, kNoHooks, HigherRank{}, [](int turn, auto const&) { return turn != 2; });
    CHECK(!t.res.complete);
    CHECK(!t.res.timed_out);
    CHECK_EQ(t.res.depth_reached, 1);
    Ref ref = reference(P, 5, 1, root, Mode::All);
    REQUIRE(!ref.skip);
    // 手番 1 だけを参照と照合する (depth=1 の参照を depth=5 の実行へ当てるので結果の一部だけ見る)。
    std::vector<HR> got;
    for (const auto& a : t.applied) {
        CHECK_EQ(a.turn, 1);
        got.emplace_back(a.hash, a.rank);
    }
    std::sort(got.begin(), got.end());
    auto expect = ref.layers.at(0);
    std::sort(expect.begin(), expect.end());
    CHECK(got == expect);
    REQUIRE(t.res.final_rank.has_value());
    double best = -1;
    for (const auto& e : expect) best = std::max(best, e.second);
    CHECK_EQ(*t.res.final_rank, best);
    CHECK_EQ(t.res.restore(t.res.final_trace).size(), 1u);
}

// width / shortlist が INT_MAX でもオーバーフローせず、参照と一致する。
TEST(huge_width_and_shortlist) {
    for (int idx = 0; idx < (kSlow ? 6 : 30); ++idx) {
        Gen g(sm(test_seed() + 5551212 + static_cast<Hash>(idx)));
        Prob P;
        P.M = 1 + g.below(5);
        P.lo = g.below(2);
        P.H = g.below(2) ? 0 : 5;
        const int depth = 1 + g.below(5);
        const Hash root = g.next();
        for (int width : {INT_MAX, INT_MAX - 1})
            for (int shortlist : {INT_MAX, 1000, 0}) {
                std::string tag = "huge idx=" + std::to_string(idx) + " width=" + std::to_string(width) + " shortlist=" + std::to_string(shortlist);
                Ref ru = reference(P, width, depth, root, Mode::Unique);
                if (!ru.skip) verify(P, run_trial(P, make_opt(width, shortlist, depth), root, kNoHooks), ru, depth, root, tag + " unique");
                Ref ra = reference(P, width, depth, root, Mode::All);
                if (!ra.skip)
                    verify(P, run_trial(P, make_opt(width, shortlist, depth), root, kNoHooks, HigherRank{}, [](int, auto const&) { return true; }), ra, depth, root, tag + " all");
                Ref re = reference(P, width, depth, root, Mode::Endpoint, 2, 3);
                if (!re.skip) {
                    Case c;
                    c.P = P; c.width = width; c.shortlist = shortlist; c.depth = depth; c.root = root;
                    verify(P, run_endpoint<2>(c, 3), re, depth, root, tag + " endpoint");
                }
            }
    }
}

// ---------------------------------------------------------------- try_widths

using R = Result<int, double>;
inline R crafted(int width, bool complete, bool timed_out, std::optional<double> rank, int links = 1) {
    R r;
    for (int i = 0; i < links; ++i) r.history.push_back({i, 100 * (i + 1) + width});
    r.final_trace = links;
    r.depth_reached = links;
    r.final_rank = rank;
    r.complete = complete;
    r.timed_out = timed_out;
    r.stats = Stats{static_cast<std::uint64_t>(width), static_cast<std::uint64_t>(2 * width), static_cast<std::uint64_t>(3 * width), static_cast<std::uint64_t>(width)};
    return r;
}

// widths {1,2,3,4}: 3 番目が timed_out なので 4 番目は呼ばれない。passes/best/first/stats/path を確認。
TEST(try_widths_stops_at_timeout) {
    std::vector<int> called;
    auto run = [&](int w) {
        called.push_back(w);
        if (w == 1) return crafted(w, true, false, 5.0);
        if (w == 2) return crafted(w, true, false, 7.5, 2);
        if (w == 3) return crafted(w, false, true, std::nullopt);
        return crafted(w, true, false, 9.0);
    };
    auto best = try_widths({1, 2, 3, 4}, run);
    CHECK(called == (std::vector<int>{1, 2, 3}));
    CHECK_EQ(best.passes, 2);
    CHECK_EQ(best.best_width, 2);
    REQUIRE(best.best_rank.has_value());
    REQUIRE(best.first_rank.has_value());
    CHECK_EQ(*best.best_rank, 7.5);
    CHECK_EQ(*best.first_rank, 5.0);
    CHECK(best.path == (std::vector<int>{102, 202}));  // 勝った run (width 2) の restore(final_trace)
    CHECK_EQ(best.stats.parents, 6u);
    CHECK_EQ(best.stats.candidates, 12u);
    CHECK_EQ(best.stats.copied, 18u);
    CHECK_EQ(best.stats.duplicates, 6u);
}

// 完了していない (timed_out ではない) run / final_rank が無い run は数えず、後ろの width は続けて実行する。
TEST(try_widths_skips_incomplete_runs) {
    std::vector<int> called;
    auto run = [&](int w) {
        called.push_back(w);
        if (w == 1) return crafted(w, false, false, 99.0);
        if (w == 2) return crafted(w, true, false, 4.0);
        if (w == 3) return crafted(w, true, false, std::nullopt);
        if (w == 4) return crafted(w, true, false, 3.0);
        return crafted(w, true, false, 6.0);
    };
    auto best = try_widths({1, 2, 3, 4, 5}, run);
    CHECK(called == (std::vector<int>{1, 2, 3, 4, 5}));
    CHECK_EQ(best.passes, 3);
    CHECK_EQ(best.best_width, 5);
    CHECK_EQ(*best.first_rank, 4.0);
    CHECK_EQ(*best.best_rank, 6.0);
    CHECK(best.path == (std::vector<int>{105}));
    CHECK_EQ(best.stats.parents, 15u);
    // 1 つも完了しなければ passes 0 / best_width 0 / path 空。
    auto none = try_widths({1, 2}, [&](int w) { return crafted(w, false, false, 1.0); });
    CHECK_EQ(none.passes, 0);
    CHECK_EQ(none.best_width, 0);
    CHECK(!none.best_rank.has_value());
    CHECK(!none.first_rank.has_value());
    CHECK(none.path.empty());
}

// is_better を std::less<> にすると final_rank が最小の run が選ばれる。同点は先の width が残る。
TEST(try_widths_custom_is_better) {
    auto run = [&](int w) { return crafted(w, true, false, w == 1 ? 5.0 : w == 2 ? 3.0 : w == 3 ? 4.0 : 3.0); };
    auto small = try_widths({1, 2, 3, 4}, run, std::less<>{});
    CHECK_EQ(small.best_width, 2);
    CHECK_EQ(*small.best_rank, 3.0);
    CHECK_EQ(small.passes, 4);
    auto large = try_widths({1, 2, 3, 4}, run);
    CHECK_EQ(large.best_width, 1);
    CHECK_EQ(*large.best_rank, 5.0);
}

// R2: Action / Rank は run の結果から決まる。省略・<int>・<int,double> のどれでも double のまま (10.7 が 10 に丸まらない)。
TEST(try_widths_deduces_rank_type) {
    struct Case { double first, second; int winner; };
    const Case cases[] = {{10.7, 10.3, 1}, {-3.2, -3.7, 1}, {10.3, 10.7, 2}, {-3.7, -3.2, 2}};
    for (const Case& c : cases) {
        auto run = [&](int w) { return crafted(w, true, false, w == 1 ? c.first : c.second); };
        const double expect = c.winner == 1 ? c.first : c.second;
        auto a = try_widths({1, 2}, run);
        auto b = try_widths<int>({1, 2}, run);
        auto d = try_widths<int, double>({1, 2}, run);
        static_assert(std::is_same_v<decltype(a.best_rank), std::optional<double>>);
        static_assert(std::is_same_v<decltype(b.best_rank), std::optional<double>>);
        static_assert(std::is_same_v<decltype(d.best_rank), std::optional<double>>);
        static_assert(std::is_same_v<decltype(a.first_rank), std::optional<double>>);
        static_assert(std::is_same_v<decltype(a.path), std::vector<int>>);
        CHECK_EQ(a.best_width, c.winner);
        CHECK_EQ(b.best_width, c.winner);
        CHECK_EQ(d.best_width, c.winner);
        REQUIRE(a.best_rank.has_value() && b.best_rank.has_value() && d.best_rank.has_value());
        CHECK_EQ(*a.best_rank, expect);
        CHECK_EQ(*b.best_rank, expect);
        CHECK_EQ(*d.best_rank, expect);
        CHECK_EQ(*a.first_rank, c.first);
    }
}

// 本物の search を run にする: {1, W} の結果の良い方が選ばれ、path はその run の経路。
TEST(try_widths_with_real_search) {
    for (int idx = 0; idx < 12; ++idx) {
        Prob P;
        P.M = 5; P.lo = 1; P.H = idx % 3 == 0 ? 0 : 20;
        const Hash root = sm(static_cast<Hash>(idx) + test_seed());
        const int depth = 8, W = 30;
        auto run = [&](int w) { return run_trial(P, make_opt(w, 3, depth), root, kNoHooks).res; };
        auto r1 = run(1), rw = run(W);
        REQUIRE(r1.complete && rw.complete);
        REQUIRE(r1.final_rank.has_value() && rw.final_rank.has_value());
        auto best = try_widths<Mv, double>({1, W}, run);
        auto best2 = try_widths({1, W}, run);
        const bool wide = *rw.final_rank > *r1.final_rank;
        CHECK_EQ(best.passes, 2);
        CHECK_EQ(best.best_width, wide ? W : 1);
        CHECK_EQ(*best.best_rank, std::max(*r1.final_rank, *rw.final_rank));
        CHECK_EQ(*best.first_rank, *r1.final_rank);
        CHECK(best.path == (wide ? rw : r1).restore((wide ? rw : r1).final_trace));
        CHECK(best2.path == best.path);
        CHECK_EQ(best.stats.parents, r1.stats.parents + rw.stats.parents);
        CHECK_EQ(best.stats.candidates, r1.stats.candidates + rw.stats.candidates);
        CHECK_EQ(best.stats.copied, r1.stats.copied + rw.stats.copied);
    }
}

// ---------------------------------------------------------------- 小さな部品

// param: sa.cpp の param と同じ解釈表。
TEST(param_table) {
    {
        ScopedEnv e("P_XTEST", nullptr);
        CHECK_EQ(param("XTEST", 7.5), 7.5);
    }
    struct Case { const char* text; double expect; };
    const Case cases[] = {
        {"", 9}, {"abc", 9}, {"1.5", 1.5}, {" 2", 2}, {"2 ", 9}, {"0x10", 16}, {"1e3", 1000},
        {"inf", 9}, {"-inf", 9}, {"nan", 9}, {"-3", -3}, {"1e999", 9}, {"1.5x", 9}, {"0", 0},
    };
    for (const auto& c : cases) {
        ScopedEnv e("P_XTEST", c.text);
        double got = param("XTEST", 9);
        CHECK_MSG(got == c.expect, "text=\"" << c.text << "\" got " << got << " expect " << c.expect);
    }
}

// positive_param: 1 以上の int に丸める (切り捨て、下限 1、上限 INT_MAX、読めなければ fallback)。
TEST(positive_param_table) {
    {
        ScopedEnv e("P_XTEST", nullptr);
        CHECK_EQ(positive_param("XTEST", 7), 7);
    }
    struct Case { const char* text; int expect; };
    const Case cases[] = {
        {"0", 1}, {"-5", 1}, {"0.5", 1}, {"2.9", 2}, {"1", 1}, {"5", 5}, {"1e20", INT_MAX}, {"2147483647", INT_MAX},
        {"abc", 7}, {"", 7}, {"inf", 7}, {"nan", 7}, {"2 ", 7},
    };
    for (const auto& c : cases) {
        ScopedEnv e("P_XTEST", c.text);
        int got = positive_param("XTEST", 7);
        CHECK_MSG(got == c.expect, "text=\"" << c.text << "\" got " << got << " expect " << c.expect);
    }
    ScopedEnv e("P_XTEST", "abc");
    CHECK_EQ(positive_param("XTEST", 0), 1);  // fallback が 0 でも 1 以上
}

inline Hash ref_xorshift(Hash& x) {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
}

// Rng: xorshift64 の決まった列。index(n) は [0, n)。
TEST(rng_sequence_and_index) {
    Rng a, b;
    Hash x = 88172645463325252ULL;
    for (int i = 0; i < 1000; ++i) {
        Hash expect = ref_xorshift(x);
        CHECK_EQ(a.next(), expect);
        CHECK_EQ(b.next(), expect);
    }
    Rng r;
    std::set<int> seen;
    for (int n : {1, 2, 3, 7, 1000, INT_MAX}) {
        for (int i = 0; i < 2000; ++i) {
            int v = r.index(n);
            CHECK_MSG(0 <= v && v < n, "index(" << n << ") = " << v);
            if (n == 2) seen.insert(v);
            if (n == 1) CHECK_EQ(v, 0);
        }
    }
    CHECK_EQ(seen.size(), 2u);
}

// Zobrist: 同じ Rng なら同じ表。20x20x2 の値は全て異なる。at(c, k) は table[c*kinds + k]。
TEST(zobrist_table) {
    Rng a, b;
    Zobrist za(20 * 20, 2, a), zb(20 * 20, 2, b);
    Hash x = 88172645463325252ULL;
    std::set<Hash> values;
    for (int c = 0; c < 400; ++c)
        for (int k = 0; k < 2; ++k) {
            Hash expect = ref_xorshift(x);
            CHECK_EQ(za.at(c, k), expect);
            CHECK_EQ(zb.at(c, k), za.at(c, k));
            values.insert(za.at(c, k));
        }
    CHECK_EQ(values.size(), 800u);
    CHECK_EQ(a.x, x);  // 800 回だけ進んでいる
    Rng other;
    other.x = 12345;
    Zobrist zo(400, 2, other);
    CHECK_NE(zo.at(0, 0), za.at(0, 0));
    CHECK_EQ(za.kinds, 2);
}

// UniqueHash: 10^5 個の相異なる key (0 と UINT64_MAX を含む) が全部新規、同じ手番でもう一度なら全部既存 (最初の idx)、
// reset(turn+1) の後はまた新規。
TEST(unique_hash_insert_and_reset) {
    const int N = 100000;
    std::vector<Hash> keys(N);
    for (int i = 0; i < N; ++i) keys[i] = sm(static_cast<Hash>(i) + 1000);
    keys[0] = 0;
    keys[1] = ~Hash{0};
    {
        auto sorted = keys;
        std::sort(sorted.begin(), sorted.end());
        REQUIRE(std::adjacent_find(sorted.begin(), sorted.end()) == sorted.end());
    }
    UniqueHash u;
    u.reset(1);
    for (int i = 0; i < N; ++i) {
        auto [slot, fresh] = u.insert_or_get(keys[i], i);
        if (!fresh || slot != i) { CHECK_MSG(false, "first insert i=" << i); break; }
    }
    for (int i = 0; i < N; ++i) {
        auto [slot, fresh] = u.insert_or_get(keys[i], N + i);
        if (fresh || slot != i) { CHECK_MSG(false, "second insert i=" << i << " fresh=" << fresh << " idx=" << slot); break; }
    }
    // 返ってきた参照を書き換えると、次の insert_or_get で見える (search が picked の位置を更新するのに使う)。
    {
        auto [slot, fresh] = u.insert_or_get(keys[5], 0);
        CHECK(!fresh);
        slot = 424242;
        CHECK_EQ(u.insert_or_get(keys[5], 0).first, 424242);
    }
    u.reset(2);
    for (int i = 0; i < N; ++i) {
        auto [slot, fresh] = u.insert_or_get(keys[i], 7 * i);
        if (!fresh || slot != 7 * i) { CHECK_MSG(false, "after reset i=" << i); break; }
    }
}

// UniqueHash の admit としての使い方: turn が変わると自動で reset される。
TEST(unique_hash_as_admit) {
    UniqueHash u;
    Candidate<int, double> c{1.0, 55, 0, 0};
    CHECK(u(1, c));
    CHECK(!u(1, c));
    c.hash = 56;
    CHECK(u(1, c));
    CHECK(u(2, c));
    CHECK(!u(2, c));
    c.hash = 55;
    CHECK(u(2, c));
    CHECK(u(3, c));
}

// UniqueHash の stamp が一周 (UINT32_MAX → 0) しても、前の手番の slot を生きていると誤認しない。
TEST(unique_hash_stamp_wraparound) {
    const int N = 300;  // 初期表 (256) を超えて grow も起こす
    std::vector<Hash> k1(N), k2(N);
    for (int i = 0; i < N; ++i) { k1[i] = sm(Hash(i) + 1); k2[i] = sm(Hash(i) + 100000); }
    k1[0] = 0;
    k1[1] = ~Hash{0};
    // (1) stamp 1 の slot が残っている状態で一周して stamp が 1 に戻っても、その slot は生きていない。
    {
        UniqueHash u;  // stamp は 1 から始まる
        for (int i = 0; i < N; ++i) CHECK(u.insert_or_get(k1[i], i).second);
        u.stamp = std::numeric_limits<std::uint32_t>::max();
        u.reset(2);  // 一周: 0 になったら全 slot を消して 1 から
        CHECK_EQ(u.stamp, 1u);
        for (int i = 0; i < N; ++i) {
            auto [slot, fresh] = u.insert_or_get(k1[i], i + 10);
            if (!fresh || slot != i + 10) { CHECK_MSG(false, "stale slot treated as live, i=" << i); break; }
        }
    }
    // (2) stamp == UINT32_MAX で入れた key → reset (一周) → 別の key → reset → 最初の key がまた新規。
    {
        UniqueHash u;
        u.stamp = std::numeric_limits<std::uint32_t>::max();
        for (int i = 0; i < N; ++i) CHECK(u.insert_or_get(k1[i], i).second);
        for (int i = 0; i < N; ++i) CHECK(!u.insert_or_get(k1[i], i).second);
        u.reset(2);
        CHECK_EQ(u.stamp, 1u);
        for (int i = 0; i < N; ++i) CHECK(u.insert_or_get(k2[i], i).second);
        u.reset(3);
        for (int i = 0; i < N; ++i) {
            auto [slot, fresh] = u.insert_or_get(k1[i], i);
            if (!fresh) { CHECK_MSG(false, "k1 not fresh after wrap, i=" << i); break; }
            (void)slot;
        }
        for (int i = 0; i < N; ++i) {
            auto [slot, fresh] = u.insert_or_get(k2[i], i);
            if (!fresh) { CHECK_MSG(false, "k2 not fresh, i=" << i); break; }
            (void)slot;
        }
    }
}

// Result::restore: 0 は空、history の parent を辿って根から順に返す。
TEST(result_restore) {
    Result<char, int> r;
    CHECK(r.restore(0).empty());
    r.history = {{0, 'a'}, {1, 'b'}, {1, 'c'}, {3, 'd'}, {0, 'e'}};
    CHECK(r.restore(0).empty());
    CHECK(r.restore(1) == (std::vector<char>{'a'}));
    CHECK(r.restore(2) == (std::vector<char>{'a', 'b'}));
    CHECK(r.restore(3) == (std::vector<char>{'a', 'c'}));
    CHECK(r.restore(4) == (std::vector<char>{'a', 'c', 'd'}));
    CHECK(r.restore(5) == (std::vector<char>{'e'}));
}

// Stats::operator+= は全ての項目を足す。
TEST(stats_add) {
    Stats a{1, 2, 3, 4}, b{10, 20, 30, 40};
    Stats& ref = (a += b);
    CHECK(&ref == &a);
    CHECK_EQ(a.parents, 11u);
    CHECK_EQ(a.candidates, 22u);
    CHECK_EQ(a.copied, 33u);
    CHECK_EQ(a.duplicates, 44u);
    CHECK_EQ(b.parents, 10u);
}

// ---------------------------------------------------------------- 重複 hash の作業量 (決定的な回帰テスト)

// UniqueHash の既定の選び方は、残り幅の 2 倍ほどの塊を nth_element で切り出して重複を除き、
// 幅に満たなければ塊を (少なくとも) 倍にして続ける。残り全部を 1 回で走査する版 (以前の修正) は、
// 重複が中程度でも stats.duplicates が桁違いに増えて 2 倍ほど遅くなった。時間ではなく数え上げで確かめる:
// 候補 200000 個を 3 個ずつ同じ hash にし、順位の隣どうしが組になるようにする (上位を取ると必ず重複する)。
// 幅 1000 に要るのは上位 6000 個ほどで、duplicates は実測 3999 (どのビルドでも同じ)。残り全部を走査すると約 130000 になる。
TEST(unique_hash_duplicate_work_stays_proportional_to_width) {
    const int PARENTS = 200, CHILDREN = 1000, N = PARENTS * CHILDREN, GROUP = 3, WIDTH = 1000;
    // 子の通し番号 g (0..N-1) を全単射 (7919 は N と互いに素) で順位 pos に写し、hash は pos / 3。
    auto pos_of = [&](int parent, int j) { return static_cast<long long>(parent * CHILDREN + j) * 7919 % N; };
    auto generate = [&](St const& s, int turn, int, auto&& emit) {
        if (turn == 1) {
            for (int p = 0; p < PARENTS; ++p) emit(0.0, 1000000 + static_cast<Hash>(p), Mv{1000000 + static_cast<Hash>(p), 0.0, s.key});
        } else {
            const int p = static_cast<int>(s.key - 1000000);
            for (int j = 0; j < CHILDREN; ++j) {
                const long long pos = pos_of(p, j);
                const Hash h = static_cast<Hash>(pos / GROUP);
                emit(static_cast<double>(pos), h, Mv{h, static_cast<double>(pos), s.key});
            }
        }
    };
    std::vector<HR> got;
    auto apply = [&](St& s, int turn, auto const& c) {
        if (turn == 2) got.emplace_back(c.hash, c.rank);
        s.key = c.hash;
        s.depth = turn;
    };
    auto r = search<Mv, double>(St{0, 0}, make_opt(WIDTH, 3, 2), generate, apply);
    CHECK(r.complete);
    CHECK_EQ(r.stats.candidates, static_cast<std::size_t>(PARENTS + N));
    // 選ばれるのは、hash ごとの最良 rank (= 組の最大 pos) が大きい上位 WIDTH 組。
    std::vector<HR> expect;
    for (int h = (N - 1) / GROUP; expect.size() < static_cast<std::size_t>(WIDTH); --h)
        expect.emplace_back(static_cast<Hash>(h), static_cast<double>(std::min(N - 1, h * GROUP + GROUP - 1)));
    std::sort(got.begin(), got.end());
    std::sort(expect.begin(), expect.end());
    CHECK(got == expect);
    // 作業量: 上限 15000 は、実測 (3999) の 3.7 倍で、全部を走査する版 (約 133000) よりずっと低い。
    CHECK_MSG(r.stats.duplicates < 15000, "duplicates " << r.stats.duplicates);
    std::cout << "  unique_hash_duplicate_work: duplicates " << r.stats.duplicates << std::endl;
}

// ---------------------------------------------------------------- R3(b) 性能ガード

#if defined(__OPTIMIZE__) && !defined(_GLIBCXX_DEBUG) && !defined(BT_ASAN)
// UniqueHash の速い経路は hash の重複が多くても二乗にならない。
// 1 層 = 1000 親 x 400 子 (hash は 999 通り)、width 1000、shortlist 3 → 1 秒未満で、選ばれた集合は参照と一致。
TEST(unique_hash_many_duplicates_is_fast) {
    const int PARENTS = 1000, CHILDREN = 400;
    const Hash DISTINCT = 999;
    auto child_hash = [&](Hash key, int j) { return mix3(key, 2, static_cast<Hash>(j)) % DISTINCT; };
    auto child_rank = [&](Hash key, int j) { return static_cast<double>(mix3(key, 2, static_cast<Hash>(j) + 7777) >> 11) * 0x1p-53; };
    auto generate = [&](St const& s, int turn, int, auto&& emit) {
        if (turn == 1) {
            for (int j = 0; j < PARENTS; ++j) {
                Hash h = 1000000 + static_cast<Hash>(j);
                double rank = static_cast<double>(mix3(0, 1, static_cast<Hash>(j)) >> 11) * 0x1p-53;
                emit(rank, h, Mv{h, rank, s.key});
            }
        } else {
            for (int j = 0; j < CHILDREN; ++j) emit(child_rank(s.key, j), child_hash(s.key, j), Mv{child_hash(s.key, j), child_rank(s.key, j), s.key});
        }
    };
    std::vector<HR> got;
    auto apply = [&](St& s, int turn, auto const& c) {
        if (turn == 2) got.emplace_back(c.hash, c.rank);
        s.key = c.hash;
        s.depth = turn;
    };
    Options opt = make_opt(1000, 3, 2);
    auto t0 = Clock::now();
    auto r = search<Mv, double>(St{0, 0}, opt, generate, apply);
    double ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    CHECK_MSG(ms < 1000.0, "search took " << ms << " ms (400000 candidates, 999 distinct hashes)");
    std::cout << "  unique_hash_many_duplicates_is_fast: " << ms << " ms" << std::endl;
    CHECK(r.complete);
    // 参照: hash ごとの最良 rank。
    std::map<Hash, double> best;
    for (int p = 0; p < PARENTS; ++p) {
        Hash key = 1000000 + static_cast<Hash>(p);
        for (int j = 0; j < CHILDREN; ++j) {
            auto it = best.emplace(child_hash(key, j), child_rank(key, j));
            if (!it.second) it.first->second = std::max(it.first->second, child_rank(key, j));
        }
    }
    std::vector<HR> expect(best.begin(), best.end());
    std::sort(got.begin(), got.end());
    CHECK_EQ(got.size(), expect.size());
    CHECK(got == expect);
}
#endif
