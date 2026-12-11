// 出典 https://github.com/Misodango/kyopro/blob/main/ahc/httf2027-final-ref/ahc010_sa_answer.cpp
// AHC010 A - Loop Lines の焼きなまし（解答例）。sa.cpp の使い方 1（anneal にラムダを渡す型）で書く。
// 手元で動かす　g++ -std=c++20 -O2 -I ../templates ahc010_sa_answer.cpp && ./a.out < ~/kyopro/ahc010/a/test/sample-1.in
// 提出するときは、下の #include を sa.cpp の中身に置き換える（../templates/scripts/bundle.py を使う。README.md に手順）。
// 考え方
//   ・状態は各タイルの回転回数。近傍は、1 枚のタイルを別の向きに回す。
//   ・線路は「線」（環状線か、途切れた線）に分かれる。線ごとに長さを持ち、回したタイルと、そのタイルに
//     向いた隣の線路の端を通る線だけをたどり直す（差分計算）。盤全体をたどり直すと 2 秒で数万回しか回らない。
//   ・評価を L1 × L2 だけにすると、長い線をつなぐ手に点差が付かず、小さな環状線しかできない。
//     そこで「線の長さの 2 乗の和」（途切れた線は W2 倍）を W1 倍して足し、線をつないで長くする手を得にする。
//     この重みは時間とともに 0 へ下げ、最後は L1 × L2 だけで決める。
//   ・答えは、真の点数 L1 × L2 が最良だった回転を別に保存する。
#include "sa.cpp"
#include <set>
#include <string>

// 盤の周りに 1 マスの番兵（線路のないタイル 8）を置き、マス (i, j) を p = i * W + j の 1 つの番号で表す。
constexpr int N = 30, W = N + 2;
// to[t][d]　タイル t に辺 d から入ったときに出る辺。-1 はその辺に線路がない。辺は 0 左、1 上、2 右、3 下（問題文と同じ）。
constexpr int to[9][4] = {{1, 0, -1, -1}, {3, -1, -1, 0}, {-1, -1, 3, 2}, {-1, 2, 1, -1}, {1, 0, 3, 2},
                          {3, 2, 1, 0},   {2, -1, 0, -1}, {-1, 3, -1, 1}, {-1, -1, -1, -1}};
constexpr int step[4] = {-1, -W, 1, W};               // 辺 d の向こうのマスとの番号の差
constexpr int rotate1[8] = {1, 2, 3, 0, 5, 4, 7, 6};  // 反時計回りに 90 度回したタイル

int base[W * W], rot[W * W], tile[W * W]; // 入力のタイル、回転回数（出力）、今のタイル
int turned[8][4];                        // turned[t][r]　t を r 回まわしたタイル
// 線路の端（タイル p の辺 d にある線路）を p * 4 + d で表す。chain_of はその端が属する線の番号。
int chain_of[W * W * 4];
std::vector<int> length;   // 線の番号ごとの長さ（隣のタイルへ移る回数）。採用のたびに新しい番号を足す
std::vector<char> closed;  // 環状線か
std::multiset<int> loops;  // 今ある環状線の長さ
double squares = 0;        // 今ある線の長さの 2 乗の和（途切れた線は path_weight 倍）
double path_weight;
unsigned mark[W * W * 4], stamp = 0; // たどった線路の端に stamp を付け、同じ線を 2 回数えない

// p に辺 d から入って線路をたどる。途切れるか、最初の (p, d) に戻るまで進む。
// 通った線路の端に印を付け、id >= 0 なら線の番号も書く。移動回数と、戻ってきたか（環状線か）を返す。
std::pair<int, bool> walk(int p, int d, int id) {
    const int start = p, start_d = d;
    for (int len = 0;;) {
        int e = to[tile[p]][d]; // 出る辺
        mark[p * 4 + d] = mark[p * 4 + e] = stamp;
        if (id >= 0) chain_of[p * 4 + d] = chain_of[p * 4 + e] = id;
        int q = p + step[e], back = (e + 2) % 4; // 隣のタイルと、そこに入る辺
        if (to[tile[q]][back] < 0) return {len, false};
        ++len, p = q, d = back;
        if (p == start && d == start_d) return {len, true};
    }
}
// 線路の端 (p, d) を含む線全体の長さと、環状線かを返す。途切れた線は両方向にたどって足す。
std::pair<int, bool> chain(int p, int d, int id) {
    auto [len, loop] = walk(p, d, id);
    if (loop) return {len, true};
    return {len + walk(p, to[tile[p]][d], id).first, false};
}
double square(int len, bool loop) { return (loop ? 1.0 : path_weight) * len * len; }
// 線路の端 (p, d) を含む線に新しい番号を付けて登録する。
void add_chain(int p, int d) {
    auto [len, loop] = chain(p, d, static_cast<int>(length.size()));
    length.push_back(len), closed.push_back(loop);
    if (loop) loops.insert(len);
    squares += square(len, loop);
}
void remove_chain(int id) {
    if (closed[id]) loops.erase(loops.find(length[id]));
    squares -= square(length[id], closed[id]);
}
// 今の tile から線を全部作り直す。
void build() {
    length.clear(), closed.clear(), loops.clear(), squares = 0, ++stamp;
    for (int p = 0; p < W * W; ++p)
        for (int d = 0; d < 4; ++d)
            if (to[tile[p]][d] >= 0 && mark[p * 4 + d] != stamp) add_chain(p, d);
}
// タイル p を回すと属する線が変わりうる線路の端（p 自身の端と、p に向いた隣のタイルの端）ごとに f(q, d) を呼ぶ。
template<class F> void around(int p, F f) {
    for (int d = 0; d < 4; ++d) {
        if (to[tile[p]][d] >= 0) f(p, d);
        int q = p + step[d], back = (d + 2) % 4;
        if (to[tile[q]][back] >= 0) f(q, back);
    }
}
// 今の環状線から長さ skip のものを 1 本ずつ除き、added のうちの環状線を足したときの L1 × L2。
long long product(std::vector<int> skip, const std::vector<std::pair<int, bool>>& added) {
    int top[2] = {0, 0};
    auto push = [&](int v) { if (v > top[0]) top[1] = top[0], top[0] = v; else if (v > top[1]) top[1] = v; };
    int got = 0;
    for (auto it = loops.rbegin(); it != loops.rend() && got < 2; ++it) {
        auto f = std::find(skip.begin(), skip.end(), *it);
        if (f != skip.end()) { skip.erase(f); continue; }
        push(*it), ++got;
    }
    for (auto [len, loop] : added) if (loop) push(len);
    return 1LL * top[0] * top[1];
}

