// 出典 https://github.com/Misodango/kyopro/blob/main/ahc/templates/chokudai.cpp
// 元のテンプレート https://github.com/Misodango/kyopro/blob/main/ahc/chokudai.cpp
// acc の main.cpp の「// clang-format on」より下に、このファイルを丸ごと貼る。例は templates/samples/chokudai_grid.cpp。
#ifndef AHC_CHOKUDAI_TEMPLATE_CPP
#define AHC_CHOKUDAI_TEMPLATE_CPP
#include <algorithm>
#include <bitset>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>
#include <queue>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace ahc_chokudai {
using Key = std::uint64_t;
inline constexpr int time_reserve_ms = 40;
inline double param(const char* name, double fallback) {
    const char* text = std::getenv(("P_" + std::string(name)).c_str());
    if (!text || !*text) return fallback;
    char* end;
    double value = std::strtod(text, &end);
    return *end == '\0' && std::isfinite(value) ? value : fallback;
}
struct Timer {
    using Clock = std::chrono::steady_clock;
    Clock::time_point start = Clock::now();
    double ms() const { return std::chrono::duration<double, std::milli>(Clock::now() - start).count(); }
};
struct Options { int depth, width, node_cap; double limit_ms; };
inline Options tuned(int depth) {
    auto positive_int = [](double x) { return static_cast<int>(std::clamp(x, 1.0, double(std::numeric_limits<int>::max()))); };
    // P_WIDTH は一巡で各深さから展開する数。P_NODES は根を含む累計保存数。P_TL は入力開始からの ms。問題ごとの制限が既定の2秒と異なるときは、その制限から余裕を引く。
    return {depth, positive_int(param("WIDTH", 1)), positive_int(param("NODES", 100000)), param("TL", 2000 - time_reserve_ms)};
}
struct Stats { std::uint64_t expanded = 0, dominated = 0; int stored = 0; };
template<class Action, class Score> struct Answer { std::vector<Action> moves; Score score; };

namespace detail {
// 固定チャンク配列。追加で既存要素の参照が壊れず、再確保コピーも不要で、チャンク数が少ないため解放が速い。
template<class T> struct Pool {
    static constexpr std::size_t B = 4096;
    std::vector<std::vector<T>> chunks;
    std::size_t count = 0;
    T& operator[](int i) { return chunks[static_cast<std::size_t>(i) / B][static_cast<std::size_t>(i) % B]; }
    int push(T&& v) {
        if (count % B == 0) { chunks.emplace_back(); chunks.back().reserve(B); }
        chunks.back().push_back(std::move(v));
        return static_cast<int>(count++);
    }
};
// 深さごとの重複を管理するオープンアドレス法ハッシュ表（id == 0 を空きとする）。
// unordered_map と違い要素ごとの確保・解放がないため、探索も終了時の解放も速い。
struct SeenMap {
    struct Slot { Key key; int id; };
    std::vector<Slot> table;
    std::size_t used = 0;
    unsigned shift = 58;
    static std::size_t bucket(Key key, unsigned s) { return static_cast<std::size_t>(((key ^ (key >> 30)) * 0xbf58476d1ce4e5b9ULL) >> s); }
    void grow() {
        unsigned bits = 6;
        while ((std::size_t{1} << bits) <= table.size()) ++bits;
        std::size_t cap = std::size_t{1} << bits, mask = cap - 1;
        unsigned ns = 64 - bits;
        std::vector<Slot> next(cap);
        for (const auto& e : table) if (e.id) {
            std::size_t i = bucket(e.key, ns);
            while (next[i].id) i = (i + 1) & mask;
            next[i] = e;
        }
        table.swap(next);
        shift = ns;
    }
    std::pair<int&, bool> try_insert(Key key, int id) {
        if (used * 2 >= table.size()) grow();
        std::size_t mask = table.size() - 1, i = bucket(key, shift);
        while (table[i].id) {
            if (table[i].key == key) return {table[i].id, false};
            i = (i + 1) & mask;
        }
        table[i] = {key, id};
        ++used;
        return {table[i].id, true};
    }
};
inline std::vector<void (*)()>& storage_releasers() { static std::vector<void (*)()> list; return list; }
} // namespace detail
// 任意。search が残した盤面の領域を今すぐ解放する（State によっては数百 ms かかる）。search の後に大きなメモリを
// 使う処理をするときなど、時間に余裕がある所で呼ぶ。
inline void release_memory() { for (auto release : detail::storage_releasers()) release(); }

