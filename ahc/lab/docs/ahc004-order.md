# AHC004: rule-decoder order ablation

This experiment changes **only the representation and its generic variable
type**. It does not add a problem-specific search neighborhood.

| Property | `ahc004` | `ahc004_order` |
|---|---|---|
| Search variables | 400 categorical board cells | Permutation of M input words |
| Decoder | Direct board | Greedy compatible word placement in genome order |
| Initial output | Longest-first greedy board | Exactly the same board |
| Score | Official AHC004 score | Same scorer instance implementation |
| Generic moves | Categorical mutations | Permutation mutations |
| Output space | Every legal board | Boards reachable by this greedy decoder |

The word-order decoder starts with an empty board. It processes each word,
chooses a compatible toroidal placement with maximum overlap, and skips the
word if none exists. Tie order, blank handling, and output formatting are
identical to the original raw-board initialization. The implementation is
shared in `AHC004::decode_order` to prevent drift.

This directly explores the user's proposed approach: implement a construction
rule once, then let a generic optimizer change the order of decisions. A
change in one genome position can now reconstruct many board cells in a
coordinated way, without the engine knowing what a word or a torus is.

The tradeoff is substantial: each evaluation rebuilds the board, rather than
just scoring 400 supplied cells. Any comparison should use the same wall-clock
budget as well as show evaluation counts. An improvement under an equal
evaluation budget alone would not establish improved computational efficiency.
The decoder also narrows the solution family, and no optimality claim follows.

## Validation

Run `python3 tests/ahc004_order_validation.py`. For official development seeds
0–4 it checks the initial, random-order, and perturbed-order cases against the
independent Python output scorer (15 comparisons). It also verifies that all
five initial output files are byte-identical to SHA-256 snapshots captured
**before** the original initializer was refactored. The test reports measured
decoder-plus-score runtime per evaluation (10 repeats per case).

Input cases and provenance are reused from `data/ahc004`; no separate copied
dataset is needed. Official task:
https://atcoder.jp/contests/ahc004/tasks/ahc004_a
