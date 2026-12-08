# Spot solver design

## Product boundary

Package the proven rank-native heads-up fifth-to-seventh solver. Fifth/sixth roots have two private hole ranks and three/four public ranks per player. Seventh roots retain the two hole ranks and the private seventh rank separately, with four public ranks. Roots may face a bet or raise. Early hand entry uses stated range assumptions. Solve every later rank draw and legal betting continuation. There is no early-street blueprint, safe re-solving deployment, full-hand guarantee or multiway product in this release.

## Native core

`game.h` supplies cards, low-hand evaluation, betting and masked views. `rank_kernel.h` supplies rank multiplicities and card-removal-aware values. `rank_fifth.h` builds the public tree and updates private range vectors with DCFR (alpha 1.5, beta 0, gamma 2). Sixth-rank branches use native threads and cached transactional updates. New solves use float32 numeric training tables; value, chance and exact best-response calculations remain float64. Policies use uint16 probabilities with coverage bits. No joint physical worlds are materialized.

`checkpoint_io.h` and `rank_checkpoint.h` handle optional resumable training files. `rank_pack.h` exports compact practice policies, remeasures them with exact best responses, and provides strategy browsing and practice RPC. Default export consumes the completed training tables, avoiding an unnecessary multi-gigabyte intermediate checkpoint. `session.h` contains history/state serialization helpers. `main.cpp` exposes only plan, solve, inspect and RPC.

A completed policy's exact quality is its two information-respecting best-response values, their half sum, and seat-zero profile value. The quantized policy is evaluated independently of the training policy. Partial policies are usable; grading depends on its independent tolerance rather than the training stopping criterion. Local grading also tests the acting holding's best-response regret. These measurements are conditional-game statements; they do not validate inferred upstream ranges or off-path equilibrium behavior.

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
Phase 2 changed no native code; Phase 3 below extends the numerical roots.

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
an outstanding bet or a direct sixth/seventh root now ships in Phase 3 below.


## Late roots and facing-bet state (Phase 3)

The numerical class retains its historical RankFifthSolver name but accepts
rank-hu-fifth-v1 (three public ranks), rank-hu-sixth-v1 (four public ranks), and
rank-hu-seventh-v1 (four public ranks plus a private seventh rank in each range
entry). Fifth/sixth entries retain ranks:[a,b],weight; seventh adds seventh:z.
A null seventh range expands all feasible hole-pair/seventh observations, up to
1183 per seat. Equal private rank multisets retain distinct original hole/seventh
observations. New sixth/seventh roots use unshared regret rows.

Optional root_actions is a legal same-street prefix stopping before a live
choice, e.g. [check,bet] or [bet,raise]. paid is the total ALREADY committed,
including the prefix. The native initial_state and Python late_root_state replay
this prefix to reconstruct round contributions, cap count, pending players and
actor, then restore paid and clear the relative history. Inputs with underpaid,
folded, closed, or cross-street prefixes are rejected. Saved-policy browsing and
practice use exactly this native state; resumed checkpoints bind the game, spot
and numeric layout. Existing fifth-street layouts remain compatible.

A direct sixth root constructs only one public context and its private-river
kernel, with the remaining two-card chance normalization. A direct seventh root
has no future chance: it contracts the two private-three-card ranges against
exact removal and sorted showdown payoffs. Training/quality use an explicit root
context/node; the existing extracted-sixth view now also starts correctly at its
selected node. The test checks copied-policy values and both BRs against a
standalone sixth game using reach-weighted hole ranges, then checks fresh solve
agreement within the measured finite-solve errors.

HandInput.continue_late enables live fifth/seventh review while preserving the
phase-2 stop-at-fifth default for existing API callers. Filters use own hole ranks
and the board visible at each action; at seventh they may also use that player's
private seventh. Propagation conditions on public cards only through the review
street: entering actual sixth cards does not leak them into fifth-street chance.
The native policy conditions on neither opponent's private seventh during play.
Manual roots and generated hand roots use the same normalized spot schema.

Frontend RootEntry selects the street and reconstructs outstanding bets with
computed contributions. RiverRangeEditor edits a selected private-seventh slice
of the existing hole grid, preserving other slices. The strategy viewer filters
the acting player's seventh card; sampled practice keeps the opponent's card
masked. Local solving, checkpoints, node bundles, import, advice and practice
all share the new root formats. No early-street equilibrium or multiway claim.


