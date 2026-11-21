#pragma once
#include "ahc004.hpp"

namespace ahc {
// Representation ablation: optimize the construction rule's item order,
// while reusing exactly the same decoder, initial board, and official scorer.
class AHC004Order final : public Problem {
    AHC004 board_;
public:
    explicit AHC004Order(std::istream& in) : board_(in) {}
    std::string name() const override {return "ahc004_order";}
    Schema schema() const override {
        int m=board_.word_count();
        return {{{0,m,Kind::Permutation,0,m-1,"word-order"}}};
    }
    Genome initial(std::mt19937_64&) const override {return board_.longest_first_order();}
    Evaluation evaluate(const Genome& order) const override {
        try {return board_.evaluate(board_.decode_order(order));}
        catch(const std::invalid_argument&) {return {};}
    }
    void write_solution(const Genome& order,std::ostream& out) const override {
        board_.write_solution(board_.decode_order(order),out);
    }
};
} // namespace ahc
