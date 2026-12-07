# Razz Spot Solver

A local heads-up Razz spot solver and trainer. Enter fifth-street boards and weighted rank ranges, solve through seventh street, inspect the saved strategy, and play against it.

## Start on the Mac

Requires Python 3.11+, CMake, a C++17 compiler, zlib development headers, and Node 22.14+ with npm.

```sh
./setup.sh
./run.sh
```

Open http://127.0.0.1:8787. Start with **Quick full-deck example · narrow ranges**; it solves in seconds. Use **Library** to browse or practise saved results. The retained full-range K78 / 269 example is available on this computer, but its large policy is excluded from Git.

## Define a spot

- Enter three exposed ranks per seat, for example `K78` and `269`. Use `T` for ten. Optional known dead ranks remove cards from the deck.
- Select all holdings, a range preset, grid weights, or the weighted text editor (`A2: 1`, `A3: 0.5`). Weights apply to each available physical combination; card removal is exact.
- Set each seat's total committed chips, big bet, and bet cap. The root is the start of fifth-street betting with no outstanding bet. A cap of four allows one bet and three raises.
- Estimate resources before a large solve. The default saves only the played policy; enable a resumable checkpoint only when needed. Full-range four-bet games can need roughly 7–10 GiB RAM.
- A stopped/time-limited solve saves the last completed iteration where possible. Final measurement and policy writing can take extra time. Partial policies are labelled and do not receive trainer grades.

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
that action. At fifth street, generate the ranges and choose **Use fifth-street
spot**. Inspect/edit them in the existing grid, then solve locally or export a
node job. The generated cards, stakes and contributions stay tied to the early
line; use **Edit early hand** to change them.

These are **assumption-based ranges**. Range weights remain per physical
combination; the engine applies multiplicities and cross-seat removal once.
No third/fourth strategy is solved. This entry form accounts for two players'
contributions only; dead cards do not imply other players' antes or wagers.
Direct sixth/seventh roots and facing-bet roots remain Phase 3 work.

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

This solves the complete **specified conditional HU fifth-to-seventh game** with full rank chance, card removal and information-respecting best responses. It does not solve third/fourth street or multiway games, and user ranges are assumptions. The opponent's seventh card stays private during betting. Strategy browsing allows sixth-street draw selection and private seventh-rank filtering.

Exploitability is half NashConv, shown as percent of starting pot and milli-big-bets (mbb). Quality is measured again after policy quantization. Trainer advice integrates over opponent holdings and future draws. Grading requires both the saved policy's global tolerance and the decision's local best-response tolerance; ungraded advice remains available.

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
