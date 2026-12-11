// ビームの骨組み。数直線 0..L-1 の上を T 手動き、移ったマスの得点を毎回足す（問題の中身は何でもよい）。
// 入力　L T、続いて L 個の得点（L >= 2）。出力は L（左）と R（右）の T 文字。
// 手元で動かす　g++ -std=c++20 -O2 beam_skeleton.cpp && printf '5 4\n3 1 4 1 5\n' | ./a.out
// 提出するときは、下の #include の行を beam.cpp の中身に置き換える（python3 ahc/templates/scripts/bundle.py --acc acc/cpp/main.cpp ahc/templates/samples/beam_skeleton.cpp -o main.cpp でもよい）。
#include "../beam.cpp"

namespace {
using namespace ahc_beam;
struct State { int pos = 0; long long score = 0; Hash hash = 0; };
struct Move { int dir; long long score; }; // dir は 0 が左、1 が右
}

int main() {
    Timer timer; // 入力を読む前に作る
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    int L, T;
    std::cin >> L >> T;
    std::vector<int> point(L);
    for (int& x : point) std::cin >> x;

    Rng rng;
    Zobrist z(L, 1, rng); // 種類は 1 つ（今いるマス）
    State root;           // 最初の盤面。hash も子と同じ作り方で作る
    root.score = point[0];
    root.hash = z.at(0, 0);

    auto generate = [&](State const& s, int turn, int trace, auto emit) {
        (void)turn; (void)trace;
        for (int d = 0; d < 2; ++d) {
            int v = s.pos + (d ? 1 : -1);
            if (v < 0 || v >= L) continue;
            long long score = s.score + point[v];            // 真の得点
            Hash hash = s.hash ^ z.at(s.pos, 0) ^ z.at(v, 0); // 差分で作る
            emit(double(score), hash, Move{d, score});        // 評価値、次の hash、手
        }
    };
    auto apply = [&](State& s, int turn, auto const& c) {
        (void)turn;
        s.pos += c.move.dir ? 1 : -1;
        s.score = c.move.score;
        s.hash = c.hash;
    };

    std::string answer; // 予備解（探索の前に用意する）。右、左と往復する
    if (L >= 2) for (int t = 0; t < T; ++t) answer += "RL"[t % 2];
    Options opt{.depth = T, .deadline = timer.deadline()};
    auto run = [&](int width) { opt.width = width; return search<Move, double>(root, opt, generate, apply); };
    auto best = try_widths({1, positive_param("WIDTH", 100)}, run);
    if (best.passes > 0) { // 1 回でも完走したときだけ使う
        answer.clear();
        for (auto const& m : best.path) answer += "LR"[m.dir];
    }
    std::cout << answer << '\n';
}
