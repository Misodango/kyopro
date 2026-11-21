# Independent review of the random-problem rank experiment

This review covers the case selection, official reference data, input generation,
and ranking/uncertainty calculations. The AHC051 adapter was frozen before
system-test scoring; no solver tuning is part of this review. The review also
covers the additional original-contest 150-case comparisons for AHC028 and AHC042.

## Scope and status

The reviewer inspected the official result/input CSV layouts, public-results
JSON, sample-plan metadata, generator scripts, generation provenance, the saved
full-reference validation, and the final aggregation implementation in
`scripts/analyze_random_holdout.py`. The reference reconstruction reports zero
rank mismatches on all 1,158 usernames that match current public results.

The final code audit found no substantive ranking-calculation error. The exact
half-up integer arithmetic, case joins, rank ties, fixed historical field,
control-variate formula, and joint bootstrap weights match the intended method
described below. Numerical verification was deferred until timed solver runs
finished, then completed independently from the raw records. It reproduced the
reported original-case totals/ranks, AHC051 relative totals/subset ranks, exact
control-variate projections, and both 10,000-replicate projected-rank intervals.
All 1,188 official WASM check records agree with their uniquely matching runs.

## Official reference data and score direction

Sources:

- <https://img.atcoder.jp/ahc_standings/ahc051/result.csv>
- <https://img.atcoder.jp/ahc_standings/ahc051/input.csv>
- <https://atcoder.jp/contests/ahc051/tasks/ahc051_a>
- <https://atcoder.jp/contests/ahc051/results/json>

The absolute score is minimized. Each valid result receives a relative score
of `round(1e9 * case_minimum / absolute_score)` and a failure receives zero.
The relative scores, which are maximized, are summed for ranking.

`result.csv` begins with a metadata row (`min`, `1000000000`, visualizer URL).
It is not a case-column header. Each following row is a username followed by
2,000 absolute scores. Failed cases are represented by `-1`; they must be
excluded from case minima and converted to zero relative points. A failed score
must never be treated as the minimum cost. An invalid local solver output must
also receive zero relative points, even if its checker stores absolute `score=0`.

The case named `0000` maps to the first score column after the username; case
index `c` therefore maps to CSV column `c+1`. The official seed is a separate
64-bit value. Local generator seed numbers 0, 1, 2 are not the seeds of the first
three system cases.

Half-up rounding should be used, not Python's ties-to-even `round`. With positive
integer scores `a` and minimum `b`, an exact integer expression is:

```text
(2 * 1_000_000_000 * b + a) // (2 * a)
```

The recorded score range makes this product fit a signed 64-bit integer.
Full totals are at most `2_000 * 1e9`, so they can be stored exactly in int64.
Competition ranks are `1 + number of strictly larger totals`; tied totals share
a rank.

## Historical-field reconstruction

The official matrix contains 1,183 unique usernames and 2,000 cases. Of those
users, 1,102 have at least one valid case and 81 fail every case. Current public
results contain 3,575 entries. Only 1,158 usernames match the historical matrix;
25 matrix names are absent from the current results JSON.

Most extra public entries belong to the zero-score tail: among public names not
in the matrix, 2,394 have `Place=1103`. Another 23 unmatched public names have
positive historical ranks, the first at place 176. Account renaming or other
history changes are possible explanations, but were not independently resolved.
The exact unmatched matrix usernames are retained in
`results/random_holdout/standings/ahc051-reference-validation.json`.

The saved full-reference reconstruction has shape 1,183 × 2,000 and **zero rank
mismatches for all 1,158 matching usernames**. This strongly checks score
direction, treatment of `-1`, case alignment, rounding, and the historical
comparison population. It does not identify the 25 unmatched names.

Use the matrix field as the denominator for the experiment, and separately
describe its 1,102 positive-score participants. Presenting a percentile over all
3,575 public entries would include a very large zero-score tail and can make a
result appear stronger than a comparison against active scoring participants.

`standings/ahc051.json` is a sign-in HTML page despite its extension. It is not a
usable standings JSON source. `standings/ahc051-results.json` contains the parsed
public results used for the name/rank cross-check.