## Hand-class summaries (Phase 4)

engine/hand_classes.h defines display-only exclusive classes. Made lows take
priority over draws, with wheels included in made_6. Four distinct low ranks
are draw classes only before seventh. Remaining hands are paired if the latest
own card repeats a rank, otherwise residual bricked. The current own cards,
including private seventh only when actually visible, determine the class.
Classification never changes the public tree, private types, regrets or policy.

RankPracticePack.node_reaches replays the saved profile's relative history from
the chosen root, multiplying each acting player's own action likelihoods.
Private ranges expand only when seventh arrives. Public sixth card removal is
applied by the selected kernel. A supplied sixth draw or seventh filter cannot
condition an earlier fifth-street view. Root-action likelihoods are already in
the user's input ranges and are not applied a second time.

For acting hand h, the display mass is r_actor(h) * sum_k K(h,k) r_other(k),
where K counts compatible physical private deals. These are actual reaches,
not counterfactual reaches. Positive rank-pair contraction prevents phantom
reach on incompatible sparse ranges without materializing physical worlds.
Per-player common rescaling preserves conditional probabilities along long
histories. Private-seventh filtering selects acting hands only. All summaries
condition on the current node and selected slice, not on an unconditional
probability of reaching it.

Class share is class mass / node mass. Class action frequency averages pi_h(a)
using that class's hand masses. Optional action EVs integrate all opponent
holdings/future cards, force the chosen action, then follow the saved policy.
Class played EV averages sum_a pi_h(a) Q_h(a) per hand; multiplying class mean
pi by class mean Q would lose their correlation and is not used. Class-weighted
frequencies, action EVs and played EVs reconstruct their node counterparts.
Zero class mass produces null conditional means; zero node mass produces no
invented uniform frequencies or EVs.

POST browse accepts include_evs (default false). Frequencies are inexpensive;
EVs require continuation evaluation and are requested explicitly in Strategy.
The request is tied to the job/history/public draw/private filter. Moving to
a different node does not automatically request its EV traversal. Raw holding
rows remain available in a separately labelled table. New fields are derived
from immutable played policies, with no checkpoint format or solve changes.

## Practice table presentation

PlayingCard renders local SVG faces and opaque backs from the public session
view only. Rendering never reads internal hands. The first two card slots are
lowered; seventh remains private without being confused with an initial hole
card. The selected next-hand seat does not relabel an existing session.

Front wagers use each seat's native round contribution, never cumulative paid.
The centre shows total pot less uncollected round contributions; a separate
line includes live wagers. User bet/raise/call chips appear while the action
request runs, with a brief animation unless reduced motion is requested. The
server response remains authoritative and failures clear the optimistic chips.

Decision review uses native pre-action EV/loss, grading and comparison tolerance.
Only graded choices exceeding that tolerance receive a mistake banner. Mixed
choices inside tolerance are allowed; ungraded comparisons show measured EVs
without a right/wrong claim. Frequencies map by action name, not row position.
No solve, range, checkpoint or backend API semantics change in this UI update.

## Traversal buffer ownership

Training and best-response recursion fill caller-owned outputs, with reusable
per-thread frames for policy, changed-player reach and child values. Unchanged
reach vectors are borrowed for the duration of a child call. Heap-owned frames
survive growth of the frame list; a depth lease unwinds on every exception.
Chance workers keep independent scratch and preserve the original reduction
order. Terminal workspaces also belong to the current thread, reset their
contents for every call and do not escape the callback-free contraction.
Retained capacity may slightly increase peak memory; it does not change the
training precision, DCFR rules, exact chance, card removal or checkpoint formats.

## Default precision and checkpoint continuation

The default CMake build uses float32 training tables and builds both
razz-engine and a float64 checkpoint companion. Value/chance calculations and
exact played-policy BR evaluation use double precision in either executable.
New local/node jobs use the default float32 executable. A float64 resume header
dispatches the same request/PID to the sibling float64 executable before any
training allocation; full validation remains in the original checkpoint loader.
Float32 resumes stay in the primary executable. No precision conversion occurs.
RAZZ_FLOAT32=OFF builds a float64-only primary executable. Policy format and
policy interchange remain independent of training-table precision.

## Library continuation controls