// 【問題ごと】最初に depth 手の合法解と真の得点を渡す。時間切れでも、この解かそれを改善した解が返る。
// generate(親状態, 次の深さ, emit) は合法手ごとに emit(行動, key, 真の得点, 優先度) を呼ぶ。
// 大きい優先度から展開し、最終解は真の得点で比べる。apply(子のコピー, 行動, key, 真の得点) で更新する。
// 同じ深さ・key で点数が同じか低い経路を捨てる。残り資源など将来の手を変える情報も key に含める。
// Zobrist hash はまれに衝突する。状態を一意な整数で表せる問題では、その整数を key に使える。
// 時計は親の展開前に確認する。1 状態の候補が多い問題では generate の列挙中にも期限を確認する。
// Rank は優先度の型（既定 double）。search<long long>(...) のように整数型を書くと、小数の優先度は警告なしに切り捨てられる。
// State のデストラクタは次の search 呼び出しの冒頭で呼ばれ、最後の呼び出しの分は呼ばれない。
// 同じ generate・apply で search を繰り返すと、前回の State の破棄が次の呼び出しの冒頭で起きる（重い State では数百 ms）。
// 制限時間の直前に新しい search を始めない。先に release_memory() で捨てておくこともできる。
template<class Rank = double, class State, class Action, class Score, class Generate, class Apply>
Answer<Action, Score> search(const State& root, const Timer& timer, Options opt, Answer<Action, Score> best,
                             Generate generate, Apply apply, Stats& stats) {
    stats = {};
    if (opt.depth < 0 || opt.width <= 0 || opt.node_cap <= 0 ||
        best.moves.size() != static_cast<std::size_t>(opt.depth)) throw std::invalid_argument("invalid Chokudai options or fallback");
    if (opt.depth == 0 || opt.node_cap < opt.depth || timer.ms() >= opt.limit_ms) return best;

    // 復元用の軽い情報と未展開の State を分離し、展開済み・置換済みの State 領域を再利用してメモリと解放時間を抑える。
    struct Node { int parent; int state_idx; std::optional<Action> action; Score score; };
    struct Entry {
        Rank rank; int id;
        bool operator<(const Entry& other) const { return rank != other.rank ? rank < other.rank : id > other.id; }
    };
    struct Level { std::priority_queue<Entry> queue; detail::SeenMap seen; };
    // 保存した盤面は search から戻るときに破棄しない。vector などを持つ State は破棄だけで 100 ms 以上
    // かかることがあり（50x50 の vector<vector<int>> を 7 万個で約 100 ms）、期限を越える。
    // 前回の呼び出しの領域は次の呼び出しの冒頭で解放し、最後の呼び出しの領域はプロセス終了時に OS が回収する。
    // 「次の呼び出し」は同じ generate・apply（同じラムダ）での呼び出し。別の場所の search は、それぞれ最後の領域を終了まで持つ。
    struct Storage { detail::Pool<Node> nodes; detail::Pool<State> states; std::vector<int> free_states; std::vector<Level> levels; };
    static Storage* previous = nullptr;
    [[maybe_unused]] static const bool registered =
        (detail::storage_releasers().push_back([] { delete std::exchange(previous, nullptr); }), true);
    delete std::exchange(previous, nullptr);
    previous = new Storage;
    auto& nodes = previous->nodes;
    auto& states = previous->states;
    auto& free_states = previous->free_states;
    auto& levels = previous->levels;
    levels.resize(1);
    nodes.push({-1, states.push(State(root)), std::nullopt, Score{}});
    levels[0].queue.push({Rank{}, 0});
    stats.stored = 1;
    int best_parent = -1;
    std::optional<Action> last_action;
    const double start_ms = timer.ms();

    auto explore = [&] {
        for (;;) {
            bool expanded = false;
            for (int d = 0; d < static_cast<int>(levels.size()); ++d) {
                // 上限に達しても、既に保存した最後の層から完成できる解は調べる。
                if (stats.stored == opt.node_cap) {
                    if (static_cast<int>(levels.size()) < opt.depth) return;
                    d = opt.depth - 1;
                }
                for (int count = 0; count < opt.width && !levels[d].queue.empty();) {
                    // 確保済みメモリと要素数から終了時の解放時間を見込み、期限前に探索を止める。
                    // 保存した盤面が多いと、プロセス終了時のメモリ回収（State のデストラクタは呼ばれない）に数百 ms かかる。
                    // 係数は手元（Ryzen 5 PRO 7530U）で測った約 0.3 ms/MB に余裕を足した 0.45 ms/MB。48 は 1 ノードあたりの
                    // ハッシュ表とキューの見積もり（バイト）。見込みは残り時間の半分までに抑える。
                    // State が std::vector 等でヒープを持つと、その分はこの見積もりに入らず期限を越えうる。node_cap / P_NODES を下げるか、State を固定長にする。
                    const double est_mb = (static_cast<double>(states.count) * sizeof(State) +
                                           static_cast<double>(nodes.count) * (sizeof(Node) + 48)) * (1.0 / (1024.0 * 1024.0));
                    if (timer.ms() + std::min((opt.limit_ms - start_ms) * 0.5, est_mb * 0.45) >= opt.limit_ms) return;
                    if (stats.stored == opt.node_cap && d + 1 < opt.depth) break;
                    int parent = levels[d].queue.top().id;
                    levels[d].queue.pop();
                    int sidx = nodes[parent].state_idx;
                    if (sidx < 0) continue; // 同じ key の高得点経路に置き換わった。
                    nodes[parent].state_idx = -1;
                    const State& cur_state = states[sidx]; // Pool は追加しても参照が無効にならない。
                    ++count;
                    ++stats.expanded;
                    expanded = true;
                    generate(cur_state, d + 1, [&](Action action, Key key, Score score, Rank rank) {
                        if (d + 1 == opt.depth) {
                            if (score > best.score) { best.score = score; best_parent = parent; last_action = std::move(action); }
                            return;
                        }
                        if (stats.stored == opt.node_cap) return;
                        if (d + 1 == static_cast<int>(levels.size())) levels.emplace_back();
                        auto [slot_id, fresh] = levels[d + 1].seen.try_insert(key, stats.stored);
                        if (!fresh) {
                            auto& old = nodes[slot_id];
                            if (old.score >= score) { ++stats.dominated; return; }
                            if (old.state_idx >= 0) {
                                if constexpr (std::is_copy_assignable_v<State>) free_states.push_back(old.state_idx);
                                old.state_idx = -1;
                            }
                            slot_id = stats.stored;
                        }
                        int child_s;
                        if constexpr (std::is_copy_assignable_v<State>) {
                            if (!free_states.empty()) { child_s = free_states.back(); free_states.pop_back(); states[child_s] = cur_state; }
                            else child_s = states.push(State(cur_state));
                        } else child_s = states.push(State(cur_state));
                        apply(states[child_s], action, key, score);
                        nodes.push({parent, child_s, std::move(action), score});
                        levels[d + 1].queue.push({rank, stats.stored++});
                    });
                    if constexpr (std::is_copy_assignable_v<State>) free_states.push_back(sidx);
                }
            }
            if (!expanded) return;
        }
    };
    explore();
    if (last_action) {
        best.moves.clear();
        best.moves.push_back(*last_action);
        for (int id = best_parent; id > 0; id = nodes[id].parent) best.moves.push_back(*nodes[id].action);
        std::reverse(best.moves.begin(), best.moves.end());
    }
    return best;
}
} // namespace ahc_chokudai

#endif // AHC_CHOKUDAI_TEMPLATE_CPP
