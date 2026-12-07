# Spot solver design

## Product boundary

Package the proven rank-native heads-up fifth-to-seventh solver. The root has two private ranks and three public ranks per player. Solve every later rank draw and legal betting continuation. There is no early-street blueprint, safe re-solving deployment, full-hand guarantee or multiway product in this release.

## Native core

`game.h` supplies cards, low-hand evaluation, betting and masked views. `rank_kernel.h` supplies rank multiplicities and card-removal-aware values. `rank_fifth.h` builds the public tree and updates private range vectors with DCFR (alpha 1.5, beta 0, gamma 2). Sixth-rank branches use native threads and cached transactional updates. Numeric training tables remain float64; policies use uint16 probabilities with coverage bits. No joint physical worlds are materialized.

`checkpoint_io.h` and `rank_checkpoint.h` handle optional resumable training files. `rank_pack.h` exports compact practice policies, remeasures them with exact best responses, and provides strategy browsing and practice RPC. Default export consumes the completed training tables, avoiding an unnecessary multi-gigabyte intermediate checkpoint. `session.h` contains history/state serialization helpers. `main.cpp` exposes only plan, solve, inspect and RPC.

A completed policy's exact quality is its two information-respecting best-response values, their half sum, and seat-zero profile value. The quantized policy is evaluated independently of the training policy. Partial policies are usable but globally ungraded. Local grading also tests the acting holding's best-response regret. These measurements are conditional-game statements; they do not validate inferred upstream ranges or off-path equilibrium behavior.

## Local application

FastAPI validates rank inputs, manages one bounded local solve, and communicates with the native executable. Job directories contain JSON metadata, progress, a played policy and optionally a resume checkpoint. Resuming creates a new job. Practice states include private hands only in server-side session files; responses contain masked views. Session revisions reject repeated action submissions. Loading is serialized and blocked during local solving to bound memory use.

React provides a spot builder with rank-grid and weighted-text range editors, resource estimates, a solve library, a betting-history strategy browser, and a practice table. Sixth-street cards become public before betting. Seventh cards are visible only to their owner. The UI reports global quality separately from decision feedback.

## Node workflow

Export a small source-only tar archive with a validated request and a build/run script. The standard-library Python runner launches the same native core and produces a result bundle. Import reads only named regular-file members under size limits, verifies the policy checksum, validates spot identity, and recomputes played best-response values. No SSH integration or remote job scheduler is required.

## Storage and maintenance

Only focused source, tests, build configuration and active product documentation enter the standalone Git repository. `workspace/` contains user results. `research/` contains a compact legacy source archive, study notes/results archive, the old trainer database and one retained controlled research baseline. Both directories are excluded from Git. Production does not import legacy modules.

The next product work should follow actual use: fix board/range entry, solve failures and practice feedback first. Further research, full-hand solving and multiway support require separate measured milestones.


## Early-hand entry and assumption propagation (Phase 2)

backend/ranges.py validates suited known cards, integer stakes and a HU action
line. Its EarlyState mirrors the existing game.h third/fourth transitions, with
bring-in/completion semantics, total-bet caps and exposed-board opening order.
POST /api/hand/state returns only legal next actions and computed contributions;
POST /api/hand/propagate requires a complete, non-folded prefix to fifth street.
The native engine is unchanged.

Each rank pair receives a starting weight and a product of the acting player's
selected likelihood filters. Starting three-card low means three distinct low
ranks including the door; action predicates count distinct ranks at or below a
specified ceiling, using the board as it existed at that action. Explicit zero
probabilities exclude holdings. Products are accumulated in log space and each
seat is rescaled by one common positive constant. Relative weights below the
native 1e-12 input contract cause an error rather than clipping or dropping mass.

For a pair h, the preview reports C(h | all known cards) * w(h). The exported
spot uses w(h), **not** C(h)*w(h), because the engine already applies the physical
multiplicity. Exact two-seat compatible-deal counts also supply preview marginal
probabilities; ranges are never multiplied as independent normalized marginals.
Dead cards are fixed known physical cards; duplicates are rejected.

The hand form supports any/three-card-low/custom starts and a filter for every
recorded action. It exports the existing fifth-street spot schema. Paid amounts,
boards and stakes remain read-only in the generated setup; propagated ranges
remain editable. Jobs and portable node policies retain the assumption label.
The form remains mounted when switching tabs, preserving the current draft;
reloading the page clears that draft. The saved numerical spot and range label
remain in the Library. Original early-hand input persistence is not added here.

This is strictly a two-player contribution model. Other folded players' exposed
cards may be dead, but their pot contributions are not inferred. Hand review at
an outstanding bet or a direct sixth/seventh root is deferred to Phase 3.