int main() {
    ahc_sa::Timer timer; // 入力を読む前に作る
    std::fill(tile, tile + W * W, 8);
    for (int i = 1; i <= N; ++i) {
        std::string s;
        if (!(std::cin >> s) || static_cast<int>(s.size()) != N) return 1;
        for (int j = 1; j <= N; ++j) base[i * W + j] = tile[i * W + j] = s[j - 1] - '0';
    }
    for (int t = 0; t < 8; ++t) {
        turned[t][0] = t;
        for (int r = 1; r < 4; ++r) turned[t][r] = rotate1[turned[t][r - 1]];
    }
    const double guide = ahc_sa::param("W1", 1); // 2 乗の和の重みの最初の値。時間とともに 0 へ下げる
    path_weight = ahc_sa::param("W2", 0.5);
    build();

    long long score = product({}, {}), best_score = score, steps = 0;
    std::vector<int> best(rot, rot + W * W), old_ids, old_loops;
    std::vector<std::pair<int, bool>> added;
    // 期限は 1800 ms（1900 だと 4 並列の手元で 1.95 秒を超えることがあった）。温度は評価値の単位で 300 から 1 へ下げる。
    auto cfg = ahc_sa::tuned(1900 - ahc_sa::time_reserve_ms, 300, 1);
    ahc_sa::Rng rng;
    ahc_sa::anneal(timer, cfg, [&](double t, double progress) {
        ++steps;
        int p = (1 + rng.index(N)) * W + 1 + rng.index(N), old = rot[p];
        int r = base[p] < 4 ? (old + 1 + rng.index(3)) % 4 : (old + 1) % 4; // 4〜7 番は 2 回まわすと元に戻る
        // 回す前に、変わりうる線を集めて、その分を 2 乗の和から引く。
        old_ids.clear(), old_loops.clear(), added.clear();
        double next_squares = squares;
        around(p, [&](int q, int d) {
            int id = chain_of[q * 4 + d];
            if (std::find(old_ids.begin(), old_ids.end(), id) != old_ids.end()) return;
            old_ids.push_back(id);
            if (closed[id]) old_loops.push_back(length[id]);
            next_squares -= square(length[id], closed[id]);
        });
        // 回して、変わった線をたどり直す（番号はまだ付けない）。
        rot[p] = r, tile[p] = turned[base[p]][r];
        ++stamp;
        around(p, [&](int q, int d) {
            if (mark[q * 4 + d] == stamp) return;
            added.push_back(chain(q, d, -1));
            next_squares += square(added.back().first, added.back().second);
        });
        long long next = product(old_loops, added);
        double gain = static_cast<double>(next - score) + guide * (1 - progress) * (next_squares - squares);
        if (!ahc_sa::accept(gain, t, rng)) { rot[p] = old, tile[p] = turned[base[p]][old]; return; } // 不採用。タイルを戻す
        // 採用。古い線を消し、新しい線に番号を付ける。
        for (int id : old_ids) remove_chain(id);
        ++stamp;
        around(p, [&](int q, int d) { if (mark[q * 4 + d] != stamp) add_chain(q, d); });
        score = next;
        if (score > best_score) best_score = score, best.assign(rot, rot + W * W);
    });

    if (ahc_sa::param("CHECK", 0)) { // P_CHECK=1 で、最良の回転から線を作り直して点数を照合する
        for (int i = 1; i <= N; ++i)
            for (int p = i * W + 1; p <= i * W + N; ++p) rot[p] = best[p], tile[p] = turned[base[p]][rot[p]];
        build();
        if (product({}, {}) != best_score) return 2;
    }
    for (int i = 1; i <= N; ++i)
        for (int j = 1; j <= N; ++j) std::cout << best[i * W + j];
    std::cout << '\n';
    if (ahc_sa::param("STATS", 0)) std::cerr << "score=" << best_score << " steps=" << steps << '\n';
}
