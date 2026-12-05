// 2 つのテンプレートを 1 つのファイルで使う例　ビームで手順を作り、残り時間で手順を山登りで縮める。
// 問題と入力は goal_problem.hpp（beam_goal.cpp と同じ問題）。
// 手元で動かす　g++ -std=c++20 -O2 beam_then_climb.cpp && ./a.out < inputs/goal.txt
// この例で見せること
//   ・beam.cpp と sa.cpp を両方貼るときは、どちらにも Timer、Rng、param があるので using namespace を片方だけにする。
//     ここではビーム側だけ using し、焼きなまし側は ahc_sa:: を付けて呼ぶ。
//   ・時間を分ける。ビームは deadline(1000) で 1000 ms まで、山登りは残りを使う。
//   ・tuned(期限, 0, 0) で温度 0 にすると、悪化する手を受理しない山登りになる。
#include "../beam.cpp"
#include "../sa.cpp"
#include "goal_problem.hpp"
#include <bit>

namespace {
using namespace ahc_beam; // ahc_sa は名前空間付きで呼ぶ
using namespace goal;
constexpr int STAY = 4;
struct GoalState { int pos = 0; std::uint64_t left = 0; int moves = 0; Hash hash = 0; };
struct GoalMove { int dir; };
int nearest(int pos, std::uint64_t left) {
    int best = 0;
    for (int i = 0; i < k; ++i) if (left >> i & 1) {
        int d = std::abs(tr[i] - pos / w) + std::abs(tc[i] - pos % w);
        if (!best || d < best) best = d;
    }
    return best;
}

// beam_goal.cpp と同じビーム（説明はそちら）。手順を返す。
std::vector<int> beam(const Timer& timer, double limit_ms) {
    Rng rng;
    Zobrist z(h * w, 2, rng);
    GoalState root;
    root.left = all_targets();
    root.hash = z.at(0, 0);
    for (int i = 0; i < k; ++i) root.hash ^= z.at(tr[i] * w + tc[i], 1);
    std::vector<int> fallback = greedy();
    const double weight = param("W1", h + w);
    auto generate = [&](GoalState const& s, int, int, auto emit) {
        if (!s.left) { emit(-double(s.moves), s.hash, GoalMove{STAY}); return; }
        for (int d = 0; d < 4; ++d) {
            int v = move_to(s.pos, d);
            if (v < 0) continue;
            std::uint64_t left = s.left;
            Hash hash = s.hash ^ z.at(s.pos, 0) ^ z.at(v, 0);
            if (target_at[v] >= 0 && (left >> target_at[v] & 1)) { left &= ~(1ULL << target_at[v]); hash ^= z.at(v, 1); }
            emit(-(s.moves + 1 + nearest(v, left) + weight * std::popcount(left)), hash, GoalMove{d});
        }
    };
    auto apply = [&](GoalState& s, int, Candidate<GoalMove, double> const& c) {
        if (c.move.dir == STAY) return;
        int v = move_to(s.pos, c.move.dir);
        if (target_at[v] >= 0) s.left &= ~(1ULL << target_at[v]);
        s.pos = v; ++s.moves; s.hash = c.hash;
    };
    Options opt{.depth = static_cast<int>(fallback.size()), .deadline = timer.deadline(limit_ms)};
    auto run = [&](int width) { opt.width = width; return search<GoalMove, double>(root, opt, generate, apply); };
    auto best = try_widths<GoalMove, double>({1, positive_param("WIDTH", 200)}, run);
    std::vector<int> path;
    for (auto m : best.path) if (m.dir != STAY) path.push_back(m.dir); // 何もしない手は出力しない
    // 検算して、踏み終えていて予備解より短いときだけ使う。
    if (best.passes > 0 && simulate(path) == static_cast<int>(path.size()) && path.size() < fallback.size()) return path;
    return fallback;
}
}

int main() {
    Timer timer;               // ビーム用（ahc_beam::Timer）
    ahc_sa::Timer sa_timer;    // 山登り用。同時に作るので、どちらも入力前からの経過時間になる
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    if (!read_input()) return 1;

    // 時間の分け方。全体の期限は cfg.limit_ms（P_TL で変えられる）、ビームはそのうち BEAM_TL ms まで。
    auto cfg = ahc_sa::tuned(2000 - ahc_sa::time_reserve_ms, 0, 0);
    std::vector<int> seq = beam(timer, std::min(param("BEAM_TL", 1000), cfg.limit_ms));
    const int from_beam = static_cast<int>(seq.size());
    std::vector<int> best = seq; // P_T0 などで温度を正にすると悪化も受理するので、最良を別に保存する

    // 山登り。近傍は 2 手の入れ替え・1 手の削除・逆向きの 2 手の削除・1 手の変更。
    // 頭から検算して、全部踏めていて手数が増えなければ採用する（温度 0 なので悪化は受理しない）。
    ahc_sa::Rng rng;
    if (seq.size() >= 2) ahc_sa::anneal(sa_timer, cfg, [&](double t) {
        int n = static_cast<int>(seq.size());
        if (n < 2) return;
        auto saved = seq;
        auto kind = ahc_sa::weighted_index(rng, std::array<unsigned, 4>{3, 2, 3, 2});
        if (kind == 0) {        // 近い 2 手の入れ替え
            int i = rng.index(n - 1), j = std::min(n - 1, i + 1 + rng.index(8));
            std::swap(seq[i], seq[j]);
        } else if (kind == 1) { // 1 手の削除
            seq.erase(seq.begin() + rng.index(n));
        } else if (kind == 2) { // 逆向きの 2 手（U と D、L と R）の削除
            int i = rng.index(n), j = rng.index(n);
            if (i == j || seq[j] != (seq[i] ^ 1)) return;
            seq.erase(seq.begin() + std::max(i, j));
            seq.erase(seq.begin() + std::min(i, j));
        } else {                // 1 手の変更
            seq[rng.index(n)] = rng.index(4);
        }
        int used = simulate(seq); // 全部踏み終えた手数。違法なら -1
        if (used < 0 || !ahc_sa::accept(n - used, t, rng)) { seq = std::move(saved); return; }
        seq.resize(used); // 全部踏んだ後の手は要らない
        if (seq.size() < best.size()) best = seq;
    });

    if (param("CHECK", 0) && simulate(best) != static_cast<int>(best.size())) return 2; // P_CHECK=1 で検算する
    print_moves(best);
    if (param("STATS", 0)) std::cerr << "beam=" << from_beam << " climb=" << best.size() << '\n';
}