## Sampling and exact system inputs

`results/random_holdout/system_sample.json` records a sample of 100 cases from
the 2,000 official system cases, using sampling seed 20261121. The plan was saved
at 2026-11-21 10:19:23 UTC, before any solver system-test scores were observed.
This is the ranking sample, distinct from the development inputs 0000–0002.

`scripts/generate_ahc051_system_sample.mjs` uses the unmodified official
WebAssembly generator. It passes decimal seed strings directly to `gen`; it
never converts these 64-bit seeds to a JavaScript `Number`. This avoids loss of
integer precision above `2^53`.

The generation script verifies that local seeds 0, 1, and 2 reproduce their
official bundled input files byte for byte. For every system sample it checks
the generated `N`, `M`, and `K` against the official input metadata, and fails
immediately if they differ. The completed provenance contains 100 generated
cases, with case ID, seed, dimensions, path, byte count, and SHA-256 hash.
It also records generator/WASM hashes and the sampling-plan hash.

The reviewer inspected these checks and the completed provenance, without
reading or using the system instances to revise the adapter. Matching all
dimensions is a useful additional check for seed/index errors; byte identity on
three small-seed bundled cases establishes the selected generator's compatibility.

## Three different ranking statements

### 1. Historical full-case rank

For the historical entrants, full 2,000-case relative totals are known. Their
reconstructed ranks can therefore be checked directly against public results.
This verification is exact for the available matrix and matching identities.

### 2. Our rank on the selected 100 cases

Score our frozen output and every historical entrant on **the same 100 cases**,
using the same per-case reference minima. Rank their resulting 100-case totals.
This is an exact subset comparison conditional on the selected sample, and is
the primary empirical ranking statement. It is not an official full-case rank.

If our score beats a historical case minimum, adding us as a hypothetical new
entrant would change that case's normalizer for the whole field. The aggregation
must check for this condition. If none occur, historical normalizers remain
exactly the appropriate ones. Otherwise distinguish a frozen-reference score
from a counterfactual contest recomputation; merely clipping our points at `1e9`
does not recompute every competitor's points.

### 3. A projected full-case rank

Only 100 of our 2,000 potential results are observed. A full-case total and rank
are estimates, even though the historical competitors' full totals are known.
The projection is supplementary and must be labelled accordingly.

## Paired bootstrap for subset rank

Resample the 100 case columns with replacement. In each replicate use the same
resampled columns for our result and every historical participant, then recompute
the subset rank. Resampling each competitor independently would destroy the
paired case comparison and is inappropriate.

Ordinary paired bootstrap intervals describe sensitivity to which cases are in
the sample; they are not an official contest confidence guarantee. The sample
is actually drawn without replacement and covers 5% of the population. Omitting
the finite-population correction gives a slightly wider standard-error scale:
the correction factor is `sqrt((2000-100)/(2000-1))`, approximately 0.975.
For a discrete rank statistic, call the resulting range a bootstrap interval or
estimated range rather than claiming exact finite-sample coverage.

If only one solver seed is evaluated per case, these intervals do not measure
variability across solver random seeds, CPU environments, or alternative adapter
representations. They describe the specified frozen pipeline and observed runs.

## Fixed field-mean control variate

Let `y_j` be our relative points on case `j` and `c_j` the mean historical-field
relative points on that case. The field defining `c_j` must be fixed and reported
consistently, including whether all 1,183 rows or only the 1,102 positive-total
rows are included. The full-population mean of `c_j` is known from the reference
matrix.

For the chosen fixed coefficient `beta=1`, estimate our full total as:

```text
2000 * (mean_sample(y - c) + mean_population(c))
```

Under uniform case sampling this is design-unbiased for the frozen-reference
score total: the sample average of the residual `y-c` has the population residual
mean as its expectation. Fixing the coefficient in advance avoids estimating it
from the same small sample. A control variate does not necessarily reduce variance
for every solver; its usefulness depends on the residual variance.

Bootstrap the paired residuals `y_j-c_j` and add the same known population mean
in every replicate. Compare each projected total with the fixed full historical
totals to obtain a projected-rank interval. This is a different calculation from
bootstrapping the subset ranks: both quantities should have distinct labels.

