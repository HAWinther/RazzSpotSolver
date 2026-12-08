# Razz Spot Solver

A local heads-up Razz spot solver and trainer. Enter a hand from third street or a fifth/sixth/seventh-street spot, solve the remaining game, inspect the saved strategy, and play against it.

## Start on the Mac

Requires Python 3.11+, CMake, a C++17 compiler, zlib development headers, and Node 22.14+ with npm.

```sh
./setup.sh
./run.sh
```

Open http://127.0.0.1:8787. Start with **Quick full-deck example · narrow ranges**; it solves in seconds. Use **Library** to browse or practise saved results. The retained full-range K78 / 269 example is available on this computer, but its large policy is excluded from Git.

## Define a spot

- Select the review street. Fifth street needs three exposed ranks per seat (e.g. `K78` / `269`); sixth and seventh need four. Use `T` for ten. Optional known dead ranks remove cards from the deck.
- Select all holdings, a range preset, grid weights, or the weighted text editor (`A2: 1`, `A3: 0.5`). Weights apply to each available physical combination; card removal is exact.
- Set each seat's total committed chips, big bet, and bet cap. A cap of four allows one bet and three raises. To start facing a bet/raise, enter street-start contributions and use the **Root: check/bet/raise** buttons. These add chips automatically. Reset removes those round contributions. The stored committed amounts always include the root prefix; they are not charged twice.
- Estimate resources before a large solve. The default saves only the played policy; enable a resumable checkpoint only when needed. Full-range fifth-street four-bet games still need several GiB RAM; use the resource estimate for your spot and precision.
- A stopped/time-limited solve saves the last completed iteration where possible. Final measurement and policy writing can take extra time. Partial policies are labelled; grading uses the separate grading tolerance and local-regret check.

## Enter a hand from third street

Use **Enter hand** to set integer chip stakes, both players' suited door/fourth/fifth
cards, and optional suited dead cards. The higher door posts the bring-in, with
suits breaking ties. Pick each action from the legal buttons; the pot and both
players' contributions update automatically. Undo removes the last action.
Changing cards or stakes resets the line.

For each player, choose any holding, three distinct ranks making a 6–T low
including the door, or the custom range grid. Each action can retain all holdings,
three distinct low ranks, or four distinct low ranks, with separate keep
probabilities for matched/unmatched holdings. Filters use only cards visible at
that action. At any live decision from fifth through seventh, generate the ranges and choose
**Use fifth/sixth/seventh-street spot**. Enter both sixth cards before completing
fifth-street betting. On tied exposed boards, seat 1 opens; arrange seats accordingly. Inspect/edit them in the existing grid, then solve locally or export a
node job. The generated cards, stakes and contributions stay tied to the early
line; use **Edit early hand** to change them.

These are **assumption-based ranges**. Range weights remain per physical
combination; the engine applies multiplicities and cross-seat removal once.
No third/fourth strategy is solved. This entry form accounts for two players'
contributions only; dead cards do not imply other players' antes or wagers.
Sixth cards entered for later review do not remove cards from an earlier fifth-
street solve. Seventh-street ranges retain a hole pair plus the player's private
seventh rank. Use the private-seventh selector above each grid to edit each
slice; the opponent never sees that rank during betting.

## Solve on a node

Choose **Download node job**, copy the archive to the node, and extract it into an empty directory. Then:

```sh
bash run-node.sh 32
```

The bundle contains source and your spot, without old studies, dependencies or policies. Requires CMake, C++17, zlib headers and Python 3.11+. Copy `results/spot-result.tar.gz` back and use **Library → Import node result**. Import verifies the checksum and independently recomputes the played policy's exact best-response values. Node execution is manual; SSH credentials are not stored.

For a saved node checkpoint, resume into a new output directory:

```sh
python3 scripts/node_solve.py --threads 32 --resume results/resume.razz --output-dir results-more
```

## Scope and quality

This solves the complete **specified conditional HU game from its selected fifth/sixth/seventh root** with full rank chance, card removal and information-respecting best responses. It does not solve third/fourth street or multiway games, and user ranges are assumptions. The opponent's seventh card stays private during betting. Strategy browsing allows sixth-street draw selection and private seventh-rank filtering.

Exploitability is half NashConv, shown as percent of starting pot and milli-big-bets (mbb). Quality is measured again after policy quantization. Trainer advice integrates over opponent holdings and future draws. Grading requires both the saved policy's overall gap and the decision's local best-response regret to meet the independent grading tolerance; ungraded advice remains available.

