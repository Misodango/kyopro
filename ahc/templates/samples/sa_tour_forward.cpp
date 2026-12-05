// 焼きなましの例 2　search_forward 型（点差を状態を変えずに先に計算できる場合）。sa_tour.cpp と同じ問題。
// 入力　N と N 個の x y。出力は 0 始まりの訪問順。入力例は inputs/tour.txt。
// 手元で動かす　g++ -std=c++20 -O2 sa_tour_forward.cpp && ./a.out < inputs/tour.txt
#include "../sa.cpp"

// 【問題ごと】例題はユークリッド巡回路。入力は N と N 個の x y、出力は 0 始まりの訪問順。
// 目的は距離の最小化なので、score = -距離 として最大化する。
namespace {
struct Tour {
    std::vector<std::vector<double>> distance;
    std::vector<int> order;
    double score = 0;

    // 【問題ごと】合法な初期解と、最初の点数を作る。
    explicit Tour(const std::vector<std::array<double, 2>>& xy) : distance(xy.size()), order(xy.size()) {
        int n = static_cast<int>(order.size());
        for (int i = 0; i < n; ++i) {
            distance[i].resize(n);
            for (int j = 0; j < n; ++j)
                distance[i][j] = std::hypot(xy[i][0] - xy[j][0], xy[i][1] - xy[j][1]);
        }
        std::iota(order.begin(), order.end(), 0);
        score = evaluate(order);
    }
    double evaluate(const std::vector<int>& path) const {
        double value = 0;
        for (std::size_t i = 0; i < path.size(); ++i)
            value -= distance[path[i]][path[(i + 1) % path.size()]];
        return value;
    }
    std::vector<int> answer() const { return order; }

    // 【問題ごと】2-opt で区間を反転する。対称な距離では外側の 2 辺だけが長さを変える。
    struct Move { int left, right; double delta; };
    std::optional<Move> propose(ahc_sa::Rng& rng) const {
        int n = static_cast<int>(order.size());
        int l = 1 + rng.index(n - 1), r = 1 + rng.index(n - 1);
        if (l > r) std::swap(l, r);
        if (l == r || (l == 1 && r == n - 1)) return std::nullopt;
        int a = order[l - 1], b = order[l], c = order[r], d = order[(r + 1) % n];
        double gain = distance[a][b] + distance[c][d] - distance[a][c] - distance[b][d];
        return Move{l, r, gain};
    }
    void apply(const Move& m) {
        std::reverse(order.begin() + m.left, order.begin() + m.right + 1);
        score += m.delta;
    }
};
} // namespace

int main() {
    ahc_sa::Timer timer; // 【問題ごと】入力前に起動し、制限時間から出力用の余裕を引く。
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    int n;
    if (!(std::cin >> n) || n < 1) return 1;
    std::vector<std::array<double, 2>> xy(n);
    for (auto& p : xy) if (!(std::cin >> p[0] >> p[1])) return 1;
    Tour tour(xy);
    auto cfg = ahc_sa::tuned(2000 - ahc_sa::time_reserve_ms, 100, 1); // 【問題ごと】公式制限から余裕を引く。重い一手なら poll=1。
    if (n < 4) cfg.limit_ms = 0;
    ahc_sa::Rng rng;
    ahc_sa::Stats stats;
    auto best = ahc_sa::search_forward(tour, timer, cfg, rng, stats);
    // 【問題ごと】最良解を出力する。P_CHECK=1 で差分と再計算を照合できる。
    if (ahc_sa::param("CHECK", 0)) {
        double full = tour.evaluate(best);
        if (std::abs(full - stats.best_score) > 1e-8 * std::max(1.0, std::abs(full))) return 2;
    }
    for (int i = 0; i < n; ++i) std::cout << best[i] << (i + 1 == n ? '\n' : ' ');
    if (ahc_sa::param("STATS", 0))
        std::cerr << "attempts=" << stats.attempts << " scored=" << stats.scored
                  << " accepted=" << stats.accepted << " new_bests=" << stats.improvements
                  << " init=" << stats.initial_score << " best=" << stats.best_score << '\n';
}