Also retain the direct sample-mean projection as a transparent reference if
reported. Do not select whichever projection appears most favorable after seeing
the results. Since the rank transformation is nonlinear, an unbiased score-total
estimator does not imply an unbiased rank estimator.

## Final aggregation implementation audit

The following checks were verified in `scripts/analyze_random_holdout.py`:

- `read_experiment` requires the expected run count, valid independent checker
  results, score agreement, a complete error-free official WASM validation,
  unique run keys, and the exact input case/hash set for each problem and method.
- The AHC051 join sorts explicit integer case IDs and checks them against the
  precommitted 100-case sample before indexing the reference columns.
- Historical failures are excluded from minima and mapped to zero relative
  points. Invalid local outputs abort aggregation, so no failed run receives
  false credit or disappears silently from a reported successful experiment.
- Both historical and local relative points use the same integer half-up formula.
  Products are within int64 for the observed score range. Full totals fit int64.
- Historical full ranks are reconstructed and compared with public results again
  during aggregation. Local subset and projected ranks both use strictly larger
  competitor totals, giving the correct competition rank under ties.
- The control field is the mean of all 1,183 historical rows, including zero
  contributions for failures. The coefficient is fixed at 1; it is not fitted
  to or chosen after inspecting our results.
- All 10,000 bootstrap replicates use multinomial case-count weights shared by
  every historical entrant and both tested methods. This is equivalent to
  sampling 100 columns with replacement. Integer-valued subset sums remain
  below `2^53` when computed in float64, so their ties remain exact.
- The projected-score bootstrap resamples the paired residuals and adds the
  fixed full-population control mean. It compares these projected totals with
  fixed historical full totals, while the subset bootstrap resamples historical
  and local subset totals together. The two resulting intervals have separate
  output labels.
- Positive local scores and positive historical minima are required. A local
  cost below a historical minimum stops aggregation with a message requiring
  renormalization; it is not silently clipped or given an inconsistent rank.
- The summary reports the 1,183-row comparison field, 1,102 positive-score
  entrants, the 81 all-failure rows, and matched historical identities.
- Frozen source hashes are checked at aggregation time, and the original-case
  and main experiment binaries must have the same hash.

At initial code-review time all 588 main runs were present and the extra
original-case experiment was still running. After completion, the reviewer
checked all 588 main plus 600 original-case records, their uniquely matching
official WASM check records, expected case/hash sets, frozen source hashes,
common binary hash, seed 0, 1.8-second budget, and sequential-run manifests.
Every output is valid and all 1,188 official-score records agree with the
recorded run score and contain an empty official error.

Two optional defensive improvements were identified, without a current-data
failure: explicitly assert that each recorded solver seed and each manifest
budget/method agrees with the declared summary protocol, and assert that the
last compressed absolute-score curve entry is zero before deriving the count
of positive-score entrants. Current observed metadata and curves satisfy those
conditions. If rank bootstrap percentiles are fractional, outward rounding is
preferable when presenting an integer rank range; retain the raw percentiles in
the machine-readable result.

## Original 150-case comparisons for AHC028 and AHC042

The additional evaluation uses the private seed lists distributed in ALE-Bench
for these two original contests. The ALE-Bench paper states that its full
private evaluation uses the same cases as the original contest's private
leaderboard, and describes using the same public generators for public and
private cases:

- <https://arxiv.org/html/2506.09050v2#A2.SS2>
- <https://huggingface.co/datasets/SakanaAI/ALE-Bench>

The local files `ahc028-ale-private-seeds-strings.json` and
`ahc042-ale-private-seeds-strings.json` each contain exactly 150 unique decimal
seed strings. Neither includes development seed 0, 1, or 2.
`scripts/generate_original_cases.mjs` passes strings to the unmodified official
generators, checks bundled development cases byte for byte, requires all 150
seeds, and records seed-file/generator/input hashes. It refuses to overwrite an
existing input with different bytes. `scripts/benchmark_original_cases.py`
checks frozen sources and the binary before starting, runs cases sequentially,
records the input hashes, and retains the 1.8-second budget and solver seed 0.

