// 出典 https://github.com/Misodango/kyopro/blob/main/ahc/templates/route_moves.hpp
#ifndef AHC_ROUTE_MOVES_HPP
#define AHC_ROUTE_MOVES_HPP
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <type_traits>

namespace ahc_route {

// 【問題ごと】経路の両端にデポを含め、辺の費用 dist(a,b) を渡す。
// 集荷と配達を順に挿入する最小の増分。非対称距離、同じ隙間への二点挿入にも対応。
// すべての a,b で dist(a,b) == dist(b,a) なら、最後の引数に symmetric_distance を渡せる。
// 隙間番号は int に収まるものとする。Cost は加減算が収まる符号付き整数または浮動小数点を選ぶ。
inline constexpr std::true_type symmetric_distance{};

template<class Cost>
struct Insertion {
    Cost cost = std::numeric_limits<Cost>::max();
    int pickup_gap = -1, delivery_gap = -1;
};

template<class Path, class Item, class Distance, bool Symmetric = false>
auto best_ordered_insertion(Path const& path, Item pickup, Item delivery, Distance dist,
                            std::bool_constant<Symmetric> = {}) {
    using Cost = decltype(dist(pickup, delivery));
    static_assert(std::is_arithmetic_v<Cost> && std::is_signed_v<Cost>);
    Insertion<Cost> best;
    if (path.size() < 2) return best;
    const Cost middle = dist(pickup, delivery);
    Cost previous_pickup{}, previous_delivery{};
    if constexpr (Symmetric) {
        previous_pickup = dist(path[0], pickup);
        previous_delivery = dist(path[0], delivery);
    }
    Cost prefix = std::numeric_limits<Cost>::max();
    int first = -1;
    for (std::size_t k = 0; k + 1 < path.size(); ++k) {
        auto a = path[k], b = path[k + 1];
        const Cost edge = dist(a, b);
        const Cost to_pickup = Symmetric ? previous_pickup : dist(a, pickup);
        const Cost from_delivery = dist(delivery, b);
        const Cost together = to_pickup + middle + from_delivery - edge;
        const int gap = static_cast<int>(k);
        if (best.pickup_gap < 0 || together < best.cost) best = {together, gap, gap};

        const Cost to_delivery = Symmetric ? previous_delivery : dist(a, delivery);
        const Cost drop = to_delivery + from_delivery - edge;
        if (first >= 0 && prefix + drop < best.cost) best = {prefix + drop, first, gap};
        const Cost from_pickup = dist(pickup, b);
        const Cost collect = to_pickup + from_pickup - edge;
        if (first < 0 || collect < prefix) { prefix = collect; first = gap; }
        if constexpr (Symmetric) {
            // 今の右端 b は次の隙間の左端。逆向きの距離も同じなので再計算を省ける。
            previous_pickup = from_pickup;
            previous_delivery = from_delivery;
        }
    }
    return best;
}

// 後ろを先に挿すと、元の隙間番号がずれず、同じ隙間でも集荷が先になる。
template<class Path, class Item, class Cost>
void insert_pair(Path& path, Item pickup, Item delivery, Insertion<Cost> where) {
    if (where.pickup_gap < 0 || where.delivery_gap < where.pickup_gap ||
        static_cast<std::size_t>(where.delivery_gap) + 1 >= path.size())
        throw std::out_of_range("pickup and delivery need two ordered route gaps");
    path.insert(path.begin() + where.delivery_gap + 1, delivery);
    path.insert(path.begin() + where.pickup_gap + 1, pickup);
}
} // namespace ahc_route
#endif // AHC_ROUTE_MOVES_HPP
