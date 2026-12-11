// 出典 https://github.com/Misodango/kyopro/blob/main/ahc/httf2027-final-ref/ahc002_beam_answer.cpp
// AHC002 Walking on Tiles のビームサーチ解答。templates/beam.cpp を使う。
// 手元で動かす　g++ -std=c++20 -O2 -I ../templates ahc002_beam_answer.cpp && ./a.out < ~/kyopro/ahc002/a/tools/in/0000.txt
// 提出するときは、下の #include の行を beam.cpp の中身に置き換える（../templates/scripts/bundle.py を使う。README.md に手順）。
// この解答で見せること
//   ・同じタイルは 2 回踏めないので、盤面は「今いるマス + 踏んだタイルの集合」。hash もこの 2 つから作る。
//   ・行き止まりで手順が終わる。行き止まりの盤面は「何もしない手」(STAY) で最後の層まで残す。
//   ・層ごとの手数は全盤面で同じなので（STAY で残った盤面は除く）、評価値は真の得点をそのまま使える。
//   ・同じマスにいる盤面は 2 個までしか残さない（EndpointDiversity）。似た盤面で幅が埋まると、
//     全部が同じ袋小路に入って手順が短く終わる。同じ幅 1000 で比べると、hash の重複除去だけより得点が 2 割ほど高い。
//   ・depth は「タイルの数 - 1」。初期位置のタイルは踏んであるので、これより長い手順はない。
#include "beam.cpp"

namespace {
using namespace ahc_beam;
constexpr int N = 50, STAY = 4; // STAY は何もしない手
constexpr int di[] = {-1, 1, 0, 0}, dj[] = {0, 0, -1, 1}; // U D L R の順
int tile[N * N], point[N * N]; // マス i * N + j のタイル番号と数値
// 盤面。今いるマス、ここまでの得点、hash、踏んだタイルの集合（タイル番号で引く）。
struct State { int pos = 0, score = 0; Hash hash = 0; std::bitset<N * N> used; };
// 1 手。向き（出力用）、動いた先のマス（同じマスの盤面を数えるのに使う）、動いた後の得点（apply で写す）。
struct Move { int dir, pos, score; };

// pos から d の向きに 1 歩動いた先のマス。盤の外なら -1。
int step(int pos, int d) {
    int i = pos / N + di[d], j = pos % N + dj[d];
    return 0 <= i && i < N && 0 <= j && j < N ? i * N + j : -1;
}
// 出力する手順を頭から打ち直して得点を返す。同じタイルを 2 回踏む・盤の外に出るなら -1。
int simulate(int start, std::string const& path) {
    std::bitset<N * N> used;
    int pos = start, score = point[pos];
    used.set(tile[pos]);
    for (char ch : path) {
        int v = step(pos, static_cast<int>(std::string_view("UDLR").find(ch)));
        if (v < 0 || used[tile[v]]) return -1;
        used.set(tile[v]);
        score += point[v];
        pos = v;
    }
    return score;
}
}

int main() {
    Timer timer; // 入力を読む前に作る
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    int si, sj, tiles = 0;
    std::cin >> si >> sj;
    for (int& t : tile) { std::cin >> t; tiles = std::max(tiles, t + 1); }
    for (int& p : point) std::cin >> p;

    // hash の乱数表。種類 0 は「今ここにいる」（マス番号）、種類 1 は「踏んだ」（タイル番号）。
    Rng rng;
    Zobrist z(N * N, 2, rng);
    State root;
    root.pos = si * N + sj;
    root.score = point[root.pos];
    root.used.set(tile[root.pos]);
    root.hash = z.at(root.pos, 0) ^ z.at(tile[root.pos], 1);

    // 踏んでいないタイルの隣へ動く手を全部 emit する。評価値は動いた後の真の得点。
    auto generate = [&](State const& s, int, int, auto emit) {
        bool moved = false;
        for (int d = 0; d < 4; ++d) {
            int v = step(s.pos, d);
            if (v < 0 || s.used[tile[v]]) continue;
            int score = s.score + point[v];
            emit(score, s.hash ^ z.at(s.pos, 0) ^ z.at(v, 0) ^ z.at(tile[v], 1), Move{d, v, score});
            moved = true;
        }
        // 行き止まり。何もしない手を 1 つ出さないと、この盤面は次の層で消える。
        if (!moved) emit(s.score, s.hash, Move{STAY, s.pos, s.score});
    };
    // s は親のコピー。STAY なら盤面も hash も親のまま。
    auto apply = [](State& s, int, auto const& c) {
        if (c.move.dir == STAY) return;
        s.pos = c.move.pos;
        s.used.set(tile[s.pos]);
        s.score = c.move.score;
        s.hash = c.hash;
    };

    // 予備解は「動かない」（空の手順）。初期位置の数値だけが得点になる。
    std::string answer;
    // 期限の 100ms 前に幅 1 に絞って最後の層まで進める（STAY の層が多いので、既定の 20ms より余裕を持たせる）。
    Options opt{.depth = positive_param("DEPTH", tiles - 1), .deadline = timer.deadline(),
                .finish_margin = std::chrono::milliseconds(100)};
    EndpointDiversity<2> diversity(N * N); // 終点（今いるマス）ごとに、hash の違う盤面を 2 個まで残す
    auto run = [&](int width) {
        opt.width = width;
        auto admit = diversity.admission([](auto const& c) { return c.move.pos; }); // 探索ごとに作り直す
        return search<Move, int>(root, opt, generate, apply, HigherRank{}, admit);
    };
    auto best = try_widths({1, positive_param("WIDTH", 2000)}, run);
    std::string path;
    for (auto m : best.path) if (m.dir != STAY) path += "UDLR"[m.dir]; // 何もしない手は出力しない
    // 頭から打ち直して確かめる。評価値は真の得点なので一致するはず。違えば generate か apply に誤りがある。
    int score = simulate(root.pos, path);
    if (best.passes > 0 && score == *best.best_rank) answer = path;
    if (param("STATS", 0))
        std::cerr << "width=" << best.best_width << " passes=" << best.passes << " rank=" << best.best_rank.value_or(-1)
                  << " simulate=" << score << " len=" << path.size() << " tiles=" << tiles << " ms=" << timer.ms() << '\n';
    std::cout << answer << '\n';
}