The continuation form edits only additional iteration limit, target pot fraction
and time budget. Already-solved entries suggest half their measured gap; partial
entries keep the prior target. Percentage inputs are converted to fractions once
and validated against backend limits. A warning explains already-met targets.
The API still receives the saved spot and source checkpoint ID, keeps a new
checkpoint, and creates a separate result. No new stopping mode or native
arithmetic is introduced: target/time limits can stop before the selected
maximum additional iterations, with native quality checks every 25 total sweeps.

## Policy-load progress

PolicyClient retains a public stage/completed/total snapshot behind a separate
short-lived lock; GET /api/jobs/{id}/load-progress never waits for the RPC lock
held during cold loading. File hashing reports actual checked bytes. The opt-in
rpc-progress native protocol emits progress records before its ordinary RPC
reply; legacy rpc and inspect output remain unchanged. The loader reports
card-data construction, decoded strategy bytes, validation, table preparation,
exact quality verification and ready. Decoded bytes count uint16 probability
storage plus byte coverage storage, with updates throttled to 1 MiB. They are
not compressed file bytes or a percentage of the entire operation.

Practise polls only while an operation is pending, displays determinate progress
only for phases with a real total, and clears timers/stale updates on completion
or navigation. Indeterminate phases report elapsed time, with no invented ETA
or overall percent. A cached action keeps its existing table feedback. Progress
contains no cards/session internals, and all prior checksums, masking, revision
checks and exact policy certificates remain in place.

## Independent grading, saved-decision targets and session score

New solves store grading_pot_fraction separately from target_pot_fraction. Legacy
policy headers fall back to their original target. Advice requires coverage,
overall exploitability and local best-response regret within the grading limit.
The shared native advice evaluator accepts observable-only probes: own private
ranks, revealed sixth-street ranks, street and betting history. Saved probes
never include opponent hidden cards or future private draws.

Local training freezes at most eight probes and evaluates maximum local regret
at quality checkpoints and again on the final quantized policy. A borrowed pack
view avoids copying the solver's numeric tables. Stop criteria are global, local
or their conjunction. Uncovered cases fail the local target. Node imports
independently re-evaluate exported-policy probes rather than trusting reported
success. This is a scoped diagnostic, not a bound over all information sets.
Training remains full-spot DCFR.

Feedback displays all legal action frequencies and EVs below the graded verdict;
ungraded reasons are subordinate. Successful action replies increment a browser
session score keyed by immutable strategy job ID. Advice does not increment it.
Accuracy excludes ungraded choices; EV-loss sums are distinguished from winnings.
Recent decision EVs and reset are available.

## Saving lifecycle and holding grid

Stop requests persist an acknowledgement and a native stop marker. Library
snapshots derive finalizing status from the marker or native evaluation/save
stages; terminal status is never overridden. The UI also acknowledges the click
before its HTTP request completes and recognizes save stages from older servers.
No process is killed by Stop and save. Finalization retains its existing bounded
measurement/export path.

Holding-grid colours aggregate policy rows by private rank pair, weighted by
range_probability from the existing card-removal/reach calculation. This handles
multiple seventh-card rows without an unweighted average. Zero reach is grey.
Selecting a cell reveals exact percentages; the detailed per-seventh table stays
available and expanded across filter updates. Class labels and solver arithmetic
are unchanged; Bricked is explained inline from hand_class_id semantics.

## Alternating updates without a partial commit

The CLI defaults to alternating updates for fresh solves; the numerical class
retains its simultaneous default for explicit legacy/reference callers. During
the second traversal, policy_into evaluates player zero's old regret plus its
staged delta, applies the normal DCFR discount, rounds to table precision and
regret-matches that virtual result. Player one's own policy is unchanged until
its traversal completes. Average contributions use each player's own traversal
policy and updated reaches. Both players' persistent tables are published once,
after both traversals and numeric validation. Exceptions clear the virtual view
and leave persistent tables/iteration count unchanged. Threaded public-context
workers only read the virtual-view selector until joined.

This matches literal player-zero commit / player-one traversal / player-one
commit while retaining full-sweep rollback and existing memory usage. Checkpoint
and played-policy headers record player_updates; absent legacy metadata means
simultaneous. Loading a checkpoint restores its schedule, and explicit conflicting
CLI requests fail. A derived sixth-street solver inherits the source schedule.
