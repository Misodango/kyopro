# AHC001 finite-candidate MILP review

## Follow-up completed

The proposed controlled experiment below has now been executed with highspy / HiGHS
1.16.0, one thread: 20 inputs per mode at one second and five inputs per mode at
five seconds, for 50 runs. All returned outputs passed independent validation,
and each cold/warm pair used matching candidate-pool and model hashes. At one
second, the mean score gains were 1.67% for cold starts and 1.90% for warm starts;
at five seconds on the smaller subset, they were 4.83% and 4.79%. These are solver
budgets, not end-to-end process limits. See [the completed experiment results](experiment-results.md)
and `results/highspy/runs.jsonl` for the final measurements. The rest of this
document preserves the review of the original SciPy experiment and the protocol
that motivated the separate follow-up; it should not be read as the current
installation or execution status.

Reviewed files: `tools/milp001.py` and the 20 records in
`results/milp/runs.jsonl` for official bundled inputs 0030–0049. This is a
review of one model and one implementation, not a conclusion about all MILP
solvers or all AHC problems.

## What the recorded experiment establishes

With a nominal one-second HiGHS solver limit and a target of 24 candidates per
item, **none of the 20 calls improved on the supplied constructive baseline**.
Every call reached its time limit, and the wrapper returned a valid baseline.
The mean returned score was 848,094,621.25.

It is inaccurate to describe these runs as finding no feasible incumbent.
`used_solver_incumbent=false` records whether the wrapper selected a solver
answer over the baseline. All 20 records contain finite MIP gaps and dual
bounds. They do not retain `result.x`, `result.fun`, or the rejection reason.
Consequently, solution absence, invalid decoding, and a valid but weaker solver
incumbent were not recorded separately.

