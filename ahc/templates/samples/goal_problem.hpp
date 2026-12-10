// 例題「目標を全部踏む」の共通部分。beam_goal.cpp、sa_sequence.cpp、beam_then_climb.cpp が使う。
// 入力　H W K、続いて K 行の目標マス r c（(0,0) 以外、重複なし、K <= 64）。入力例は inputs/goal.txt。
// (0,0) から上下左右に動き、目標マスを全部踏む。盤の外には出られない。手数を最小化する。出力は UDLR の文字列。
#ifndef AHC_GOAL_PROBLEM_HPP
#define AHC_GOAL_PROBLEM_HPP
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace goal {
inline int h, w, k;
inline std::vector<int> target_at; // マスごとの目標番号。目標でなければ -1
inline std::vector<int> tr, tc;    // 目標の行と列

inline std::uint64_t all_targets() { return k == 64 ? ~0ULL : (1ULL << k) - 1; }
inline bool read_input() {
    if (!(std::cin >> h >> w >> k) || h < 1 || w < 1 || k < 0 || k > 64) return false;
    if (1LL * h * w > 1000000) return false;
    target_at.assign(h * w, -1);
    tr.resize(k); tc.resize(k);
    for (int i = 0; i < k; ++i) {
        if (!(std::cin >> tr[i] >> tc[i])) return false;
        if (tr[i] < 0 || tr[i] >= h || tc[i] < 0 || tc[i] >= w) return false; // 盤の外
        int cell = tr[i] * w + tc[i];
        if (cell == 0 || target_at[cell] >= 0) return false;                  // (0,0) か重複
        target_at[cell] = i;
    }
    return true;
}
// pos から向き d（0:U 1:D 2:L 3:R）へ 1 マス動いた先。盤の外なら -1。
inline int move_to(int pos, int d) {
    constexpr int dr[] = {-1, 1, 0, 0}, dc[] = {0, 0, -1, 1};
    int r = pos / w + dr[d], c = pos % w + dc[d];
    return r < 0 || r >= h || c < 0 || c >= w ? -1 : r * w + c;
}
// 手順を頭から試し、全部踏み終わった手数を返す。盤外に出る、または踏み残したら -1。
inline int simulate(const std::vector<int>& dirs) {
    int pos = 0;
    std::uint64_t left = all_targets();
    if (!left) return 0;
    for (int i = 0; i < static_cast<int>(dirs.size()); ++i) {
        pos = move_to(pos, dirs[i]);
        if (pos < 0) return -1;
        if (target_at[pos] >= 0) left &= ~(1ULL << target_at[pos]);
        if (!left) return i + 1;
    }
    return -1;
}
// 予備解。一番近い目標へ、縦に動いてから横に動くことを繰り返す。
inline std::vector<int> greedy() {
    std::vector<int> dirs;
    int pos = 0;
    std::uint64_t left = all_targets();
    while (left) {
        int best = -1, dist = 1 << 30;
        for (int i = 0; i < k; ++i) if (left >> i & 1) {
            int d = std::abs(tr[i] - pos / w) + std::abs(tc[i] - pos % w);
            if (d < dist) { dist = d; best = i; }
        }
        while (pos != tr[best] * w + tc[best]) {
            int d = pos / w > tr[best] ? 0 : pos / w < tr[best] ? 1 : pos % w > tc[best] ? 2 : 3;
            pos = move_to(pos, d);
            dirs.push_back(d);
            if (target_at[pos] >= 0) left &= ~(1ULL << target_at[pos]);
        }
    }
    return dirs;
}
inline void print_moves(const std::vector<int>& dirs) {
    for (int d : dirs) std::cout << "UDLR"[d];
    std::cout << '\n';
}
} // namespace goal
#endif // AHC_GOAL_PROBLEM_HPP
