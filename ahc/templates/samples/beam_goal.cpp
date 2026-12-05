// ビームの例 2　途中で終わる盤面がある問題。問題と入力は goal_problem.hpp（目標マスを全部踏む、手数を最小化）。
// 手元で動かす　g++ -std=c++20 -O2 beam_goal.cpp && ./a.out < inputs/goal.txt
// この例で見せること
//   ・評価値は層ごとに一から -(ここまでの手数 + 残りの見積もり) で計算する。
//   ・見積もりは、良い手（目標を踏む）で必ず下がるように作る。
//   ・全部踏んだ盤面は「何もしない手」を emit して最後の層まで残す。評価値は真の得点 -(手数)。
//   ・depth は予備解の手数にする。それより長い手順は要らないので、層を無駄に増やさない。
//   ・最後の層の 1 位が踏み終えているとは限らないので、答えは頭から検算（simulate）してから使う。
#include "../beam.cpp"
#include "goal_problem.hpp"
#include <bit>
#include <cassert>

namespace {
using namespace ahc_beam;
using namespace goal;
constexpr int STAY = 4; // 何もしない手
struct GoalState { int pos = 0; std::uint64_t left = 0; int moves = 0; Hash hash = 0; }; // left は未訪問の目標の集合
struct GoalMove { int dir; };

// 一番近い未訪問の目標までの距離。
int nearest(int pos, std::uint64_t left) {
    int best = 0;
    for (int i = 0; i < k; ++i) if (left >> i & 1) {
        int d = std::abs(tr[i] - pos / w) + std::abs(tc[i] - pos % w);
        if (!best || d < best) best = d;
    }
    return best;
}
}

int main() {
    Timer timer;
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    if (!read_input()) return 1;
    // hash の乱数表。種類 0 は「今ここにいる」、種類 1 は「まだ踏んでいない目標がある」。
    Rng rng;
    Zobrist z(h * w, 2, rng);
    GoalState root;
    root.left = all_targets();
    root.hash = z.at(0, 0);
    for (int i = 0; i < k; ++i) root.hash ^= z.at(tr[i] * w + tc[i], 1);
    auto full_hash = [&](const GoalState& s) { // デバッグ用。差分で作った hash と照合する
        Hash x = z.at(s.pos, 0);
        for (int i = 0; i < k; ++i) if (s.left >> i & 1) x ^= z.at(tr[i] * w + tc[i], 1);
        return x;
    };
    std::vector<int> fallback = greedy(); // 予備解。この手数を depth にする

    // 残りの見積もり = 一番近い目標までの距離 + W1 × 残りの目標の数。
    // 目標を踏むと「一番近い目標」が遠くへ移って距離が増える。W1 をその増え方より大きくしておかないと、
    // 踏むと評価が下がり、ビームが目標の手前で足踏みする。既定値 H + W は距離の最大値より大きい。
    // W1 は正の値にする。最後の層で踏み残した盤面の評価値が、予備解の -(手数) より小さくなるようにするため。
    const double weight = param("W1", h + w);
    auto generate = [&](GoalState const& s, int, int, auto emit) {
        if (!s.left) { // 全部踏んだ。何もしない手で最後の層まで残す。評価値は真の得点
            emit(-double(s.moves), s.hash, GoalMove{STAY});
            return;
        }
        for (int d = 0; d < 4; ++d) {
            int v = move_to(s.pos, d);
            if (v < 0) continue;
            std::uint64_t left = s.left;
            Hash hash = s.hash ^ z.at(s.pos, 0) ^ z.at(v, 0);
            if (target_at[v] >= 0 && (left >> target_at[v] & 1)) {
                left &= ~(1ULL << target_at[v]);
                hash ^= z.at(v, 1);
            }
            // 層ごとに一から計算する。親の評価値には足し込まない。
            emit(-(s.moves + 1 + nearest(v, left) + weight * std::popcount(left)), hash, GoalMove{d});
        }
    };
    auto apply = [&](GoalState& s, int, Candidate<GoalMove, double> const& c) {
        if (c.move.dir == STAY) return; // 盤面も hash も親のまま
        int v = move_to(s.pos, c.move.dir);
        if (target_at[v] >= 0) s.left &= ~(1ULL << target_at[v]);
        s.pos = v;
        ++s.moves;
        s.hash = c.hash;
        assert(s.hash == full_hash(s)); // 確かめ終わったら消してよい（毎回 O(K)）
    };

    // 最後の層では、踏み終えた盤面の評価値は -(手数) ちょうど、踏み残した盤面は見積もりの分だけ小さい。
    // それでも最後の層の 1 位が踏み終えているとは限らないので、答えは頭から検算してから使う。
    Options opt{.depth = static_cast<int>(fallback.size()), .deadline = timer.deadline()};
    auto run = [&](int width) { opt.width = width; return search<GoalMove, double>(root, opt, generate, apply); };
    auto best = try_widths<GoalMove, double>({1, positive_param("WIDTH", 200)}, run);
    std::vector<int> path, answer = fallback;
    for (auto m : best.path) if (m.dir != STAY) path.push_back(m.dir); // 何もしない手は出力しない
    if (best.passes > 0 && simulate(path) == static_cast<int>(path.size()) && path.size() < answer.size()) answer = path;
    print_moves(answer);
    if (param("STATS", 0)) std::cerr << "fallback=" << fallback.size() << " answer=" << answer.size() << '\n';
}
