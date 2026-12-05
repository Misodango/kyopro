// 出典 https://github.com/Misodango/kyopro/blob/main/ahc/templates/sa.cpp
// acc の main.cpp の「// clang-format on」以降に、このファイルを丸ごと貼る。例は templates/samples/ にある。
// 元のテンプレート https://github.com/Misodango/kyopro/blob/main/ahc/sa.cpp
//
// 使い方は 3 通り。迷ったら 1 を使う。
//   1. anneal にラムダを渡す（sa_tour.cpp、sa_sequence.cpp）
//      状態は main の変数やグローバル変数に置く。ラムダの中で「近傍を作る → 点差 gain を出す →
//      accept(gain, t, rng) で採否 → 採用なら状態を更新、不採用なら元に戻す → 最良なら保存」を書く。
//        ahc_sa::Timer timer;                                   // 入力を読む前に作る
//        auto cfg = ahc_sa::tuned(2000 - ahc_sa::time_reserve_ms, 100, 1);   // 期限 ms、最初と最後の温度
//        ahc_sa::Rng rng;
//        ahc_sa::anneal(timer, cfg, [&](double t) { ...; if (!ahc_sa::accept(gain, t, rng)) return; ... });
//      ラムダは (double t) か (double t, double progress) を受け取る。progress は anneal を呼んだ時点で 0 で、
//      期限に向けて 1 に近づく（[0, 1)）。t と progress は poll 回ごとにまとめて更新される。1 手が重いときや、
//      P_STEPS で試行回数を少なくしたときは、tuned の poll を 1 にすると毎回更新される。
//   2. search_forward（sa_tour_forward.cpp）　点差を状態を変えずに先に計算できる場合の型。状態の型に
//      score（今の点数）、answer()（出力に要るものを値で返す）、propose(rng)（std::optional<Move> を返し、
//      Move は delta を持つ）、apply(move)（状態と score を更新する）を書く。
//   3. search_reversible　試しに状態を書き換えて点差を出し、不採用なら undo で戻す型。2 の propose と apply の
//      代わりに trial(rng)、commit(move)、undo(move) を書く。
//   2 と 3 は、score が更新されないと最初の解がそのまま返る。
// 温度 hot, cold は点差と同じ単位。どちらかが 0 だと最初から最後まで温度 0（悪化を受理しない山登り）になる。
// 山登りにしたいときは tuned(期限, 0, 0)、焼きなましなら cold も正の小さい値にする。
// 列全体を毎回作り直しても速い問題（操作列など）は、コピー → 変更 → 頭から計算 → 不採用ならコピーを戻す、で書ける。
// ビーム（beam.cpp）と同じファイルに貼るときは、Timer、Rng、Stats、param などが両方にあるので、
// using namespace を片方だけにし、こちらは ahc_sa:: を付けて呼ぶ（beam_then_climb.cpp）。
#ifndef AHC_SA_TEMPLATE_CPP
#define AHC_SA_TEMPLATE_CPP
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <numeric>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace ahc_sa {
inline constexpr int time_reserve_ms = 100; // 入力・出力のために残す余裕。期限は「制限 - time_reserve_ms」にする
// 環境変数 P_<name> を読む。name に P_ は付けない（param("T0", 100) は P_T0 を読む）。
inline double param(const char* name, double fallback) {
    const char* text = std::getenv(("P_" + std::string(name)).c_str());
    if (!text) return fallback;
    char* end = nullptr;
    double x = std::strtod(text, &end);
    return end != text && *end == '\0' && std::isfinite(x) ? x : fallback;
}

// 入力を読む前に作る。ms() は作ってからの経過ミリ秒。
struct Timer {
    using Clock = std::chrono::steady_clock;
    Clock::time_point start = Clock::now();
    double ms() const { return std::chrono::duration<double, std::milli>(Clock::now() - start).count(); }
};

struct Rng {
    std::uint64_t x = 88172645463325252ULL;
    std::uint64_t next() {
        x ^= x << 13;
        x ^= x >> 7;
        return x ^= x << 17;
    }
    // 64 ビット除算を避け、上位 32 ビットと n の積の上位 32 ビットで [0, n) を得る。
    int index(int n) {
        assert(n > 0);
        return static_cast<int>((static_cast<std::uint64_t>(next() >> 32) * static_cast<std::uint32_t>(n)) >> 32);
    }
    double unit() { return (next() >> 11) * 0x1.0p-53; } // [0, 1)
};

struct Config {
    double limit_ms, hot, cold;
    unsigned poll = 256;     // 何手ごとに時計を見るか。重い近傍なら 1 にする。
    unsigned steps = 0;      // デバッグ用。正なら試行回数で冷却し、時計の期限も守る。
};

// limit_ms は Timer を作ってからの期限（ms）。hot と cold は最初と最後の温度。
// P_TL、P_T0、P_T1 で上書きできる。P_STEPS を正にすると、試行回数で冷却する（デバッグ用）。
inline Config tuned(double limit_ms, double hot, double cold, unsigned poll = 256) {
    double steps = std::clamp(param("STEPS", 0), 0.0, double(std::numeric_limits<unsigned>::max()));
    return {param("TL", limit_ms), param("T0", hot), param("T1", cold),
            std::max(1u, poll), static_cast<unsigned>(steps)};
}

// 期限まで step を呼び続ける。温度は hot から cold へ指数的に下がる（どちらかが 0 なら常に 0）。
// step は (double t) か (double t, double progress) を受け取る。progress は 0 から 1 へ増える。
// 罰則の重みを時間とともに上げる、などに progress を使う。
// limit_ms は Timer の起点からの絶対期限。初期解づくりに使った時間も含む。
// step 内で長い探索をする場合は、その内側でも期限を確認する。
template<class Step>
void anneal(const Timer& timer, Config cfg, Step step) {
    const double start = timer.ms();
    if (start >= cfg.limit_ms) return;
    const unsigned poll = std::max(1u, cfg.poll);
    // 温度は log 空間の線形補間 + exp で更新する（ループ毎の pow より速く、hot/cold の比の桁あふれも避けられる）。
    const bool cooling = cfg.hot > 0 && cfg.cold > 0 && std::isfinite(cfg.hot) && std::isfinite(cfg.cold);
    const double log_hot = cooling ? std::log(cfg.hot) : 0.0;
    const double log_diff = cooling ? std::log(cfg.cold) - log_hot : 0.0;
    const double inv_span = 1.0 / (cfg.limit_ms - start);
    const double inv_steps = cfg.steps ? 1.0 / cfg.steps : 0.0;
    std::uint64_t done = 0;
    for (;;) {
        double now = timer.ms();
        if (now >= cfg.limit_ms || (cfg.steps && done >= cfg.steps)) break;
        double fraction = cfg.steps ? done * inv_steps : (now - start) * inv_span;
        double t = cooling ? (log_diff == 0.0 ? cfg.hot : std::exp(log_hot + log_diff * fraction)) : 0.0;
        unsigned count = cfg.steps ? std::min(poll, cfg.steps - static_cast<unsigned>(done)) : poll;
        for (unsigned i = 0; i < count; ++i) {
            if constexpr (std::is_invocable_v<Step&, double, double>) step(double(t), double(fraction));
            else step(t);
        }
        done += count;
    }
}

// gain は「良くなったら正」。得点が整数なら、long long などの符号付きの型で引き算してから渡す。
// 大きな値を先に double にすると桁が落ち、符号なしの型で引くと悪化が巨大な改善に化ける。
// gain >= 0 なら必ず受理、悪化なら確率 exp(gain / t) で受理する。t = 0 なら悪化を受理しない。
namespace detail {
// 乱数 u in [idx/256, (idx+1)/256) に対する log(u) の上下界表（2 KB）。
// 大半の判定を乗算と比較だけで終え、境界の 1/256 区間に落ちたときだけ exp を呼ぶため、元の判定と厳密に等価。
inline const std::array<double, 257> log_table = [] {
    std::array<double, 257> a{};
    a[0] = -std::numeric_limits<double>::infinity();
    for (std::size_t i = 1; i <= 256; ++i) a[i] = std::log(static_cast<double>(i) / 256.0);
    return a;
}();
} // namespace detail
inline bool accept(double gain, double t, Rng& rng) {
    if (gain >= 0) return true;
    if (!(t > 0) || gain < -37.0 * t) return false; // exp(-37) < 2^-53 なので受理確率は 0 とみなせる
    const std::uint64_t r = rng.next();
    const std::size_t idx = r >> 56;
    if (gain < t * detail::log_table[idx]) return false;
    if (gain >= t * detail::log_table[idx + 1]) return true;
    return (r >> 11) * 0x1.0p-53 < std::exp(gain / t);
}

struct Stats {
    std::uint64_t attempts = 0, scored = 0, accepted = 0, improvements = 0;
    long double initial_score = 0, best_score = 0;
};

namespace detail {
template<class State, class Propose, class Finish>
auto search(State& state, const Timer& timer, Config cfg, Rng& rng, Stats& stats,
            Propose propose, Finish finish) {
    stats = {};
    auto best = state.answer();      // 問題ごとに、出力に必要なものだけ値で保存する。
    auto best_score = state.score;   // 整数の最良値を、そのままの型で比較する。
    stats.initial_score = stats.best_score = best_score;
    anneal(timer, cfg, [&](double t) {
        ++stats.attempts;
        auto move = propose();
        if (!move) return;
        ++stats.scored;
        bool keep = accept(static_cast<double>(move->delta), t, rng);
        finish(*move, keep); // 棄却したときも、ここで盤面・点数・キャッシュを元に戻す。
        if (!keep) return;
        ++stats.accepted;
        if (state.score > best_score) {
            best_score = state.score;
            best = state.answer();
            stats.best_score = best_score;
            ++stats.improvements;
            if constexpr (requires { state.on_best(*move); }) state.on_best(*move);
        }
    });
    return best;
}
} // namespace detail

// 【問題ごと】差分を先に計算できる場合。propose は状態を保ち、受理時に apply で更新する。
// 合法手が作れなければ std::nullopt、作れたら delta を持つ Move を返す。
template<class State>
auto search_forward(State& state, const Timer& timer, Config cfg, Rng& rng, Stats& stats) {
    return detail::search(state, timer, cfg, rng, stats,
        [&] { return state.propose(rng); },
        [&](const auto& move, bool keep) { if (keep) state.apply(move); });
}

// 【問題ごと】試しに状態を変えて差分を求める場合。trial は取り消しに必要な情報も返す。
// 受理時は commit、棄却時は undo が呼ばれる。trial が nullopt を返す場合は自分で戻す。
template<class State>
auto search_reversible(State& state, const Timer& timer, Config cfg, Rng& rng, Stats& stats) {
    return detail::search(state, timer, cfg, rng, stats,
        [&] { return state.trial(rng); },
        [&](const auto& move, bool keep) { if (keep) state.commit(move); else state.undo(move); });
}

// 任意部品①　初期解で観測した悪化幅から温度を決める。この関数だけ削除できる。
// 例　悪化幅 100 の手を 30% 受理する温度は temperature_for_loss(100, 0.3)。
inline double temperature_for_loss(double loss, double probability) {
    assert(loss > 0 && 0 < probability && probability < 1);
    return -loss / std::log(probability);
}

// 任意部品②　複数の近傍を重みで選ぶ。この関数だけ削除できる。
// 例　weighted_index(rng, std::array<unsigned, 3>{6, 3, 1})。どれかの重みを正にする。
template<std::size_t N>
std::size_t weighted_index(Rng& rng, const std::array<unsigned, N>& weights) {
    std::uint64_t total = std::accumulate(weights.begin(), weights.end(), std::uint64_t{0});
    if (!total) return N;
    std::uint64_t draw = rng.next() % total;
    for (std::size_t i = 0; i < N; ++i) {
        if (draw < weights[i]) return i;
        draw -= weights[i];
    }
    return N;
}

// 任意部品③　複数のセルを試しに書き換えるときの取り消し履歴。この型だけ削除できる。
// 対象は対応する undo() または commit() が終わるまで生かし、アドレスを保つ。vector の再確保にも注意する。
template<class T>
struct UndoLog {
    std::vector<std::pair<T*, T>> history;
    void set(T& cell, T value) {
        history.emplace_back(&cell, cell);
        cell = value;
    }
    void commit() { history.clear(); }
    void undo() {
        while (!history.empty()) {
            auto [cell, before] = history.back();
            *cell = before;
            history.pop_back();
        }
    }
};
} // namespace ahc_sa

#endif // AHC_SA_TEMPLATE_CPP
