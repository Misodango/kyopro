// 出典 https://github.com/Misodango/kyopro/blob/main/ahc/templates/contest_start.hpp
#ifndef AHC_CONTEST_START_HPP
#define AHC_CONTEST_START_HPP
#include <iostream>

namespace ahc_io {
// 【問題ごと】使う探索器の Timer 型を渡し、main の最初に呼びます。
// 入力準備からの時間を測ります。対話問題では応答の区切りで明示的に flush します。
template<class Timer>
Timer contest_start() {
    Timer timer;
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    return timer;
}
} // namespace ahc_io
#endif // AHC_CONTEST_START_HPP
