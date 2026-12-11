// 出典 https://github.com/Misodango/kyopro/blob/main/ahc/httf2027-final-ref/mining_sa_answer.cpp
// HTTF 2021 本選 A マイニング　焼きなましの参考実装（mining_sa_mine.cpp と同じ考え方を直したもの）
// 手元で動かす　g++ -std=c++20 -O2 -I ../templates mining_sa_answer.cpp && ./a.out < ~/kyopro/future-contest-2021-final/a/test/sample-1.in
// 考え方
//   ・掘る順番 order の末尾に「今掘れるマスから目標マス goal までの道」を足していく。
//     末尾に足すだけなので、前に掘ったマスの費用は変わらない。点差は足したマスだけを順に掘って求まる。
//   ・道は Dijkstra で探す。探索中は mined を固定し、マス e を u から掘るときの k を
//     「e の隣で外か掘ってあるマスの数 + 1（u の分）」と見積もる。重みは辺ごとに決まるので普通の最短路になる。
//     重み max(0, C/k - p) は負にならない（Dijkstra は負の重みを扱えない）。見積もりのずれは、採否の前に
//     本当の点差を計算し直すので問題にならない。
//   ・目標は、たいてい掘ったマスの近く（縦横 R マス以内）から選ぶ。遠い目標への長い道はほぼ赤字で棄却され、
//     Dijkstra も盤面全体を回るので遅い。近い目標なら 1 回が速く、採用される手も多い。
//   ・本当の点差を accept に渡し、受理したら order に足して score += 点差。
//   ・消す操作はないので、悪化を受理すると元に戻れない。点数が最良になった時点の order の長さを覚え、
//     その先頭部分を出力する（先頭部分はそれまでと同じ順に掘るので、必ず正しい出力になる）。
//     戻れないので温度は低くする。手元の 21 ケースでは、温度 0（山登り）でも点数はほぼ同じだった。
#include "sa.cpp"
#include <bitset>
#include <functional>
#include <queue>

namespace {
constexpr int N = 50;
constexpr int dy[] = {-1, 1, 0, 0}, dx[] = {0, 0, -1, 1};
int C;
int p[N * N];
std::bitset<N * N> mined;
std::vector<int> order;
double score = 0;

// v の隣のうち、外か掘ってあるマスの数。0 ならまだ掘れない。
int open_sides(int v) {
    int y = v / N, x = v % N, k = 0;
    for (int d = 0; d < 4; ++d) {
        int ny = y + dy[d], nx = x + dx[d];
        if (ny < 0 || ny >= N || nx < 0 || nx >= N || mined[ny * N + nx]) ++k;
    }
    return k;
}
double weight(int v, int k) { return std::max(0.0, double(C) / k - p[v]); }

// 今掘れるマスのどれかから goal までの道を、掘る順に返す。dist と prev は呼ぶたびに作り直す。
std::vector<int> dijkstra(int goal) {
    static double dist[N * N];
    static int prev[N * N];
    using Item = std::pair<double, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> pq; // 小さい順
    for (int v = 0; v < N * N; ++v) {
        dist[v] = 1e18;
        prev[v] = -1;
        int k = mined[v] ? 0 : open_sides(v);
        if (k > 0) dist[v] = weight(v, k), pq.emplace(dist[v], v); // 始点は今掘れるマス全部
    }
    while (!pq.empty()) {
        auto [d, u] = pq.top();
        pq.pop();
        if (d > dist[u]) continue;
        if (u == goal) break;
        for (int dir = 0; dir < 4; ++dir) {
            int ny = u / N + dy[dir], nx = u % N + dx[dir];
            if (ny < 0 || ny >= N || nx < 0 || nx >= N) continue;
            int e = ny * N + nx;
            if (mined[e]) continue;
            double nd = d + weight(e, open_sides(e) + 1); // u はまだ掘っていないので + 1
            if (nd < dist[e]) dist[e] = nd, prev[e] = u, pq.emplace(nd, e);
        }
    }
    std::vector<int> path;
    for (int v = goal; v != -1; v = prev[v]) path.push_back(v);
    std::reverse(path.begin(), path.end());
    return path;
}

// path を順に掘ったときの本当の点差。mined は試しに書き換えて元に戻す。
double exact_gain(const std::vector<int>& path) {
    double gain = 0;
    for (int v : path) {
        gain += p[v] - double(C) / open_sides(v);
        mined.set(v);
    }
    for (int v : path) mined.reset(v);
    return gain;
}

// 検算用。order を頭から掘り直した点数。掘れないマスがあれば -1e18。
double evaluate(const std::vector<int>& ans) {
    std::bitset<N * N> saved = mined;
    mined.reset();
    double val = 0;
    for (int v : ans) {
        int k = open_sides(v);
        if (mined[v] || k == 0) { val = -1e18; break; }
        val += p[v] - double(C) / k;
        mined.set(v);
    }
    mined = saved;
    return val;
}
}

int main() {
    ahc_sa::Timer timer;
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    std::cin >> C;
    for (int v = 0; v < N * N; ++v) std::cin >> p[v];

    // 点差はマス 1 つで数百。戻れないので温度は低くする。1 手が Dijkstra 1 回と重いので poll = 1。
    // 期限は 1800 ms。1 手が最大 1 ms ほどかかるので、2000 - time_reserve_ms より少し早めにする。
    auto cfg = ahc_sa::tuned(1800, 30, 1, 1);
    const int R = ahc_sa::param("R", 2), far = ahc_sa::param("FAR", 30); // 近くの幅、遠くを選ぶ確率（%）
    ahc_sa::Rng rng;
    double best_score = 0;
    std::size_t best_len = 0;
    ahc_sa::anneal(timer, cfg, [&](double t) {
        int goal;
        if (order.empty() || rng.index(100) < far) goal = rng.index(N * N); // 盤面のどこか
        else { // 掘ったマスのどれかから縦横 R マス以内
            int a = order[rng.index(order.size())];
            int y = a / N + rng.index(2 * R + 1) - R, x = a % N + rng.index(2 * R + 1) - R;
            if (y < 0 || y >= N || x < 0 || x >= N) return;
            goal = y * N + x;
        }
        if (mined[goal]) return;
        std::vector<int> path = dijkstra(goal);
        double gain = exact_gain(path);
        if (!ahc_sa::accept(gain, t, rng)) return;
        for (int v : path) mined.set(v), order.push_back(v);
        score += gain;
        if (score > best_score) best_score = score, best_len = order.size();
    });

    order.resize(best_len);
    if (order.empty()) order.push_back(0); // 1 マスも得にならないときは角を 1 つ掘る（0 点で正しい出力）
    std::cout << order.size() << '\n';
    for (int v : order) std::cout << v / N << ' ' << v % N << '\n';
    // P_CHECK=1 で、差分で求めた最良の点数を最初から計算し直して照合する。
    if (ahc_sa::param("CHECK", 0) && best_len > 0 && std::abs(evaluate(order) - best_score) > 1e-6 * std::max(1.0, best_score)) return 2;
    if (ahc_sa::param("STATS", 0)) std::cerr << "best=" << best_score << " len=" << best_len << " mined=" << mined.count() << '\n';
}
