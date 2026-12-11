// AHC002 の例 3　何もしない手を使わず、途中の盤面のうち真の得点が最良のものを保存して答えにする。
// 入力　si sj、続いて 50 行のタイル番号、50 行の得点（公式ツールの in/0000.txt など）。出力は UDLR の文字列。
// 手元で動かす　g++ -std=c++20 -O2 beam_ahc002_trace.cpp && ./a.out < 0000.txt
// 提出するときは、下の #include の行を beam.cpp の中身に置き換える（python3 ahc/templates/scripts/bundle.py --acc acc/cpp/main.cpp ahc/templates/samples/beam_ahc002_trace.cpp -o main.cpp でもよい）。
#include "../beam.cpp"

namespace {
using namespace ahc_beam;
constexpr int N = 50;
struct PathState { int pos = 0; long long score = 0; Hash hash = 0; std::bitset<N * N> passed; };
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
    Zobrist z(N * N, 2, rng);
    PathState root;
    root.pos = si * N + sj;
    root.score = point[root.pos];
    root.passed.set(tile[root.pos]);
    root.hash = z.at(root.pos, 0) ^ z.at(tile[root.pos], 1);

    // これまでに見た中で真の得点が最良の盤面。trace は親の盤面、last は親から打った最後の手。
    struct Saved { long long score = -1; int trace = 0; PathMove last{}; };
    Saved saved;
    constexpr int dr[] = {-1, 1, 0, 0}, dc[] = {0, 0, -1, 1};
    auto generate = [&](PathState const& s, int, int trace, auto emit) {
        for (int d = 0; d < 4; ++d) {
            int r = s.pos / N + dr[d], c = s.pos % N + dc[d];
            if (r < 0 || r >= N || c < 0 || c >= N) continue;
            int v = r * N + c;
            if (s.passed[tile[v]]) continue;
            long long score = s.score + point[v];
            Hash hash = s.hash ^ z.at(s.pos, 0) ^ z.at(v, 0) ^ z.at(tile[v], 1);
            PathMove move{d, v, score};
            if (score > saved.score) saved = {score, trace, move};
            emit(double(score), hash, move);
        }
    };
    auto apply = [&](PathState& s, int, auto const& c) {
        s.pos = c.move.pos; s.score = c.move.score; s.hash = c.hash; s.passed.set(tile[s.pos]);
    };

    std::string answer;
    long long answer_score = root.score; // 0 手の答え
    Options opt{.depth = N * N, .deadline = timer.deadline()};
    auto run = [&](int width) {
        saved = Saved{};
        opt.width = width;
        auto r = search<PathMove, double>(root, opt, generate, apply);
        if (saved.score > answer_score) { // restore は search の結果の history を使うので、ここで行う
            auto path = r.restore(saved.trace);
            path.push_back(saved.last);
            answer.clear();
            for (auto const& m : path) answer += "UDLR"[m.dir];
            answer_score = saved.score;
        }
        return r;
    };
    try_widths({1, positive_param("WIDTH", 1000)}, run);
    std::cout << answer << '\n';
    if (param("STATS", 0)) std::cerr << "score=" << answer_score << '\n';
}
