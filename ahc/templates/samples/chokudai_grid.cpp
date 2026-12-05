// Chokudai 探索の例　手数が決まっている問題（beam_grid.cpp と同じ問題）。
// 手元で動かす　g++ -std=c++20 -O2 chokudai_grid.cpp && ./a.out < inputs/grid.txt
#include "../chokudai.cpp"

// 【問題ごと】例題は H W T と H×W 個の整数。2 <= H*W <= 400。左上から上下左右に T 手動く。
// 初めて踏んだマスの合計を最大化する。出力は UDLR の T 文字。
int main() {
    namespace cd = ahc_chokudai;
    cd::Timer timer;
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    int h, w, turns;
    if (!(std::cin >> h >> w >> turns) || h < 1 || w < 1 || turns < 0 || 1LL*h*w < 2 || 1LL*h*w > 400) return 1;
    const int n = h*w;
    std::vector<int> points(n);
    for (int& value : points) if (!(std::cin >> value)) return 1;
    std::vector<cd::Key> place(n), visit(n);
    auto random = [x = cd::Key{88172645463325252ULL}]() mutable { x ^= x << 13; x ^= x >> 7; return x ^= x << 17; };
    for (int i = 0; i < n; ++i) { place[i] = random(); visit[i] = random(); }
    auto neighbor = [&](int pos, int d) {
        constexpr int dr[] = {-1, 1, 0, 0}, dc[] = {0, 0, -1, 1};
        int r = pos / w + dr[d], c = pos % w + dc[d];
        return r < 0 || r >= h || c < 0 || c >= w ? -1 : r*w + c;
    };
    // 【問題ごと】初期状態と完成済みの予備解を作る。例では隣のマスと往復する。
    struct Grid { int pos; cd::Key key; long long score; std::bitset<400> seen; };
    Grid root{0, place[0] ^ visit[0], points[0], {}};
    root.seen.set(0);
    int outward = w > 1 ? 3 : 1;
    cd::Answer<int, long long> fallback{{}, root.score + (turns ? points[neighbor(0, outward)] : 0)};
    for (int t = 0; t < turns; ++t) fallback.moves.push_back(t % 2 ? outward ^ 1 : outward);
    // 【問題ごと】候補の点差・key・優先度を計算する。盤面コピーは重複を除いた後で行う。
    auto generate = [&](const Grid& s, int, auto emit) {
        for (int d = 0; d < 4; ++d) {
            int v = neighbor(s.pos, d);
            if (v < 0) continue;
            bool fresh = !s.seen[v];
            auto score = s.score + (fresh ? points[v] : 0);
            auto key = s.key ^ place[s.pos] ^ place[v] ^ (fresh ? visit[v] : 0);
            emit(d, key, score, score);
        }
    };
    // 【問題ごと】採用した行動を反映する。例題の同一性は「現在地と既訪問集合」で決まる。
    auto apply = [&](Grid& s, int d, cd::Key key, long long score) {
        s.pos = neighbor(s.pos, d); s.seen.set(s.pos); s.key = key; s.score = score;
    };
    cd::Stats stats;
    auto answer = cd::search<long long>(root, timer, cd::tuned(turns), std::move(fallback), generate, apply, stats);
    // 【問題ごと】完成済みの最良解をジャッジ形式で出力する。探索量は P_STATS=1 で標準エラーへ。
    for (int d : answer.moves) std::cout << "UDLR"[d];
    std::cout << '\n';
    if (cd::param("STATS", 0)) std::cerr << "score=" << answer.score << " stored=" << stats.stored
        << " expanded=" << stats.expanded << " dominated=" << stats.dominated << '\n';
}
