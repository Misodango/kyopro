// 焼きなましの例 3　操作列そのものを状態にする。問題と入力は goal_problem.hpp（beam_goal.cpp と同じ問題）。
// 手元で動かす　g++ -std=c++20 -O2 sa_sequence.cpp && ./a.out < inputs/goal.txt
// この例で見せること
//   ・状態は手順（向きの列）。近傍は、近い 2 手の入れ替え、逆向きの 2 手（U と D、L と R）の挿入と削除。
//     盤の中を動く限り終点を変えないので、変えた区間より後ろの経路はそのまま残る。1 手だけの挿入や変更は
//     後ろの経路を全部 1 マスずらして、踏んでいた目標を取りこぼすので、ほとんど採用されない。
//   ・1 手の削除も少しだけ入れる。盤外に出ようとしてその場にとどまった手は、消しても経路が変わらない。
//     これがないと、罰則の軽い序盤に入った「盤外の手」を、罰則が重くなった後に消せない。
//   ・評価は、列をコピーして変更し、頭から全部シミュレーションし直す。不採用ならコピーを戻す。
//     列が数百手で 1 回の計算が軽い問題なら、差分計算を書かなくても十分な回数を回せる。
//   ・違法な列（盤の外に出る）も罰則付きで受け入れ、罰則を時間とともに重くする（anneal の progress を使う）。
//   ・答えは「合法で全部踏んだ列」のうち最短のものを別に保存する。
#include "../sa.cpp"
#include "goal_problem.hpp"

using namespace goal;

// 列を頭から動かして、踏んだ目標の数・盤外に出ようとした回数・使った手数を数える。
// 盤外に出る手はその場にとどまる。全部踏んだら、その時点の手数で打ち切る。
struct Eval { int visited, outside, used; bool done; };
Eval evaluate(const std::vector<int>& seq) {
    int pos = 0, visited = 0, outside = 0;
    std::uint64_t left = all_targets();
    for (int i = 0; i < static_cast<int>(seq.size()); ++i) {
        if (!left) return {visited, outside, i, true};
        int v = move_to(pos, seq[i]);
        if (v < 0) { ++outside; continue; }
        pos = v;
        if (target_at[pos] >= 0 && (left >> target_at[pos] & 1)) { left &= ~(1ULL << target_at[pos]); ++visited; }
    }
    return {visited, outside, static_cast<int>(seq.size()), !left};
}

int main() {
    ahc_sa::Timer timer;
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    if (!read_input()) return 1;

    // 初期解は予備解。1 位の解法のように空の列から始めることもできるが、合法な解から始めるほうが安全。
    std::vector<int> seq = greedy(), best = seq;
    const double reward = ahc_sa::param("W1", h + w); // 目標 1 個の価値（手数の単位）
    // 点数 = 価値 × 踏んだ数 - 手数 - 罰則 × 盤外に出ようとした回数。罰則は 1 から P_W2 へ上げる。
    const double final_penalty = ahc_sa::param("W2", 50);
    auto score_of = [&](const Eval& e, double penalty) { return reward * e.visited - e.used - penalty * e.outside; };
    double penalty = 1;
    double score = score_of(evaluate(seq), penalty);

    auto cfg = ahc_sa::tuned(2000 - ahc_sa::time_reserve_ms, 3, 0.3); // 温度は手数の単位
    ahc_sa::Rng rng;
    ahc_sa::anneal(timer, cfg, [&](double t, double progress) {
        double now_penalty = 1 + (final_penalty - 1) * progress;
        if (now_penalty != penalty) { penalty = now_penalty; score = score_of(evaluate(seq), penalty); } // 重みが変わったら今の点数も計算し直す
        auto saved = seq; // 不採用のときに戻すためのコピー
        int n = static_cast<int>(seq.size());
        auto kind = n < 2 ? 1 : ahc_sa::weighted_index(rng, std::array<unsigned, 4>{4, 1, 3, 1});
        if (kind == 0) {        // 近い 2 手の入れ替え
            int i = rng.index(n - 1), j = std::min(n - 1, i + 1 + rng.index(8));
            if (seq[i] == seq[j]) return;
            std::swap(seq[i], seq[j]);
        } else if (kind == 1) { // 逆向きの 2 手を挿入する（寄り道）
            int i = rng.index(n + 1), j = std::min(n, i + rng.index(8)), d = rng.index(4);
            seq.insert(seq.begin() + j, d ^ 1);
            seq.insert(seq.begin() + i, d);
        } else if (kind == 2) { // 近くにある逆向きの 2 手を削除する
            int i = rng.index(n), j = std::min(n - 1, i + 1 + rng.index(16));
            if (i == j || seq[j] != (seq[i] ^ 1)) return;
            seq.erase(seq.begin() + j);
            seq.erase(seq.begin() + i);
        } else {                // 1 手の削除
            seq.erase(seq.begin() + rng.index(n));
        }
        Eval e = evaluate(seq);
        // 合法で短い列は、採否を決める前に保存する（不採用で戻しても、答えとしては残る）。
        if (e.done && e.outside == 0 && e.used < static_cast<int>(best.size())) best.assign(seq.begin(), seq.begin() + e.used);
        double next = score_of(e, penalty);
        if (!ahc_sa::accept(next - score, t, rng)) { seq = std::move(saved); return; }
        score = next;
        if (e.done) seq.resize(e.used); // 全部踏んだ後の手は要らない
    });

    if (ahc_sa::param("CHECK", 0) && simulate(best) != static_cast<int>(best.size())) return 2; // P_CHECK=1 で検算する
    print_moves(best);
    if (ahc_sa::param("STATS", 0)) std::cerr << "answer=" << best.size() << '\n';
}