SciPy defines its relative MIP gap using the difference between its primal
objective and dual bound, divided by the magnitude of the primal objective
([SciPy `milp` reference](https://docs.scipy.org/doc/scipy/reference/generated/scipy.optimize.milp.html)).
Here the model minimizes a negative satisfaction sum. If its negative primal
and dual objectives are `P` and `D`, and the recorded gap is `g`, then
`P = D / (1+g)`. Applying this relation to the logs implies internal incumbent
scores of approximately 389 million to 818 million, all below their respective
baselines; their mean is approximately 587 million. **These are reconstructed
values, not saved solver objectives.** They support the explanation that the
solver spent the short run discovering solutions weaker than one already known
outside the solver.

The logged gap belongs to that internal incumbent. It does not describe the
better solution ultimately returned by the wrapper. The mean logged gap is
61.28%; combining the same finite-pool dual bounds with the retained baselines
instead gives an approximately 8.91% mean gap, ranging from 3.64% to 20.56%.
These are bounds for the candidate model only, not the full AHC001 problem.

## Formulation and exactness within the pool

For each item `i`, let `C_i` be its generated rectangles, and let `v_c` be the
published satisfaction of candidate `c`. Introduce one binary variable `z_c`:

```text
maximize   sum_c v_c z_c
subject to sum_{c in C_i} z_c = 1              for each item i
           z_a + z_b <= 1                     for every overlapping pair
           z_c in {0,1}
```

The code implements minimization of the negative objective. It enumerates each
cross-owner pair once, using strict positive-area overlap. Same-owner overlap
constraints are unnecessary because exactly one candidate is selected. Thus
integer feasible selections correspond exactly to nonoverlapping selections
from this pool. Multiplication by `1e9/n` and final rounding are monotone, so
maximizing the unrounded sum maximizes the published rounded score within the
pool.

Every supplied baseline rectangle is explicitly inserted in its item's pool.
Selecting those rectangles gives a feasible model solution because the baseline
already passes the independent checker. The retained outputs in all 20 cases
were additionally checked for own-anchor inclusion: all 1,886 rectangles
contain their respective anchors.

The other candidates are required to contain their own anchors. A rectangle
that contains another item's anchor can therefore be pruned from this pool,
because every candidate for that other item would intersect it. This pruning is
valid **under the pool's anchor-containing representation**.

The official problem permits a rectangle to omit its requested anchor, receiving
zero satisfaction for that item. Own-anchor inclusion is therefore a modelling
restriction rather than a general legality requirement
([AHC001 statement](https://atcoder.jp/contests/ahc001/tasks/ahc001_a)).
The existing `--baseline` checker accepts any legal output, but `build_pool`
assigns the unconditional area-based value to its inserted baseline rectangle.
For an externally supplied legal baseline that omits an anchor, that value would
be incorrect. This does not affect the recorded constructive baselines. The new
warm-start prototype rejects such unsupported baselines explicitly.

There are several additional restrictions: finite sampling, a limited aspect
ratio distribution, fixed area factors, and at most roughly 24 alternatives per
item. Some items receive fewer than 24 alternatives because generated candidates
are rejected. An optimum of this pool is not an optimum over all integer
rectangles. Furthermore, a solver's optimal status under `mip_rel_gap=1e-5`
means optimal within the configured numerical/gap tolerances, not a symbolic
zero-gap certificate for the full contest.

## Size and timing of the recorded cold runs

| Recorded quantity | Minimum | Mean | Maximum |
| --- | ---: | ---: | ---: |
| Binary variables | 1,186 | 2,219.75 | 4,495 |
| Pairwise conflict constraints | 21,519 | 40,184.9 | 85,017 |
| Model construction seconds | 0.0540 | 0.1389 | 0.3374 |
| Solver-call wall seconds | 1.0156 | 1.0917 | 1.5713 |
| Recorded total seconds | 1.0759 | 1.2322 | 1.7183 |
| Separate baseline process seconds | 0.00248 | 0.00347 | 0.00586 |

In `milp001.solve`, the timer starts **after** importing NumPy and SciPy. Its
`total_seconds` covers construction, the solver call, and validation, but omits
those imports and the separately timed baseline process. It also omits parent
process/interpreter startup and CLI output-file writes. The solver's one-second
option is therefore not a one-second end-to-end comparison with the C++ search
engine. The recorded solver calls themselves exceeded one second, sometimes
substantially. No import duration was recorded, so one should not invent a
full cold-process duration from these logs.

The pairwise conflict model can also have a weak fractional relaxation. A set
of mutually conflicting candidates can each receive fractional weight even
when their total exceeds one, unless the solver derives a stronger inequality.
This is a formulation issue worth examining, but the present logs do not show
how solver time divided between presolve, relaxation, heuristics, and branching.
They do not justify assigning a measured fraction of runtime to any phase.

## Why an actual MIP start is the next controlled experiment

The public SciPy `milp` signature exposes coefficients, constraints, bounds,
integrality, and options; it does not accept an initial assignment. In the
current code the known baseline is retained by the outer Python wrapper but is
never passed to HiGHS. Its presence among thousands of candidate columns does
not tell the solver which jointly feasible selection is already available.

The official HiGHS documentation supports supplying a full or partial integer
assignment through `setSolution`; a feasible assignment can provide the solver
with an initial primal bound
([HiGHS MIP starts](https://ergo-code.github.io/HiGHS/stable/guide/further/#MIP)).
`tools/milp_warmstart.py` is a separate prototype using the public `highspy`
interface. It does not change the engine or previously benchmarked model code.

The prototype:

- Reuses `milp001.build_pool` with the same target count and candidate seed.
- Builds the same one-per-owner and pairwise-conflict formulation.
- Locates every baseline rectangle and sets **all** binary values, including
  zeros, in a complete `HighsSolution`.
- Checks that the start satisfies the actual matrix, and that its model score
  matches the independent output checker.
- Calls `setSolution` before `run`, retaining the checked baseline regardless
  of what the solver subsequently returns.
- Provides `--cold-start` as a same-interface, same-version control.
- Records candidate-pool hash, coefficient sum, columns/rows/nonzeros, solver
  version, actual primal presence/objective, independent candidate validity,
  rejection reason, and both solver-internal and returned-solution pool gaps.
- Separately measures imports, construction, solver setup, start submission,
  solving, and the complete call. CLI script elapsed time additionally includes
  baseline creation and output writing, with interpreter startup explicitly
  excluded.

The public model/solution structures are documented in
[HiGHS Python examples](https://ergo-code.github.io/HiGHS/stable/interfaces/python/example-py/)
and [HighsSolution](https://ergo-code.github.io/HiGHS/stable/structures/structs/HighsSolution/).
At the time this review was written, `highspy` was not installed and the new
prototype had only passed Python syntax parsing. Installation and solver runs
were deliberately deferred until the isolated main timing benchmark finished.
Later execution results, if produced, must be recorded separately rather than
retroactively attributed to the original 20 cold runs.

## Proposed follow-up after the primary benchmark

Compare cold and warm runs through the same `highspy` version and thread count,
with identical pool hashes, at one and five seconds. Keep candidate count 24 and
seed 0 fixed for this diagnostic. The comparison with the earlier SciPy runs
also involves possible backend-version/threading differences, so only the
same-interface pair isolates the MIP-start effect.

For example, after installing the optional dependency:

```bash
python3 tools/milp_warmstart.py data/ahc001/0030.txt \
  --baseline results/milp/0030.txt --seconds 1 --candidates 24 --seed 0 \
  --threads 1 --output results/milp-warm/0030.txt \
  --report results/milp-warm/0030.json --solver-log results/milp-warm/0030.log

python3 tools/milp_warmstart.py data/ahc001/0030.txt \
  --baseline results/milp/0030.txt --seconds 1 --candidates 24 --seed 0 \
  --threads 1 --cold-start --output results/milp-cold/0030.txt \
  --report results/milp-cold/0030.json --solver-log results/milp-cold/0030.log
```

Because the original test outcomes have now been examined, this is a diagnostic
follow-up on those cases, not an untouched final test of a newly tuned pipeline.
If warm starts help but global models remain slow, subsequent experiments can
fix most items to the current solution and reoptimize a small conflicting subset,
or add stronger conflict inequalities. Neither approach has been validated by
the current experiment.

The supported conclusion remains narrow: **this cold-start finite-candidate
formulation did not improve its known baseline within the tested solver budget**.
It does not demonstrate that mathematical programming cannot help AHC, that all
candidate formulations are weak, or that a warm-started hybrid would fail.
