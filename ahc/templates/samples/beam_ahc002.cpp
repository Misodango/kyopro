// AHC002 の例 1　評価値 = 真の得点。手数が決まっていない問題なので、行き止まりの盤面は「何もしない手」で残す。
// 入力　si sj、続いて 50 行のタイル番号、50 行の得点（公式ツールの in/0000.txt など）。出力は UDLR の文字列。
// 手元で動かす　g++ -std=c++20 -O2 beam_ahc002.cpp && ./a.out < 0000.txt
// 提出するときは、下の #include の行を beam.cpp の中身に置き換える（python3 ahc/templates/scripts/bundle.py --acc acc/cpp/main.cpp ahc/templates/samples/beam_ahc002.cpp -o main.cpp でもよい）。
#include "../beam.cpp"

namespace {
using namespace ahc_beam;
constexpr int N = 50, STOP = -1; // STOP は何もしない手の dir
// 盤面。passed は通ったタイルの集合（マス番号ではなくタイル番号で引く）。
struct PathState { int pos = 0; long long score = 0; Hash hash = 0; std::bitset<N * N> passed; };
// 1 手。向き（0..3 が UDLR、出力用）、移った先のマス、移った後の真の得点（apply 用）。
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

    // hash の乱数表。種類 0 は「今いるマス」（cell はマス番号）、種類 1 は「通ったタイル」（cell はタイル番号）。
    Rng rng;
    Zobrist z(N * N, 2, rng);
    PathState root;
    root.pos = si * N + sj;
    root.score = point[root.pos];
    root.passed.set(tile[root.pos]); // 最初のマスのタイルも通った扱いにする
    root.hash = z.at(root.pos, 0) ^ z.at(tile[root.pos], 1); // 子と同じ作り方

    constexpr int dr[] = {-1, 1, 0, 0}, dc[] = {0, 0, -1, 1};
    auto generate = [&](PathState const& s, int, int, auto emit) {
        bool moved = false;
        for (int d = 0; d < 4; ++d) {
            int r = s.pos / N + dr[d], c = s.pos % N + dc[d];
            if (r < 0 || r >= N || c < 0 || c >= N) continue;
            int v = r * N + c;
            if (s.passed[tile[v]]) continue;
            long long score = s.score + point[v];
            Hash hash = s.hash ^ z.at(s.pos, 0) ^ z.at(v, 0) ^ z.at(tile[v], 1);
            emit(double(score), hash, PathMove{d, v, score}); // 評価値 = 真の得点
            moved = true;
        }
        // 行き止まり。何もしない手で最後の層まで残す。評価値は真の得点、hash は親のまま。
        if (!moved) emit(double(s.score), s.hash, PathMove{STOP, s.pos, s.score});
    };
    auto apply = [&](PathState& s, int, auto const& c) {
        if (c.move.dir == STOP) return; // 盤面も hash も親のまま
        s.pos = c.move.pos;
        s.score = c.move.score;
        s.hash = c.hash;
        s.passed.set(tile[s.pos]);
    };

    // 予備解（探索の前に用意する）。得点の大きい隣へ進めるだけ進む。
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

    // depth は手数の上限。何手で止まってもよいので N * N にする（止まった盤面は何もしない手で残る）。
    Options opt{.depth = N * N, .deadline = timer.deadline()};
    auto run = [&](int width) { opt.width = width; return search<PathMove, double>(root, opt, generate, apply); };
    auto best = try_widths({1, positive_param("WIDTH", 1000)}, run);
    if (best.passes > 0 && *best.best_rank > fallback) { // 最後の層の評価値は真の得点
        answer.clear();
        for (auto const& m : best.path) if (m.dir != STOP) answer += "UDLR"[m.dir];
    }
    std::cout << answer << '\n';
    if (param("STATS", 0)) std::cerr << "passes=" << best.passes << " width=" << best.best_width << " score=" << (best.best_rank ? *best.best_rank : -1) << " fallback=" << fallback << '\n';
}
