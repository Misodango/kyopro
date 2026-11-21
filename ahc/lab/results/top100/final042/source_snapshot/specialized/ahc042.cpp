// AHC042 example for the reusable beam-search and path-reduction kernels.
// Original implementation; no participant solver source was used.
#include <bits/stdc++.h>
#include "../include/beam_search.hpp"
using namespace std;
using Clock = chrono::steady_clock;
constexpr int N = 20;
constexpr uint32_t MASK = (1u << N) - 1;

struct State {
    // Each piece type is stored as 20 rows followed by 20 columns.
    array<uint32_t, 40> x{}, o{};
    uint64_t hash = 0;
    int count = 0;
};
uint64_t zobrist[2][400];
float distance_power[64];
uint64_t splitmix(uint64_t& seed) {
    uint64_t x = (seed += 0x9e3779b97f4a7c15ULL);
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

float heuristic(const State& state) {
    float result = 0;
    for (int row = 0; row < N; row++) {
        uint32_t remaining = state.x[row];
        while (remaining) {
            int col = __builtin_ctz(remaining);
            remaining &= remaining - 1;
            uint32_t rf = state.o[row], cf = state.o[N + col];
            int distance = 100;
            if (!(rf & ((1u << col) - 1))) distance = min(distance, col + 1);
            if (!(rf & ~((1u << (col + 1)) - 1))) distance = min(distance, N - col);
            if (!(cf & ((1u << row) - 1))) distance = min(distance, row + 1);
            if (!(cf & ~((1u << (row + 1)) - 1))) distance = min(distance, N - row);
            // A trapped Oni needs additional board rearrangement. This is a
            // heuristic penalty, not an admissible lower bound on move count.
            if (distance == 100) distance = min({col + 1, N - col, row + 1, N - row}) + 10;
            result += distance_power[distance];
        }
    }
    return result;
}

State advance_board(const State& state, int move) {
    State next = state;
    int line = move % N, direction = move / N;
    int index = direction < 2 ? line : N + line;
    uint32_t old_x = state.x[index], old_o = state.o[index];
    uint32_t new_x, new_o;
    if (direction % 2 == 0) {new_x = old_x >> 1; new_o = old_o >> 1;}
    else {new_x = (old_x << 1) & MASK; new_o = (old_o << 1) & MASK;}
    next.x[index] = new_x; next.o[index] = new_o;
    for (int type = 0; type < 2; type++) {
        uint32_t difference = type ? old_o ^ new_o : old_x ^ new_x;
        auto& cells = type ? next.o : next.x;
        while (difference) {
            int position = __builtin_ctz(difference);
            difference &= difference - 1;
            int row = direction < 2 ? line : position;
            int col = direction < 2 ? position : line;
            int transposed = direction < 2 ? N + position : position;
            cells[transposed] ^= 1u << line;
            next.hash ^= zobrist[type][row * N + col];
        }
    }
    next.count -= __builtin_popcount(old_x) - __builtin_popcount(new_x);
    return next;
}

struct Adapter {
    using Action = int;
    uint64_t hash(const State& state) const {return state.hash;}
    bool is_goal(const State& state) const {return state.count == 0;}
    float heuristic(const State& state) const {return ::heuristic(state);}
    State transition(const State& state, Action move) const {return advance_board(state, move);}
    bool is_legal(const State& state, Action move) const {
        int direction = move / N, line = move % N;
        int index = direction < 2 ? line : N + line;
        return !(state.o[index] & (1u << (direction % 2 == 0 ? 0 : N - 1)));
    }
    template<class Emit> void actions(const State& state, const Emit& emit) const {
        for (int direction = 0; direction < 4; direction++) for (int line = 0; line < N; line++) {
            int move = direction * N + line;
            // Omit lines containing no Oni to keep branching bounded.
            if (state.x[direction < 2 ? line : N + line] && is_legal(state, move)) emit(move);
        }
    }
};

vector<int> fallback(State state) {
    // The initial board guarantees a Fuku-free escape ray for every Oni.
    // Restoring after each removal preserves this guarantee for survivors.
    vector<int> result;
    while (state.count) {
        int distance = 1000, move = -1;
        for (int direction = 0; direction < 4; direction++) for (int line = 0; line < N; line++) {
            int index = direction < 2 ? line : N + line;
            uint32_t x = state.x[index], o = state.o[index];
            if (!x) continue;
            int steps = direction % 2 == 0 ? __builtin_ctz(x) + 1 : N - (31 - __builtin_clz(x));
            bool safe = direction % 2 == 0 ? !(o & ((1u << steps) - 1)) : !(o & ~((1u << (N - steps)) - 1));
            if (safe && steps < distance) {distance = steps; move = direction * N + line;}
        }
        if (move < 0) throw runtime_error("Initial escape-ray guarantee violated");
        for (int k = 0; k < distance; k++) {state = advance_board(state, move); result.push_back(move);}
        if (!state.count) break;
        int opposite = ((move / N) ^ 1) * N + move % N;
        for (int k = 0; k < distance; k++) {state = advance_board(state, opposite); result.push_back(opposite);}
    }
    return result;
}

int main(int argc, char** argv) {
    auto started = Clock::now();
    ios::sync_with_stdio(false); cin.tie(nullptr);
    double seconds = 1.8; uint64_t seed = 0; int width = 600; float exponent = -1;
    for (int i = 1; i < argc; i += 2) {
        if (i + 1 == argc) return 2;
        string key = argv[i];
        if (key == "--seconds") seconds = stod(argv[i + 1]);
        else if (key == "--seed") seed = stoull(argv[i + 1]);
        else if (key == "--width") width = stoi(argv[i + 1]);
        else if (key == "--power") exponent = stof(argv[i + 1]);
        else return 2;
    }
    if (seconds <= 0 || width <= 0) return 2;
    for (auto& type : zobrist) for (auto& entry : type) entry = splitmix(seed);
    State initial; int n; cin >> n; if (n != N) return 2;
    for (int row = 0; row < N; row++) {
        string cells; cin >> cells; if (cells.size() != N) return 2;
        for (int col = 0; col < N; col++) if (cells[col] != '.') {
            if (cells[col] != 'x' && cells[col] != 'o') return 2;
            int type = cells[col] == 'x' ? 0 : 1;
            auto& bits = type ? initial.o : initial.x;
            bits[row] |= 1u << col; bits[N + col] |= 1u << row;
            initial.hash ^= zobrist[type][row * N + col];
            if (!type) initial.count++;
        }
    }
    vector<int> best = fallback(initial);
    auto elapsed = [&] {return chrono::duration<double>(Clock::now() - started).count();};
    auto deadline = [&](double fraction) {return started + chrono::duration_cast<Clock::duration>(chrono::duration<double>(seconds * fraction));};
    Adapter adapter; uint64_t expanded = 0; int max_depth = 0, passes = 0;
    vector<float> powers = exponent >= 0 ? vector<float>{exponent} : vector<float>{0.5f, 1.0f, 0.8f, 0.35f, 0.65f};
    for (float power : powers) {
        if (elapsed() > seconds * 0.93) break;
        for (int i = 0; i < 64; i++) distance_power[i] = powf(float(i), power);
        auto result = ahc::beam_search(initial, adapter, ahc::BeamOptions{width, min(200, int(best.size()) - 1), 80}, deadline(0.945));
        if (result.solved) best = std::move(result.actions);
        expanded += result.expanded; max_depth = max(max_depth, result.depth); passes++;
    }
    int before_reduction = int(best.size());
    ahc::reduce_actions(initial, best, adapter, deadline(0.99));
    for (int move : best) cout << "LRUD"[move / N] << ' ' << move % N << '\n';
    cerr << "{\"operations\":" << best.size() << ",\"before_reduction\":" << before_reduction
         << ",\"seconds\":" << elapsed() << ",\"passes\":" << passes << ",\"depth\":" << max_depth
         << ",\"expansions\":" << expanded << "}\n";
}
