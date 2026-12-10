// ビームの例 1　手数が決まっている問題。
// 入力　H W T、続いて H×W 個の得点（2 <= H*W <= 400）。入力例は inputs/grid.txt。
// (0,0) から上下左右に T 手動き、初めて訪れたマスの得点を集める。出力は UDLR の T 文字。
// 手元で動かす　g++ -std=c++20 -O2 beam_grid.cpp && ./a.out < inputs/grid.txt
// 提出するときは、下の #include の行を beam.cpp の中身に置き換える（python3 ahc/templates/scripts/bundle.py --acc acc/cpp/main.cpp ahc/templates/samples/beam_grid.cpp -o main.cpp でもよい）。
#include "../beam.cpp"

namespace {
using namespace ahc_beam;
// 盤面。今いるマス、得点、hash、訪れたマスの集合。
struct GridState { int pos = 0; long long score = 0; Hash hash = 0; std::bitset<400> visited; };
// 1 手。向き（出力用）、移った先のマス、移った後の得点（apply 用）。
struct GridMove { int dir, pos; long long score; };
}
int main() {
    Timer timer; // 入力・初期解・探索で同じ時計を使う
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    int h, w, steps;
    if (!(std::cin >> h >> w >> steps) || h <= 0 || w <= 0 || steps < 0 || 1LL*h*w < 2 || 1LL*h*w > 400) return 1;
    int n = h*w;
    std::vector<int> points(n);
    for (int& x : points) if (!(std::cin >> x)) return 1;
    // hash の乱数表。種類 0 は「今ここにいる」、種類 1 は「訪れた」。
    Rng rng;
    Zobrist z(n, 2, rng);
    GridState root;
    root.visited.set(0);
    root.score = points[0];
    root.hash = z.at(0, 0) ^ z.at(0, 1);
    const double weight = param("W1", 1.0);
    // 打てる手ごとに emit(評価値, 次の hash, 手)。盤面はコピーせず、差分だけ計算する。
    auto generate = [&](GridState const& s, int turn, int, auto emit) {
        constexpr int dr[] = {-1,1,0,0}, dc[] = {0,0,-1,1};
        for (int d = 0; d < 4; ++d) {
            int r = s.pos/w + dr[d], c = s.pos%w + dc[d];
            if (r < 0 || r >= h || c < 0 || c >= w) continue;
            int v = r*w + c;
            bool fresh = !s.visited[v];
            long long score = s.score + (fresh ? points[v] : 0);
            Hash hash = s.hash ^ z.at(s.pos, 0) ^ z.at(v, 0) ^ (fresh ? z.at(v, 1) : 0);
            // 評価値は層ごとに一から計算する。途中の層では「得点 + 出口の数 × W1」、最後の層では真の得点。
            int exits = 0;
            for (int e = 0; e < 4; ++e) {
                int nr = r+dr[e], nc = c+dc[e];
                if (nr >= 0 && nr < h && nc >= 0 && nc < w && !s.visited[nr*w+nc]) ++exits;
            }
            emit(score + (turn == steps ? 0 : weight * exits), hash, GridMove{d, v, score});
        }
    };
    // s は親のコピー。採用された候補の手だけをかける。
    auto apply = [](GridState& s, int, Candidate<GridMove,double> const& c) {
        s.pos = c.move.pos; s.score = c.move.score; s.hash = c.hash; s.visited.set(s.pos);
    };
    // 探索が完走しなかった場合にも出せる合法解を、最初に用意する（隣のマスと往復）。
    int outward = w > 1 ? 3 : 1, neighbor = w > 1 ? 1 : w;
    std::string answer;
    for (int t = 0; t < steps; ++t) answer += "UDLR"[(t % 2) ? (outward ^ 1) : outward];
    long long fallback = root.score + (steps ? points[neighbor] : 0);
    // 幅 1 → 幅 WIDTH の順に探索する。広い幅が時間切れになっても、幅 1 の答えが残る。
    Options opt{.depth=steps, .deadline=timer.deadline()};
    auto run = [&](int width) { opt.width = width; return search<GridMove,double>(root, opt, generate, apply); };
    auto best = try_widths<GridMove,double>({1, positive_param("WIDTH", 500)}, run);
    if (best.best_rank && *best.best_rank > fallback) { // 最後の層の評価値は真の得点
        answer.clear();
        for (auto move : best.path) answer += "UDLR"[move.dir];
    }
    std::cout << answer << '\n';
}
