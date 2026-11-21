# Independent engine and benchmark review

Reviewed scope: `include/problem.hpp`, `include/search.hpp`, `src/main.cpp`,
`scripts/benchmark.py`, and the AHC073/AHC074 integrations. This review does not
certify every other adapter or the mathematical-programming backend.

## Executed checks

Run `python3 tests/test_engine.py` to rebuild and repeat the engine checks.
All checks passed on the reviewed source, including the `portfolio` method.

| Check | Executed coverage | Result |
| --- | ---: | --- |
| Mixed integer, categorical, and permutation mutations | 120,000 mutations | Domain bounds and permutation membership preserved |
| Constant and singleton blocks | 600 mutations | Valid throughout |
| Large signed integer ranges | 20,000 mutations, bounds -2e9 through 2e9 | Valid throughout |
| Deterministic fixed-iteration search | Four methods × five seeds, each repeated | Identical genomes, scores, proposal counts, and operator statistics |
| Official-score nonregression | Same 20 paired method/seed cases | Never worse than the feasible initial solution |
| Infeasible-proposal fallback | Four methods, all changed genomes rejected | Initial feasible solution retained |
| Minimizing official objective | Four methods on an exact toy problem | Lowest cost retained |
| Nonmonotone surrogate | Toy problem with utility/official-score conflict | Best official score retained |
| Invalid time budgets | `nan`, `inf` | Rejected promptly |
| Invalid iteration budget | `-1` | Rejected promptly |
| Initialization longer than budget | 8 ms initialization and 10 μs budget | Feasible result returned, zero search proposals; deadline is soft |

AHC073 separately passed 40 full output replays, including random genomes, and
an exhaustive small-coordinate check of its one-teleport path formula.
AHC074 passed the official illustrative transcript, hidden-paper rejection,
causal-prefix checks, five full generated-input replays, and 200 independently
replayed outputs from two policies on 100 official bundled cases.

## Correctness issues fixed before the main benchmark

1. Integer mutation previously narrowed a large step range to `int`, which
   could overflow for wide signed domains. Step sampling now uses `long long`.
2. Nonfinite wall-time budgets could prevent termination, and a negative
   iteration argument could wrap to a huge unsigned value. Both are rejected.
3. Retaining only the best surrogate utility could degrade the official
   objective. The incumbent is now selected by the declared official score
   direction, with utility only breaking official-score ties.
4. The API now distinguishes maximizing and minimizing official scores.
5. Nonfinite candidate utility/score values are rejected, and adaptive rewards
   are clamped to a nonnegative range.

## What the current methods actually do

All proposal operators use only declared variable types and bounds. They do
not switch on an AHC problem identifier. Decoders and initial solutions remain
problem-specific; choosing a representation is meaningful problem knowledge.

Temperature calibration uses the median nonzero absolute utility difference
observed during the first 64 proposal attempts. Infeasible and unchanged
proposals still consume attempts. Calibration is included in the same search
budget and is not a separately tuned oracle. If no usable difference is
observed, the implementation retains its fallback scale.

`adaptive` adjusts operator sampling weights from new-incumbent rewards and
periodically returns to its incumbent. Those are resets to a known solution,
not fresh independently sampled restarts. `portfolio` uses hill climbing for
the first 20%, annealing for the middle 60%, and hill climbing for the last 20%,
with resets at the phase boundaries. These are policies to compare empirically;
the code and review do not establish that either dominates plain hill climbing.

## Runtime and interface limits

The timer starts before input parsing and initialization, but initialization,
evaluation, and output serialization are not preemptible. A search evaluation
can cross the requested deadline, and a slow initializer can use more than the
whole budget before the first proposal. Engine-reported elapsed time also
precedes final solution serialization. Use the recorded process wall time when
assessing runtime, and leave a contest-specific margin. This is not a hard
real-time deadline guarantee.

A new adapter must provide a nonempty, internally consistent schema and a
finite feasible initial solution. The engine does not solve arbitrary initial
constraint satisfaction or repair arbitrary malformed schemas. When later
proposals are infeasible, it retains a known feasible incumbent. Independent
output checking remains necessary, because an incorrect adapter can claim a
solution is feasible or report an incorrect score.

Fixed-iteration reproducibility is verified for the same compiled build.
Wall-time runs are intentionally sensitive to runtime variation; a common
seed does not make their iteration counts identical. Cross-platform bitwise
identity is not asserted for standard-library random distributions.

## Benchmark interpretation

- Use the same input and solver seed for every method. Current initializers
  are deterministic; future stochastic initializers must still be paired.
- Use one worker for timing comparisons. Multiple workers are useful for
  throughput runs but introduce CPU contention into time-limited search.
- Keep smoke/development cases separate from final cases. Cases 0–2 were
  inspected during development; later untouched input IDs can test instance
  generalization after freezing the engine. A source hash records that freeze.
- Separating instances from the same problem is not the same as holding out
  entire problem families. Broad claims about all 74 contests need substantially
  more adapters and a frozen procedure for unseen problems.
- Compare official scores within each problem. Different scoring scales and
  transformations make raw cross-problem means meaningless. If several solver
  seeds are used per input, confidence intervals should resample inputs rather
  than pretending all solver runs are independent inputs.
- A stronger rule-based initial solution and a better decoder can matter more
  than changing the optimizer. A representation ablation must keep those
  differences explicit.
- AHC074 is a causal online policy baseline, not an offline optimizer result.
  Its hidden future requests must remain tester-only. Improving a handwritten
  policy over the official sample is not evidence of generic-search improvement.
- Official bundled inputs and independent local replay do not establish an
  AtCoder rank, relative contest score, or official accepted submission.

No remaining correctness blocker was found in the reviewed engine before the
primary benchmark. Remaining uncertainties concern search quality, restricted
representations, runtime portability, and generalization breadth.