## Review by hand class

In **Strategy**, **By hand class** shows each class's share of the range that
actually reaches the displayed node and its action frequencies. Choose
**Compute class EVs** for average action and played EVs. This evaluates the
saved continuation; it does not run a new solve. Large fifth-street EV
calculations can take time, so each new node starts with frequencies only.

Groups are exclusive: made unpaired 6-or-better/7/8/9/worse lows, then four to
6-or-better/7/8 while cards remain, then paired last card or residual bricked.
There are no draw groups on seventh street. The definitions are shown beneath
the table. Frequencies include both players' action likelihoods and physical
card removal; a private-seventh filter conditions only the acting player's
slice. Zero-reach views show undefined frequencies and EVs.

EVs are net chips, including chips already committed. Each action EV forces
that action for all hands in the class and follows the saved strategy after it.
Played EV follows each hand's own action mix; it is not generally the product
of separately averaged frequencies and action EVs. Class totals reconstruct
the node totals. These remain conditional, assumption-based analysis results.

## Development

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
.venv/bin/python -m pytest tests -q
cd frontend
npm run build
RAZZ_BROWSER_BASE=http://127.0.0.1:8787 npx playwright test
```

Browser tests use installed Google Chrome on macOS; set `RAZZ_CHROME` for another compatible executable. Run them against an isolated server/workspace if you do not want test spots in your Library:

```sh
RAZZ_WORKSPACE=/tmp/razz-browser-test RAZZ_PORT=8788 ./run.sh
```

`RAZZ_WORKSPACE` relocates saved jobs; `RAZZ_ENGINE` overrides the native executable. Policies, checkpoints, builds and dependencies are ignored by Git. The app binds only to loopback and is intended for one trusted local user.

Project status: [DASHBOARD.txt](DASHBOARD.txt). Architecture: [DESIGN.md](DESIGN.md). Measurements and cleanup: [RESULTS.md](RESULTS.md).


Independent numerical guards live in tests/test_correctness.py. They compile a
small test-only harness against the production headers and compare it with a
pure Python physical-deal oracle. To verify mutation sensitivity explicitly:

```sh
.venv/bin/python scripts/check_card_removal_guard.py
```

The mutation runs only in a disposable copy; it must fail all three physical
reference comparisons. The production headers are left unchanged.

Practise uses an illustrated heads-up table. Your two hole cards sit lower than
up-cards; the opponent's private cards remain face down. Current-street wagers
appear as chip stacks in front of each seat, then collect into the central pot.
After acting, decision feedback shows measured EV loss and better options with
the saved strategy's frequencies. Choices within the grading tolerance are marked Correct; choices outside it are
marked Mistake when the strategy and decision pass the grading checks.

Library has a Refresh button that updates progress without reloading the page.
Progress also updates automatically every two seconds. Continue iterations
opens budget controls directly in Library: maximum additional iterations,
accuracy target (% of starting pot), and time budget. For a spot already meeting
its target, the suggested new target is half its measured gap. A target already
met displays a warning: continuation can stop at the next accuracy check.
Iterations are an additional maximum, not a fixed promise; the solver also
stops at the accuracy or time limit. Boards, ranges, threads and memory budget
stay unchanged. The continued run keeps a new checkpoint and result; the original
strategy remains available. Continuation requires a saved resumable checkpoint.

## Numerical precision

New solves use float32 training tables, with float64 value, chance and exact
best-response calculations. This reduces training RAM; the current benchmarks
do not establish a speedup. Exported policies keep the same uint16 format.

The default build also supplies `razz-engine-float64`. Continuing an existing
float64 checkpoint selects that companion automatically, preserving its original
precision. Float32 checkpoints continue in float32. Existing checkpoints are
never silently converted, and saved strategies remain available in the app.

For an explicit float64-only build:

```bash
cmake -S . -B build-float64 -DCMAKE_BUILD_TYPE=Release -DRAZZ_FLOAT32=OFF
cmake --build build-float64 -j 2
```

`RAZZ_FLOAT32=OFF ./setup.sh` opts out when using setup. See RESULTS.md for the
measured precision trade-off. Both default binaries should be kept together.

Practise shows loading feedback on the first New hand: file checking, card-data
construction, strategy decoding and exact quality verification. File checking
and decoding show genuine percentages and MiB counts; other stages show elapsed
time and an indeterminate bar. A completed read is followed by quality checks,
so 100% decoded does not mean the hand is ready yet. Cached betting actions do
not flash a loading panel. Loading still checks file integrity and exact quality.

## Practice feedback and training targets

After an action, a green Correct or red Mistake banner leads the feedback. Every
legal action is listed with its saved frequency, measured EV and one-action EV
loss. Ungraded comparisons keep the table and show the reason underneath.

Session score counts correct, mistaken and ungraded decisions, graded accuracy,
cumulative and average graded EV loss, and the latest 20 action EVs. Ungraded
choices are excluded from accuracy. Summed one-action EV losses are a diagnostic,
not bankroll winnings. The score survives hands and tab switches in the current
browser tab, separately for each saved strategy. Reset score starts over.

Solve convergence and decision grading are independent. Tightening the overall
solve target does not tighten the grading tolerance. Library training can stop
on the overall gap, saved-decision local regret, or both. Local checks freeze up
to eight observable practice decisions from the same spot and its training
ancestry, prioritizing the current strategy's cases. They do not certify every
possible decision. The whole spot is still trained; the criterion controls
stopping. Local checks add work to quality measurements; missing coverage
prevents success. Checkpoints continue training; policies without one start
fresh with the same spot and selected cases. Node imports independently
remeasure local targets. Existing policies retain their original grading limit.

The private-holding strategy view is a triangular 91-cell rank grid. Each cell
uses proportional action colours; select it for exact percentages. Seventh-card
rows combine using their actual node-reach probabilities, or follow the selected
seventh-card filter. Grey cells are outside the range or have zero reach; no
frequency is inferred there. The detailed table remains expandable. “Bricked”
is defined beside the hand-class summary using the classifier's exclusive rules.

Stop and save acknowledges immediately and switches to Saving. Training stops
at its last committed iteration, followed by measurement, checkpoint writing
and playable-policy verification. Large spots may take several minutes to finish
these steps. The page shows the stage, keeps polling and disables repeated stop,
continuation and deletion while saving. Keep the app running until it finishes.

Strategy uses the same loading indicator as Practice: actual byte percentages
while reading/checking the policy, separate quality-verification stages and
elapsed time. Class-EV calculations show an indeterminate progress bar because
no measurable completion percentage is available. The indicator disappears
when the requested view is ready or an error is shown.

## License

Razz Spot Solver is licensed under the [GNU General Public License version 3](LICENSE)
(SPDX: GPL-3.0-only). Third-party dependencies retain their respective licenses;
`vendor/json.hpp` is MIT-licensed and retains its original notices.

## Player update schedule

New solves use alternating DCFR updates: the second player sees the first
player's newly updated regrets. One reported iteration still includes both
player traversals. Discount parameters remain alpha=1.5, beta=0, gamma=2.
Updates remain transactional, so stopping during either traversal retains the
last fully completed iteration. No extra full training-table copy is required.

Checkpoints store their schedule. Continuing an older checkpoint preserves
simultaneous updates for reproducibility; start a fresh solve to use the new
schedule. Existing saved policies remain unchanged. Native requests can set
`player_updates` to `simultaneous` or `alternating`; an explicit resume setting
must match the checkpoint. The native result records the schedule.

A reproducible convergence comparison is provided by
`scripts/benchmark_player_updates.py`, using the test harness built with:

```sh
c++ -std=c++17 -O3 -pthread -DRAZZ_RANK_FLOAT32=1 -I engine \
  tests/player_updates_harness.cpp -lz -o build/player-updates-benchmark
python3 scripts/benchmark_player_updates.py --engine build/player-updates-benchmark \
  --output workspace/validation/player-updates --iterations 400
```

Run timings without other compute jobs. Each curve uses exact best responses;
iteration count, training time and wall time including quality checks are saved
separately. Equal-iteration gains depend on the spot and are not a universal
wall-time speedup.

The larger fifth-street readiness campaign runs through the app (one solve at a
time) and leaves each result in Library:

```sh
python3 scripts/benchmark_fifth_readiness.py \
  --output workspace/validation/fifth-readiness-run
```

It freezes unpaired, paired and nonuniform 91x91 cap-four cases, targets 0.1%
of starting pot, measures end-to-end solve time, and assesses fixed seeded
profile-play and passive-path hands separately. Default grading stays at 1%
of pot. The predeclared pack gate requires the target, <=600 seconds including
export, >=90% graded profile observations and samples on each remaining street.
These sampling checks do not certify every decision. `--quick` is a narrow-range
workflow control and should use a disposable app workspace; it is excluded from
readiness conclusions. Existing Library jobs are preserved.
