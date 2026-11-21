# Classic AHC adapters: representation and validation

All three adapters use the shared `Problem` interface. They implement parsing,
typed decision variables, deterministic rule-based initialization, an objective,
and official-format output. They do **not** supply search neighborhoods, search
temperature schedules, or problem-specific acceptance rules to the engine.
This still requires problem-specific modeling; the amount is disclosed below.

## AHC004: Alien's Genome Assembly

Official statement: https://atcoder.jp/contests/ahc004/tasks/ahc004_a

- Representation: all 400 board cells, each a categorical variable in
  `{A,B,C,D,E,F,G,H,.}`. The representation covers every legal output board.
- Initial solution: longest strings first; insert each at a compatible toroidal
  horizontal/vertical location with the most existing matching cells; skip a
  string if no compatible placement exists. Remaining cells stay blank.
- Objective: exact official matched-word fraction, including duplicate input
  words, and the official extra-blank reward if all words match.
- Implementation: an Aho–Corasick automaton recognizes all required words in
  cyclic rows and columns. This accelerates scoring but does not change it.
- Limitation: generic single-cell changes face severe plateaus on long words.
  This adapter deliberately does not insert whole words during search; such an
  operator would be a problem-specific neighborhood and should be a separate
  experimental condition.

## AHC006: Food Delivery

Official statement: https://atcoder.jp/contests/ahc006/tasks/ahc006_a

- Representation: a permutation of 1,000 order IDs whose first 50 are selected,
  plus a permutation of 100 event tokens. Each selected-order slot has two
  tokens; its first token occurrence decodes to pickup and second to delivery.
- The decoder enforces precedence and keeps exactly 50 distinct orders. Every
  order selection and feasible ordering of its 100 required events is
  representable. Intermediate transit coordinates can be omitted without
  increasing Manhattan distance. When several events share one coordinate,
  the decoder can emit repeated equal coordinates at zero travel cost. Thus
  representing required events explicitly does not exclude a shorter route.
- Initial solution: rank orders by the length of their individual depot tour,
  select the first 50, and repeatedly visit the nearest currently legal event.
- Objective: negative route distance for optimization; rounded official
  `1e8/(1000+distance)` for reported score.
- The `active_prefix=50` field is generic subset metadata; it lets the engine
  avoid spending every mutation on the unused suffix. No geometric move is
  supplied by this adapter.

## AHC012: AtCoder 10th Anniversary

Official statement: https://atcoder.jp/contests/ahc012/tasks/ahc012_a

- Representation: 100 cuts, each with a mode (disabled, vertical, horizontal)
  and an integer position from -9,999 to 9,999.
- **Restriction:** arbitrary slanted lines are legal in the original task but
  absent from this representation. Results measure the generic optimizer
  within the axis-parallel family, not unrestricted AHC012 optimization.
- Initial solution: a regular grid; its number of lines is derived from the
  requested number of pieces and the fraction of a square occupied by a disk.
- Objective: exact number of requested pieces served in this family. Points
  directly on cuts are removed, as the official rules require. Duplicate cuts
  do not create extra regions. Reported score is the official rounded ratio.
- The independent Python scorer uses full cross products and side signatures;
  it also checks arbitrary slanted lines and is independent of the C++ sorted
  grid-cell scoring algorithm.

## Input provenance

`data/ahc004`, `data/ahc006`, and `data/ahc012` each contain 100 official
pregenerated local-test inputs, seeds 0–99. Their source archive URLs and
individual SHA-256 hashes are recorded in each directory's `provenance.json`.
They are official local-test inputs, not a claim of access to hidden contest
test data. Source Rust scorer code was inspected while implementing the
adapters; the benchmark uses independently written C++ and Python scorers.

The fallback `generate(seed)` Python functions follow the distributions in the
statements but use Python's RNG. Their numeric seeds are **not** equivalent to
the official ChaCha20 generator seeds. Prefer the shipped official cases.

## Reproducible scorer verification

Run `python3 tests/classic_validation.py`. It compiles a standalone scorer probe
and compares C++ scores against independent Python output checkers for three
conditions (initial greedy, random valid representation, and perturbed greedy)
on official seeds 0–4 of each contest: 45 score comparisons. All 45 passed in
the initial verification. Each checker also rejects empty output. Validation
seeds are development cases, not held-out benchmark evidence.

The checks establish internal score agreement and output feasibility for those
cases. They do not constitute an actual AtCoder submission or independent
execution of the official Rust judge.
