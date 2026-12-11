// AHC002 の例 2　例 1 に「まっすぐ進んだら評価値を下げる」罰を足す。評価値（探索の並べ替え用）と真の得点を分けて持つ。
// 罰はまっすぐ進むたびに W1 × 10 ずつたまる。罰は評価値だけに入れ、真の得点（出力の得点）には入れない。
// 入力　si sj、続いて 50 行のタイル番号、50 行の得点（公式ツールの in/0000.txt など）。出力は UDLR の文字列。
// 手元で動かす　g++ -std=c++20 -O2 beam_ahc002_penalty.cpp && ./a.out < 0000.txt
// 提出するときは、下の #include の行を beam.cpp の中身に置き換える（python3 ahc/templates/scripts/bundle.py --acc acc/cpp/main.cpp ahc/templates/samples/beam_ahc002_penalty.cpp -o main.cpp でもよい）。
#include "../beam.cpp"

namespace {
using namespace ahc_beam;
constexpr int N = 50, STOP = -1; // STOP は何もしない手の dir
// 盤面。score は真の得点、straight はまっすぐ進んだ回数（罰の元）。評価値は State に持たない。
struct PathState { int pos = 0, prev = -1, straight = 0; long long score = 0; Hash hash = 0; std::bitset<N * N> passed; };
// 1 手。向き、移った先のマス、移った後の真の得点（apply 用）。
struct PathMove { int dir, pos; long long score; };
}

int main() {
    Timer timer;
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    int si, sj;
    std::cin >> si >> sj;
    std::vector<int> tile(N * N), point(N * N);
    for (int& x : tile) std::cin >> x;
    for (int& x : point) std::cin >> x;

    Rng rng;
    Zobrist z(N * N, 2, rng); // 種類 0 は今いるマス（マス番号）、種類 1 は通ったタイル（タイル番号）
    PathState root;
    root.pos = si * N + sj;
    root.score = point[root.pos];
    root.passed.set(tile[root.pos]);
    root.hash = z.at(root.pos, 0) ^ z.at(tile[root.pos], 1);

    const double penalty = param("W1", 9.2486) * 10; // まっすぐ 1 回あたりの罰
    constexpr int depth = N * N;
    // 評価値 = 真の得点 - 罰の合計。最後の層だけは真の得点そのもの。
    auto rank_of = [&](long long score, int straight, int turn) {
        return turn == depth ? double(score) : score - penalty * straight;
    };
    constexpr int dr[] = {-1, 1, 0, 0}, dc[] = {0, 0, -1, 1};
    auto generate = [&](PathState const& s, int turn, int, auto emit) {
        bool moved = false;
        for (int d = 0; d < 4; ++d) {
            int r = s.pos / N + dr[d], c = s.pos % N + dc[d];
            if (r < 0 || r >= N || c < 0 || c >= N) continue;
            int v = r * N + c;
            if (s.passed[tile[v]]) continue;
            long long score = s.score + point[v];                   // 真の得点（罰は入れない）
            int straight = s.straight + (d == s.prev ? 1 : 0);
            Hash hash = s.hash ^ z.at(s.pos, 0) ^ z.at(v, 0) ^ z.at(tile[v], 1);
            emit(rank_of(score, straight, turn), hash, PathMove{d, v, score});
            moved = true;
        }
        if (!moved) emit(rank_of(s.score, s.straight, turn), s.hash, PathMove{STOP, s.pos, s.score});
    };
    auto apply = [&](PathState& s, int, auto const& c) {
        if (c.move.dir == STOP) return;
        if (c.move.dir == s.prev) ++s.straight;
        s.prev = c.move.dir;
        s.pos = c.move.pos;
        s.score = c.move.score; // c.rank ではない。c.rank には罰が入っている
        s.hash = c.hash;
        s.passed.set(tile[s.pos]);
    };

    std::string answer;
    long long fallback = point[root.pos];
    {
        PathState g = root;
        for (;;) {
            int bd = -1, bv = -1;
            for (int d = 0; d < 4; ++d) {
                int r = g.pos / N + dr[d], c = g.pos % N + dc[d];
                if (r < 0 || r >= N || c < 0 || c >= N || g.passed[tile[r * N + c]]) continue;
                if (bd < 0 || point[r * N + c] > point[bv]) { bd = d; bv = r * N + c; }
            }
            if (bd < 0) break;
            answer += "UDLR"[bd];
            g.pos = bv; g.passed.set(tile[bv]); fallback += point[bv];
        }
    }

    Options opt{.depth = depth, .deadline = timer.deadline()};
    auto run = [&](int width) { opt.width = width; return search<PathMove, double>(root, opt, generate, apply); };
    auto best = try_widths({1, positive_param("WIDTH", 1000)}, run);
    if (best.passes > 0 && *best.best_rank > fallback) { // 最後の層の評価値は真の得点
        answer.clear();
        for (auto const& m : best.path) if (m.dir != STOP) answer += "UDLR"[m.dir];
    }
    std::cout << answer << '\n';
    if (param("STATS", 0)) std::cerr << "passes=" << best.passes << " width=" << best.best_width << " score=" << (best.best_rank ? *best.best_rank : -1) << " fallback=" << fallback << '\n';
}
