// 出典 https://github.com/Misodango/kyopro/blob/main/ahc/templates/arg_index.hpp
#ifndef AHC_ARG_INDEX_HPP
#define AHC_ARG_INDEX_HPP
#include <functional>
#include <optional>
#include <type_traits>
#include <utility>

namespace ahc_choice {
namespace detail {
struct All {
    bool operator()(int) const { return true; }
};

template<class Score, class Allowed, class Better>
int select(int count, Score& score, Allowed& allowed, Better better) {
    using Value = std::remove_cvref_t<std::invoke_result_t<Score&, int>>;
    std::optional<Value> best_value;
    int best = -1;
    for (int i = 0; i < count; ++i) {
        if (!allowed(i)) continue;
        auto value = score(i);
        if (!best_value || better(value, *best_value)) {
            best = i;
            best_value.emplace(std::move(value));
        }
    }
    return best;
}
} // namespace detail

// 【問題ごと】候補 0..count-1 の評価値と、選んでよい条件を渡します。
// 同点なら先の番号、合法な候補がなければ -1 を返します。各合法候補の評価は1回です。
// 評価値に NaN を返さない（NaN との比較は常に偽なので、最初に評価した候補が NaN だとそれが選ばれる）。
template<class Score, class Allowed = detail::All>
int argmin_index(int count, Score&& score, Allowed&& allowed = {}) {
    return detail::select(count, score, allowed, std::less<>{});
}

// 【問題ごと】大きい評価値を選ぶ場合はこちらを使います。条件を省くと全候補を調べます。
template<class Score, class Allowed = detail::All>
int argmax_index(int count, Score&& score, Allowed&& allowed = {}) {
    return detail::select(count, score, allowed, std::greater<>{});
}
} // namespace ahc_choice
#endif // AHC_ARG_INDEX_HPP