For these absolute-score contests, summing scores over the original 150 inputs
provides an exact score-to-historical-rank comparison for the observed outputs.
It is stronger evidence than multiplying the mean of 97 local cases by 150.
The aggregation keeps these two comparisons separate. Running on a different
CPU is still not equivalent to an actual AtCoder judge submission, even when
the inputs and score calculation match exactly.

The compressed historical rank curves were checked directly:

| Contest | Distinct score groups | Final zero-score group | Positive-score entrants |
| --- | ---: | ---: | ---: |
| AHC028 | 819 | rank 894 | 893 |
| AHC042 | 871 | rank 983 | 982 |

Ranks strictly increase and scores strictly decrease across each compressed
curve. Every curve rank has a corresponding historical performance entry.
The implementation chooses the first historical score less than or equal to
the new score. This returns the correct rank for equal scores, scores between
groups, and scores above the historical maximum. The final zero-score group
covers every legal nonnegative total. Its associated performance is labelled
`historical_performance_at_rank`: it is a historical lookup, not a newly earned
AtCoder rating or a claim that this benchmark meets every ALE-Bench protocol.

## Final independent numerical verification

After all timed runs completed, a separate calculation read the run records and
official reference CSVs directly, without calling the aggregation functions.
It summed original-case scores with Python integers and counted historical
score-group multiplicities above each total. It reproduced:

| Contest / method | Original 150-case score | Historical score-mapped rank |
| --- | ---: | ---: |
| AHC028 baseline | 1,041,087 | 327 |
| AHC028 portfolio | 1,055,202 | 250 |
| AHC042 baseline | 433,585 | 635 |
| AHC042 portfolio | 443,895 | 497 |

Both original datasets contain exactly cases 0000–0149, with 150 unique seed
strings in the recorded order. All 300 generated input files match their
provenance hashes. Each method has exactly one run for every input.

For AHC051, the independent calculation used `divmod(1e9 * minimum, cost)` and
rounded upward when twice the remainder was at least the denominator. This
reconstructed all historical relative points and again reproduced all 1,158
matching public ranks. The independent results for our two methods are:

| Method | Relative total on 100 cases | Exact subset rank | Projected full relative total | Projected full rank | Projected-rank bootstrap 95% |
| --- | ---: | ---: | ---: | ---: | ---: |
| Baseline | 11,049,737,319 | 492 | 237,726,382,095.2443 | 497 | 479–512 |
| Portfolio | 12,183,147,917 | 377 | 260,394,594,055.2443 | 384 | 378–398 |

The projected totals were also calculated as exact fractions:
`281230310018674 / 1183` for baseline and `308046804767354 / 1183` for portfolio.
These agree with the reported floating-point totals within 0.001 point. The
100-case ranks are exact comparisons on the selected cases; the full ranks
remain projections even when their arithmetic is verified exactly.

Three portfolio rounding anchors checked against the raw historical matrix are:

| System case | Historical minimum cost | Portfolio cost | Relative points |
| --- | ---: | ---: | ---: |
| 0005 | 126,315,207 | 761,927,228 | 165,783,821 |
| 0810 | 87,247,913 | 726,162,565 | 120,149,285 |
| 1967 | 148,508,711 | 726,216,925 | 204,496,351 |

The reviewer independently regenerated 10,000 bootstrap draws using separate
weighted own-score and historical-control totals, followed by a sorted-total
rank lookup. Both projected-rank intervals matched the summary exactly. This
verifies the recorded numerical intervals; it does not change their statistical
limitations described above.

Finally, every paired comparison improved strictly in the correct score
direction: 97 local AHC028 cases, 97 local AHC042 cases, 100 system AHC051 cases,
150 original AHC028 cases, and 150 original AHC042 cases. Across **594 pairs**,
there were **594 improvements, zero ties, and zero regressions**. This is an
empirical result for these frozen runs, not a guarantee of improvements on every
unseen case or every future problem.

No additional solver testing or tuning is required by this ranking review.
