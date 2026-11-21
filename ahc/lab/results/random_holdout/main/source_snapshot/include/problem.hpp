#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace ahc {
using Genome = std::vector<int>;
enum class Kind { Integer, Categorical, Permutation };
struct Block {
    int begin, end; // half-open coordinates in the genome
    Kind kind;
    int lo, hi; // inclusive; permutation normally 0..(end-begin-1)
    std::string name;
    int active_prefix = -1; // optional subset prefix in a full permutation
};
struct Schema {
    std::vector<Block> blocks;
    int size() const { return blocks.empty() ? 0 : blocks.back().end; }
};
struct Evaluation {
    double utility = -1e100; // maximized search objective; not necessarily official score
    double score = 0;       // official score; direction declared by the problem
    bool feasible = false;
};
class Problem {
public:
    virtual ~Problem() = default;
    virtual std::string name() const = 0;
    virtual bool score_is_maximized() const { return true; }
    virtual Schema schema() const = 0;
    virtual Genome initial(std::mt19937_64& rng) const = 0;
    virtual Evaluation evaluate(const Genome& x) const = 0;
    virtual void write_solution(const Genome& x, std::ostream& out) const = 0;
};
inline int randint(std::mt19937_64& rng, int lo, int hi) {
    return std::uniform_int_distribution<int>(lo, hi)(rng);
}
inline double uniform01(std::mt19937_64& rng) {
    return std::generate_canonical<double,53>(rng);
}
} // namespace ahc
