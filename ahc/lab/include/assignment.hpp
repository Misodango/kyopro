#pragma once
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

namespace ahc {
// Maximum-weight perfect assignment for a square, finite weight matrix.
// Returns column_for_row. O(n^3) time, O(n) extra memory.
// Primal-dual Hungarian algorithm; no problem-specific scoring assumptions.
inline std::vector<int> maximum_weight_assignment(
        const std::vector<std::vector<double>>& weight) {
    const int n=static_cast<int>(weight.size());
    for(const auto& row:weight) {
        if(static_cast<int>(row.size())!=n)
            throw std::invalid_argument("assignment matrix must be square");
        for(double value:row)if(!std::isfinite(value))
            throw std::invalid_argument("assignment weights must be finite");
    }
    std::vector<double> row_potential(n+1),column_potential(n+1);
    std::vector<int> matched_row(n+1),previous_column(n+1);
    for(int row=1;row<=n;++row) {
        matched_row[0]=row;
        int column=0;
        std::vector<double> slack(n+1,std::numeric_limits<double>::infinity());
        std::vector<bool> used(n+1,false);
        do {
            used[column]=true;
            const int active_row=matched_row[column];
            int next_column=0;
            double delta=std::numeric_limits<double>::infinity();
            for(int candidate=1;candidate<=n;++candidate)if(!used[candidate]) {
                const double reduced=-weight[active_row-1][candidate-1]
                    -row_potential[active_row]-column_potential[candidate];
                if(reduced<slack[candidate]) {
                    slack[candidate]=reduced;
                    previous_column[candidate]=column;
                }
                if(slack[candidate]<delta) {
                    delta=slack[candidate];
                    next_column=candidate;
                }
            }
            for(int candidate=0;candidate<=n;++candidate) {
                if(used[candidate]) {
                    row_potential[matched_row[candidate]]+=delta;
                    column_potential[candidate]-=delta;
                } else slack[candidate]-=delta;
            }
            column=next_column;
        } while(matched_row[column]!=0);
        do {
            const int previous=previous_column[column];
            matched_row[column]=matched_row[previous];
            column=previous;
        } while(column!=0);
    }
    std::vector<int> column_for_row(n);
    for(int column=1;column<=n;++column)
        column_for_row[matched_row[column]-1]=column-1;
    return column_for_row;
}
} // namespace ahc
