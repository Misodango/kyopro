// 焼きなましの例 1　anneal にラムダを渡す型。迷ったらこの形で書く。
// 問題はユークリッド巡回路。入力　N と N 個の x y。出力は 0 始まりの訪問順。入力例は inputs/tour.txt。
// 目的は距離の最小化なので、score = -距離 として最大化する。
// 手元で動かす　g++ -std=c++20 -O2 sa_tour.cpp && ./a.out < inputs/tour.txt
// 提出するときは、下の #include の行を sa.cpp の中身に置き換える（python3 ahc/templates/scripts/bundle.py --acc acc/cpp/main.cpp ahc/templates/samples/sa_tour.cpp -o main.cpp でもよい）。
#include "../sa.cpp"

// 状態はグローバル変数に置く。
int n;
std::vector<std::vector<double>> dist;
std::vector<int> order;     // 今の訪問順
double score;               // 今の点数（-距離）
std::vector<int> best;      // 最良の訪問順
double best_score;

double evaluate(const std::vector<int>& path) {
    double value = 0;
    for (int i = 0; i < n; ++i) value -= dist[path[i]][path[(i + 1) % n]];
    return value;
}

int main() {
    ahc_sa::Timer timer; // 入力を読む前に作る
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    if (!(std::cin >> n) || n < 1) return 1;
    std::vector<double> x(n), y(n);
    for (int i = 0; i < n; ++i) if (!(std::cin >> x[i] >> y[i])) return 1;
    dist.assign(n, std::vector<double>(n));
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) dist[i][j] = std::hypot(x[i] - x[j], y[i] - y[j]);

    // 合法な初期解と、その点数。
    order.resize(n);
    std::iota(order.begin(), order.end(), 0);
    score = evaluate(order);
    best = order;
    best_score = score;

    // 期限は Timer を作ってからの ms。温度は点差（距離）の単位で、100 から 1 へ下げる。
    auto cfg = ahc_sa::tuned(2000 - ahc_sa::time_reserve_ms, 100, 1);
    ahc_sa::Rng rng;
    if (n >= 4) ahc_sa::anneal(timer, cfg, [&](double t) {
        // 近傍　2-opt で区間 [l, r] を反転する。距離が対称なので、外側の 2 辺だけが変わる。
        int l = 1 + rng.index(n - 1), r = 1 + rng.index(n - 1);
        if (l > r) std::swap(l, r);
        if (l == r || (l == 1 && r == n - 1)) return;
        int a = order[l - 1], b = order[l], c = order[r], d = order[(r + 1) % n];
        double gain = dist[a][b] + dist[c][d] - dist[a][c] - dist[b][d];
        if (!ahc_sa::accept(gain, t, rng)) return; // 不採用。状態を変えていないので戻すものはない
        std::reverse(order.begin() + l, order.begin() + r + 1);
        score += gain;
        if (score > best_score) { best_score = score; best = order; }
    });

    // P_CHECK=1 で、差分で求めた最良の点数を最初から計算し直して照合する。
    if (ahc_sa::param("CHECK", 0) && std::abs(evaluate(best) - best_score) > 1e-6 * std::max(1.0, std::abs(best_score))) return 2;
    for (int i = 0; i < n; ++i) std::cout << best[i] << (i + 1 == n ? '\n' : ' ');
    if (ahc_sa::param("STATS", 0)) std::cerr << "best=" << best_score << '\n';
}
