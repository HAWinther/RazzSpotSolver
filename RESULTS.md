# Results and cleanup log

## 2026-12-06: package the working conditional solver

The project direction is now a usable heads-up fifth-to-seventh spot solver. Removed experimental full-hand, abstraction, menu, LBR and re-solving modules from the active code after archiving their original source. The active native core is nine formatted files. The application backend is split into input validation, storage, native process boundary, jobs and HTTP routes; the frontend separates range editing, strategy browsing and practice.

Implemented board/dead-card entry, explicit weighted rank ranges, presets, resource planning, bounded Mac solves, optional immutable resume, policy browsing, private-card-masked practice, and portable source-only node jobs. Imported policies are checked by checksum, spot identity and recomputed exact best responses. Session revisions prevent duplicate action replay. Partial policies are available but ungraded.

### Fresh quick example

Full 52-card deck; boards K78 / 269; private ranges A3 / A4; pot 18; big bet 8; one-bet cap. DCFR alpha 1.5, beta 0, gamma 2; two threads.

| Iterations | Training exploitability (% pot) |
| --- | --- |
| 25 | 1.243497045 |
| 50 | 0.160054075 |

After policy quantization: **0.160034632% pot = 3.600779219 mbb**, exact best-response values -8.976256017389 / 9.033868484893. Training seat-zero value -9.009326984264. This quick, narrow-range example checks the product workflow; it is not a realistic full-range benchmark. One local smoke took 1.67 seconds total, about 17 MiB peak RSS, and produced a 13,665-byte compressed policy. Timing is illustrative and machine-specific.

### Retained full-range example

K78 / 269, nonuniform 91×91 rank ranges, four-bet cap, pot 18, big bet 8. Previously measured played-policy gap **0.959432158% pot = 21.587223565 mbb**. The 375 MiB policy is retained locally for browsing and practice. It has no full-hand quality claim and is not committed. Full-range solves still have substantial memory/runtime costs; no new speedup is claimed by this packaging work.

### Validation

Seven real-native integration tests pass: input/resource planning, complete fifth/sixth/seventh browsing, both-seat practice masking and duplicate-action rejection, immutable resume, partial/ungraded practice, stop-and-resume equivalence to uninterrupted training, and source-only node bundle build → solve → import → browse → deletion. Node bundle execution is tested locally on macOS; this release has not been newly run on the remote Linux node. The cleaned engine reproduces the pre-cleanup engine's 50-iteration quick-spot training value and both best-response values exactly. The retained 91×91 played policy was loaded and its 0.959432158% gap independently recomputed by the cleaned engine. The complete browser solve → strategy → practice test also passes. Earlier independent-reference study evidence is preserved in the archive.

### Storage

Reduced the project from roughly 58 GiB to roughly 2.5 GiB. Removed redundant training checkpoints, old node packages, validation scratch output and duplicate builds. Retained the controlled 17 mbb reference (2,171,631,891 bytes), useful full-deck played policy (393,123,766 bytes), compact source/study archives and old trainer database. These are ignored by Git. A detailed removal inventory is in research/cleanup-report.json; its logical sizes include former hard links and are not a physical-space accounting.

### Remaining boundaries and next steps

Root entry currently starts on fifth street with no outstanding bet. Direct sixth/seventh root entry, third/fourth street, full-hand GTO and multiway solving are not shipped. Next: test personal spots, validate the node bundle on the actual node, and refine the product around concrete failures. Preserve the proven conditional engine while doing this.


## 2026-12-07 — hand-reviewer plan, phase 1 correctness guard

Restored independent checks from the archived test_fifth.py, test_rank_native.py
and test_fifth_raises.py designs. The standalone Python oracle enumerates actual
suited hole deals and every ordered four-card runout, rebuilds betting rules,
evaluates all five-card showdown subsets, and selects one BR action per actual
observation. It calls no native payoff, chance, betting or hand evaluator.
A test-only C++ harness exposes the unchanged shipped numerical engine's average
policy, quality and betting tree; it supplies no reference calculations.

Eight cases verify both BRs and self-play value (uniform and trained weighted
ranges, caps one/two), a strictly stronger intentionally clairvoyant response
that sees its own seventh card before it is dealt, and analytic wheel/wheel
four-bet prices, cap and split-pot values with equal and unequal contributions.
The full suite passes: **15 passed** (including the seven product integration
checks and source-only node build/solve/import).

The repeatable scripts/check_card_removal_guard.py copies engine/vendor into a
temporary directory, changes exactly one denominator from n*(n-1) to n*n,
builds that copy, and confirms all three physical-reference cases fail numeric
assertions. No production source is changed; temporary mutation files are
removed. This verifies the guard detects missing seventh-card removal.

Phase 0 baseline tag: v1.0-spot-solver at 39f7df2. No remote existed and no
GitHub CLI was installed; a private repository URL has been requested. Nothing
has been pushed. Full-hand research remains parked. Phase 2 will propagate
user assumptions, without claiming early-street equilibrium play.


## 2026-12-07 — Phase 2: early hand entry and range propagation

Shipped the Enter hand tab and backend/ranges.py. Inputs include integer chip
stakes, suited door/fourth/fifth cards, dead cards, any/three-card-6–T/custom
starting ranges, legal third/fourth actions, and one likelihood filter per action.
Contributions are computed from the line; generated setup fields are protected
while the propagated ranges remain editable in the existing rank grid/text
editor. Solve locally or export through the existing node workflow. Saved jobs
and node imports retain the assumption label. The native engine is unchanged.

Physical multiplicities are applied exactly once: the exported range weight is
the product of the starting weight and action likelihoods, rescaled per seat.
The preview separately calculates physical combination masses and exact joint
marginals with cross-seat removal. Filters use the visible board at each action,
not the known future board. Empty/incompatible ranges, duplicate cards, illegal
lines, nonfinite probabilities, and unrepresentable relative weights fail
explicitly; no clipping or silent mass removal is used.

Acceptance example: ante 1, bring-in 1, small bet 4, big bet 8, cap 1; Ks/7c/8d
versus 2d/6c/9h. Third: seat 1 bring-in, seat 2 complete, seat 1 call. Fourth:
seat 2 bet, seat 1 call. Contributions are 1+4+4=9 each, pot 18. A3/A4 custom
assumptions produce a spot solved successfully by the unchanged native engine.
The browser test also edits a propagated weight before solving and browsing.

Validation: **44 Python tests pass**, including the prior physical-deal guards,
source-only node build/solve/import, all legal third/fourth prefixes in 12
board/cap configurations against game.h, brute-force suited combination and
joint-marginal agreement, action-likelihood products, reveal-timing of filters,
invalid-input cases, and a real propagated-spot solve. **3 browser tests pass**:
hand entry -> propagation -> editable grid -> resource plan -> solve -> strategy;
door-suit tie/fold/undo/card-change behavior; existing manual solve -> practice.
Frontend TypeScript checking and production build pass. Screenshots inspected.
The isolated browser server and its test jobs use /private/tmp storage.

Scope: only the two players' contributions are computed; other folded players'
contributions are not inferred from dead cards. The current draft survives tab
switching, but not page reload. Library keeps the converted spot and assumption
label. Outstanding bets and direct sixth/seventh roots are next in Phase 3.
Private remote/push remains pending the repository URL requested earlier.


## 2026-12-07 — Phase 3: direct late roots and outstanding bets

Shipped root selection for fifth, sixth and seventh, including any live same-
street bet/raise prefix. Committed amounts INCLUDE the prefix; shared native
root reconstruction supplies actor, round contributions, pending actions and
cap count without charging bets twice. The manual root controls add/remove those
contributions. The existing fifth-street default and numeric reference are
preserved. The sixth extraction view now starts training/evaluation at its
selected context/node rather than the original fifth root.

Seventh input ranges specify hole pair plus PRIVATE seventh rank separately,
up to 1183 observations per player. New sixth/seventh roots use unshared regrets
and retain original private observations. Practice samples those distributions,
masks the opponent's seventh, and integrates hidden cards for advice. Browse,
quantized policy export/reload, immutable resume and node import support all
three formats. Checkpoint loading was generalized to bind the selected game;
tests exposed and fixed an initially fifth-only resume check.

Enter hand can continue through fifth/sixth actions and stop at any live late
choice. Each filter uses only cards then visible; seventh filters can also use
that player's own seventh. Entered sixth cards do not remove cards from an
earlier fifth-street review. Generated contributions include outstanding bets.
The new private-seventh grid edits one slice while preserving the others.

### Validation

**68 Python/native tests pass.** New coverage includes independently enumerated
physical deals and information-respecting best responses on all three streets,
unopened/facing-bet/facing-raise cases, exact copied-policy parity between an
extracted reach-weighted sixth subtree and standalone root (value and both BRs
within 1e-9), fresh solve agreement within the measured finite-solve error,
saved-policy browse/advice/masking/resume, root contribution/reset arithmetic,
invalid root/river inputs, continued hand propagation, and a source-only
seventh node bundle build -> solve -> import -> browse on this Mac. Earlier
physical, wheel/cap/split, reveal-timing and product regressions also pass.
Actual remote Linux-node execution was not run in this phase.

**6 browser tests pass**, including third-through-seventh hand review facing
bets, private-seventh filtering, manual root arithmetic/reset and presets with
dead-card removal, plus prior hand entry and solve/practice workflows. Frontend
TypeScript and production build pass; the seventh facing-bet screenshot was
inspected. The isolated browser workspace is outside user results.

### Full-range seventh-street measurement

One fresh river-only game: K78J / 269Q, uniform physical-combination priors over
1183 private hole-pair/seventh types per seat, four-bet cap, pot 18, big bet 8.
On this Mac with one thread, float64 DCFR (alpha 1.5, beta 0, gamma 2):

| Iteration | Wall seconds before export | Exact gap (% pot) |
| --- | ---: | ---: |
| 25 | 0.096351 | 3.449095 |
| 50 | 0.179080 | 1.752639 |
| 75 | 0.256197 | 1.090082 |
| 100 | 0.335241 | 0.728742 |

Total including quantized policy export/remeasurement: **0.342145 seconds**,
peak RSS **7.558594 MiB**, 11,830 information sets, 1,078,896 numeric table bytes,
26,549 compressed policy bytes. Played-policy gap **0.728731070% of pot =
16.396449085 mbb = 0.131171593 chips**. Both exact floating-point BR values:
[-3.871282613507904, 4.133625798873907]. No joint worlds materialized.

This is one measured conditional river solve, not a fifth-street timing or
full-hand quality claim. Request, curve and small played policy are retained
locally in workspace/phase3-validation/ (ignored by Git). Full-hand research
remains parked; no new study is queued. Next is Phase 4 hand-class aggregates,
then real-hand dogfooding. Private backup still awaits the repository URL.


## 2026-12-07 — Phase 4: hand-class strategy and EV view

Shipped By hand class in Strategy: node-reach-weighted class shares and action
frequencies, optional action EVs and played EV, plus node totals. Own and
opponent saved-policy likelihoods and exact physical removal determine weights;
raw grid rows are not averaged equally. A private-seventh selection conditions
only the acting player's range. Undefined off-path means remain null.

The display classes are exclusive: made unpaired 6-or-better/7/8/9/worse,
four to 6-or-better/7/8 while a card remains, then paired last card/residual
bricked. Made hands take priority; seventh has no draw classes. These are
presentation groups, not solver buckets or a new abstraction.

Compute class EVs explicitly evaluates the saved continuation, not a new solve.
EVs are net chips including existing contributions. Action EV averages the
forced action over every hand in the class; played EV preserves each hand's
own action mix and its correlation with values. Moving to another node resets
to frequency-only mode rather than initiating another expensive traversal.

Validation: **73 Python/native tests and 7 browser tests pass**, plus frontend
TypeScript/production build and native Release build. New independent tests
check 14 class-definition cases and compare conditional physical-world weights,
forced-action rollout EVs, played EVs and frequencies on fifth/sixth/seventh,
including the other acting seat, action-history reach, public-sixth removal and
private-seventh filters. Class-weighted means reconstruct node totals. At the
controlled fifth root, two classes have shares 14/30 and 16/30 (not 50/50),
matching physical enumeration. Copied root played EV agrees with the saved
profile value to 1e-8. A deliberately passive profile makes a bet branch exactly
unreached; the view reports null means, not fabricated averages. Supplying future
cards to a fifth-street query leaves its summary unchanged.

The browser test verifies class totals, on-demand numeric EVs, definitions,
node-change behavior, and the continued raw holding table. Previous manual/hand
entry, all late roots, node bundle build/import, practice and numerical guards
still pass. The class-view screenshot was visually inspected.

A read-only check of the retained 1183x1183 river policy returned six classes,
class shares summing to 1.0, in about 0.076 s including first load; the subsequent
EV response took about 0.056 s. Acting-seat played EV was 4.013945546124162 chips,
consistent with the negative seat-zero profile value. These are illustrative
response timings on this Mac, not new solve times or fifth-street estimates.
No new large solve or full-hand study was run.

Next is Phase 5: enter ten REAL hands, record friction/failures and Mac/node
runtime/memory in FEEDBACK.txt, then fix the three biggest observed problems.
Synthetic validation examples do not count as those ten hands. Original hand
drafts still survive tab switches only; the Library saves converted spots and
range labels. Private Git backup remains pending the repository URL.


## 2026-12-07 — Phase 5 intake deferred; policy-switching maintenance

No real hand histories were found in the product files/workspace; the sole
saved user-workspace job is the retained full-range example. The user will
supply histories later. Real-hand review remains **0/10**, and Phase 5 is NOT
complete. FEEDBACK.txt now provides an intake register and per-hand Mac/node
measurement fields. No pack-size, preset or razz_explorer decision is made.

A previously observed engineering issue was reproduced: idle native RPC cleanup
took 5.002228 seconds because PolicyClient sent SIGTERM, which sets the native
cooperative solve flag without ending the idle input loop. The client then hit
its wait timeout and killed the process. Closing stdin supplies EOF and allows
normal exit; the bounded wait/kill fallback, stream cleanup, request lock and
cache reset remain. The same isolated check took 0.001301 seconds with exit 0.
This measures idle cleanup only, not full policy loading or overall switching.

**8 product integration tests pass**, including a new real-native regression
that requires clean exit (not forced kill), all streams closed, repeated cleanup
and successful reopening. Source-only node execution/import and existing solve,
practice, immutable resume and stop workflows also pass in that product suite.
No solver numerical code changed. This is a maintenance patch, not a completed
real-hand evaluation or one of three evidence-selected real-hand fixes.


## 2026-12-07 — Illustrated practice table and immediate decision review

Practise now has opposite seats on an oval felt table, local SVG card faces,
patterned backs, and a central pot. The first two hole cards sit 10px lower
(8px on mobile). Private seventh stays masked for the opponent. Current-street
wagers appear as chip stacks in front of the acting seat; closed-round chips
collect into the pot. Cumulative paid is no longer shown as a wager.

After acting, a graded mistake shows its measured chip loss and the better
options with saved-policy frequencies. Mixed actions within the native solve
tolerance are accepted. Inaccurate solves and missing tolerances remain
ungraded. The detailed EV table highlights the chosen and preferred options.
One real native test deliberately checks where betting is preferred: measured
loss 4.236 chips, bet frequency 99.5%. This illustrates conditional decision
feedback, not a new solve-quality result.

Validation: TypeScript check and production build pass. All 12 browser tests
pass, including the existing seven workflows and five new table/feedback
checks. After the final action-name frequency and ungraded-label adjustment,
all five new checks pass again. Desktop/mobile previews inspected; seven-card
hands fit a 390px viewport, both hero seats work, and opponent private cards
stay hidden. Tests also cover lowered hole-card geometry, wager placement and
collection, a real graded mistake, mixed-action tolerance and ungraded cases.
No native solver or backend code changed. These are synthetic UI checks;
real-hand dogfooding remains deferred at 0/10.


## 2026-12-07 — Make Mac solve outcomes visible

User reported that Solve on this Mac appeared to do nothing and confirmed it
switched to Library. Read-only inspection found the backend healthy, no active
solve, and two recent quick-example jobs already ready. The isolated quick
example also completed successfully; no native solve failure was reproduced.

The UI now inserts the newly created job immediately, scrolls/focuses its card,
highlights it, and explicitly reports solving, finished, partial or failed.
Validation errors scroll into view and receive focus instead of remaining
above the bottom-of-page button. This fixes ambiguous feedback without changing
the solver. Build/type checks and both targeted end-to-end browser checks pass:
real solve -> visible/focused result -> browse -> practise, and invalid board ->
visible/focused error. User library was inspected read-only; test jobs used a
separate temporary workspace. Earlier 12-browser pass belongs to the preceding
practice release, not a newly repeated full suite.


## 2026-12-07 — Library refresh and direct continuation

Library now has manual Refresh with busy/updated-time feedback alongside the
existing two-second automatic polling. It refreshes data without page reload,
tab navigation or resetting the current selection. Continue iterations now
posts the saved spot, options and checkpoint ID directly; no Build spot detour.
The resumed run keeps a checkpoint for further continuation and receives its own
highlighted Library card. Its original result remains immutable. Removed the
obsolete Build spot resume state so a normal new solve cannot accidentally
inherit a prior continuation.

TypeScript and production build pass. Three targeted browser checks pass:
Library refresh/real checkpoint continuation, full solve/browse/practise, and
visible validation errors. The native continuation advanced from 3 to 6 sweeps;
request spot/options matched the saved job, the new checkpoint remained usable,
and the original policy checksum and iteration count were unchanged. Refresh
preserved a browser page marker and stayed in Library. Tests used an isolated
temporary workspace. No backend or solver math changed.


## 2026-12-08 — Reuse traversal buffers

Training and exact evaluation now fill caller-owned result vectors and reuse
policy, reach, action-value and private-seventh expansion buffers by recursion
depth. The unchanged player's reach is borrowed instead of copied. Each worker
owns its own scratch; heap-owned frames remain stable as recursion grows. RAII
releases frame depth on cancellation or observer exceptions. Terminal grouping,
representative values and tie-index vectors also retain capacity between calls.
Their arithmetic, card-removal corrections and reduction order are unchanged.
Public value-returning wrappers remain available. No checkpoint/policy format,
precision, solve target or game-tree change was made.

Baseline is the previously shipped Release engine at 310a13f, already using
float64 DCFR, cached parallel updates and native chance threads. No comparison
against an unoptimised serial implementation is used.

### Complete solve including policy export and exact played-policy measurement

Full 52-card K78/269 fifth-street game, uniform 91x91 physical-combination
ranges, pot 18, big bet 8, cap ONE, eight threads, target 1% pot, check every
25 sweeps, policy-only output. Four sequential runs in baseline/new/new/baseline
order, on this 16 GiB Mac. Native elapsed time includes construction, training,
quality checks and policy export; it excludes Python launch/hash overhead.

| Version | Run 1 (s) | Run 2 (s) | Median (s) |
| --- | ---: | ---: | ---: |
| Before | 12.082 | 12.782 | 12.432 |
| Buffer reuse | 11.015 | 11.495 | 11.255 |

Median total time falls **9.47%** (1.105x throughput).
All four runs stop at 50 iterations with exactly the same convergence-curve
quality objects and played gap **0.8517908823982475% pot**. The exported policy
files have identical SHA256, including their complete encoded payloads:
06ad10b7ebe3a6468723cfc6dde477fc3a34e4cf9c410c0c0e23763a3841eec2.
Peak RSS was 400.68-401.35 MiB before and 404.08-404.54 MiB after; retained
scratch slightly increases memory. This is one layout and cap one, NOT a new
full-range cap-four speed claim or a general confidence interval.

### Traversal measurements

Full ranges: fifth has cap one, sixth/seventh have cap four. Boards K78/269
or K78J/269Q. Balanced baseline/new/new/baseline runs; medians exclude the first
iteration. Fifth uses 5 timed sweeps, sixth 30 and seventh 500. Allocation counts
come from a separate extra iteration after timing, with the same operator-new
counter in both builds. This counts allocations, not allocated bytes.
All six configurations have identical complete-table hashes and exact quality.

| Street / threads | Before ms/iteration | After ms/iteration | Time reduction |
| --- | ---: | ---: | ---: |
| full5-t1 | 801.661 | 743.301 | 7.28% |
| full5-t8 | 178.512 | 175.886 | 1.47% |
| full6-t1 | 14.571 | 13.773 | 5.48% |
| full6-t8 | 14.192 | 13.185 | 7.09% |
| full7-t1 | 1.546 | 1.456 | 5.86% |
| full7-t8 | 2.205 | 2.105 | 4.53% |

The eight-thread fifth result is noisy (new run medians 184.715 and 167.057ms),
so its 1.47% aggregate iteration reduction is not a reliable standalone speed
claim. Complete-solve results above are the practical measurement. On one
thread, fifth allocations drop 315,494 -> 1,022 and sixth 4,304 -> 2 per sweep.
Removing almost all allocations gives a modest time gain: arithmetic remains
the dominant work. No more buffer tuning is proposed in this pass.

Validation: all 74 existing Python/native/product tests pass on the final code;
the new scratch-lifetime regression passes separately (75 tests total). It
checks cancellation inside recursion, unchanged committed tables, observer
exceptions, resumed traversal equality and reuse by a differently sized game,
with one and three workers. The same harness passes with address and undefined
behavior sanitizers. Production Release build and git diff --check pass.
No browser code changed. User library and research studies were untouched.

Raw benchmark requests/results, comparison harness and scripts are retained
under workspace/benchmarks/2026-12-08-traversal-buffers (excluded from Git).
Source baseline and comparison binaries remain in /private/tmp/razz-buffer-benchmark.
Next worthwhile performance investigation: profile terminal payoff arithmetic;
this buffer-only change does not establish a large algorithmic speedup.


## 2026-12-08 — Float32 comparison and default switch

Compared the same buffer-optimised native code at float64 and float32 training
precision. Float32 changes regret, average and staged tables; policy caches,
reach/value/chance calculations and exact BR remain float64. Exported policies
retain the same uint16 representation. All comparisons below use full physical-
combination ranges, pot 18, bet 8 and eight threads on this Mac. The weighted
fifth case uses all 91 holdings with nonuniform weights, not a uniform fallback.

Each case ran float64/float32/float32/float64, sequentially, fresh from zero,
with target 1% of pot and checks every 25 sweeps. Times include construction,
training, exact quality measurement and policy export, but not the additional
readback. Every one of the 16 exported policies was subsequently loaded by the
float64 engine, which re-evaluated its exact BR and matched the export's gap
and profile value to absolute 1e-10. All runs reached their target. Policies
need not be byte-identical across training precisions.

| Game | f64 seconds | f32 seconds | f64 peak MiB | f32 peak MiB | RAM reduction |
| --- | ---: | ---: | ---: | ---: | ---: |
| fifth-cap1 | 11.664 | 11.469 | 404.72 | 275.49 | 31.93% |
| sixth-cap4 | 1.507 | 1.495 | 14.61 | 10.68 | 26.92% |
| seventh-cap4 | 0.273 | 0.288 | 4.77 | 4.40 | 7.62% |
| weighted-fifth-cap2 | 99.688 | 102.068 | 1586.27 | 986.17 | 37.83% |

Values are medians of two runs, not confidence intervals. Small timing changes
are noisy. There is no consistent speedup: the weighted fifth case used 37.83%
less RAM but took 2.39% more time. This is a memory improvement, not a claimed
solver speed breakthrough.

| Game | Sweeps, both | f64 exact played gap (% pot) | f32 exact played gap (% pot) |
| --- | ---: | ---: | ---: |
| fifth-cap1 | 50 | 0.851790882398 | 0.851790934646 |
| sixth-cap4 | 100 | 0.848851806966 | 0.848852248849 |
| seventh-cap4 | 100 | 0.728731070461 | 0.728730929069 |
| weighted-fifth-cap2 | 100 | 0.781785551134 | 0.781975108698 |

The largest gap increase here is 0.0000341204 chips in the weighted cap-two
case, comfortably inside its 0.18-chip target. This is an empirical comparison
of four conditional games, not a general float32 rounding-error bound.

Full cap-four fifth-street PLANNING (not a completed solve/RSS measurement)
reports 8.06357 GiB of numeric arrays/cache at float64 versus 4.64668 GiB at
float32. No fresh full-range cap-four fifth runtime/quality comparison is
claimed. Earlier full-range sixth/seventh solves here do have cap four.

The user explicitly chose float32 as the default after these results. CMake
now defaults RAZZ_FLOAT32=ON, setup explicitly selects that default even when
upgrading an old cached build, and this computer's engine has been rebuilt.
The app's resource estimate now reflects float32. RAZZ_FLOAT32=OFF remains an
explicit opt-out. Both the Mac and fresh node bundles use the new default.

Existing user solves are preserved. The default build also produces a small
float64 companion. On a float64 checkpoint, the default executable replaces
itself with that companion, preserving its process ID, output paths and original
training precision. There is no silent checkpoint narrowing. Float32 checkpoints
continue at float32, and the float64 executable rejects float32 training state.
Played policies from either precision remain interchangeable. Keep both engine
binaries together. No backend service or checkpoint-format migration is needed.

Validation: 17 float32 independent physical-reference checks passed. The default
Release builds, type check, frontend build and all 14 browser tests pass. The
full native/product suite now has 77 passing tests, including a fresh default
CMake build, cross-precision policy readback, float32 resume, legacy float64
resume through the Library API, original-checkpoint immutability and ordinary
node bundle execution/import. The old frozen float64 profile reference permits
2e-6 chips of profile shift for float32 training (rel=0); independent physical
value/BR tolerances remain unchanged. Default engine plan confirms float32.

Raw requests, results, float64 readbacks, analysis, benchmark scripts and policy
hashes are saved under workspace/benchmarks/2026-12-08-precision, outside Git.
Disposable benchmark policies are deleted after recording hashes/readbacks;
existing user solves are untouched. No new full-hand research was run.
Next: if further performance work is wanted, test the full cap-four fifth
case on the node; the Mac measurements justify RAM savings, not a speed claim.


## 2026-12-08 — Inline continuation budgets and tighter targets

Continue iterations now opens a Library form with maximum additional iterations,
accuracy target (% of pot), and a time budget. For a completed target, the form
suggests half the measured gap (also below the previous target); unfinished
solves retain their current target. It warns when the chosen target is already
met and explains the native 25-iteration checkpoints and early stopping rules.
Inputs are validated before submitting; correcting a field clears its error.
Cancel sends no solve request. Original boards, ranges and other budgets remain
unchanged; checkpoints and result immutability follow the existing pipeline.

Validation: frontend type check and production build pass. Both targeted real-
solver browser tests pass, then pass again after the validation-message polish.
A partial solve resumes 3->10 with seven selected extra iterations and changed
accuracy/time settings. An already-ready solve suggests a smaller target; an
invalid zero target sends no POST. With a much tighter valid target, it actually
adds 50 sweeps and stops at iteration_budget, rather than stopping after 25.
Refresh, cancellation, unchanged original policy/checkpoint association and
remaining in Library are checked. Form preview inspected. Native/backend code
unchanged; the previous 77-native/14-browser pass is not claimed as a new full
suite run. These tests use an isolated workspace, not the user's saved solves.


## 2026-12-08 — Real loading progress in Practise

The first hand now shows file checking, card/range-data construction, strategy
decoding, validation and exact quality checking. Real checked/decoded bytes drive
per-phase percentages; CPU phases remain indeterminate with elapsed time. The
frontend distinguishes a fully read strategy from completed quality verification
and does not flash the panel during ordinary cached betting actions. A separate
status lock keeps progress polling responsive while the RPC lock is held. The
native rpc-progress opt-in preserves legacy rpc/inspect output and all existing
quality/integrity checks. Solver training arithmetic and file formats unchanged.

Validation after the isolation fix: 12 product/loading tests and 68 remaining
Python/native tests pass (80 total across two batches), including monotonic
native decode counts, separate RPC replies, failed-hash reporting, nonblocking
HTTP progress while the real loader is deliberately paused, and ordinary
solve/practice/resume/node workflows. TypeScript and production build pass.
All 16 browser checks pass; the six loading/practice checks pass again after
suppressing cached-action panel flashes. The browser presentation test controls
only progress-response/timing fixtures; its strategy/hand are native. Separate
native/HTTP tests and the real large-policy check below validate actual progress.

A read-only link of the retained 393,123,766-byte policy was loaded in an isolated
workspace through the actual browser/API/native pipeline, without fake counters.
Observed phases: file checking, card data, reading strategy, validation, quality
checking; the load succeeded and the panel disappeared when the hand arrived.
Reading advanced to 99.78% in the polled samples (native completion is 100%);
verification followed separately. Total observed wait was 50.211 seconds under
concurrent validation work, not a clean performance benchmark. Decoding was
the longest observed phase. Trace: workspace/validation/2026-12-08-load-progress.
The source policy was never written or copied into user job storage.

TEST-ISOLATION INCIDENT AND CORRECTION
The initial new test imported backend storage before test_product selected its
temporary workspace. That first 12-test run consequently created nine Integration
example jobs and associated sessions in the real Library. Those exact IDs were
removed from Library into /private/tmp/razz-progress-test-cleanup for inspection;
no user solve was deleted. Test startup also applied its ordinary stale-running
marker to the existing K78/269 all-holdings entry. Inspection found no live
engine, no completed policy/checkpoint and last progress at 105 sweeps; its files
remain preserved and its status remains accurately interrupted. This inspection
does not establish why its engine ended. The retained ready example is intact.

New tests/conftest.py selects disposable storage before any test-module imports.
An autouse session guard refuses to run against any other workspace; the old
module-order-dependent assignment is removed. All 80 tests above were rerun with
this guard, and the user Library afterward contains only its two original jobs.
The normal local app is running on port 8787 with the updated backend. No new
research or user solve was started. Next useful performance work is profiling
and reducing large-policy decode time, now visible in the loading stages.

## 2026-12-08 — Practice verdicts, session score and separate targets

Practice now leads graded actions with green Correct/red Mistake. All legal
actions have frequencies, EVs and measured one-action losses. Ungraded reasons
sit below the comparison. The session score counts correct/mistaken/ungraded
decisions, graded accuracy and EV loss, plus recent action EVs; it persists
across hands and tab switches within the browser tab and can be reset.

Grading tolerance is independent of the solve stopping target. Library training
can stop on overall exploitability, local regret on up to eight frozen observed
practice decisions, or both. Cases exclude opponent hidden/future cards and are
scoped to the same spot's training ancestry. This is not all-information-set
certification or case-only training. Fresh training is explicit when no resume
checkpoint exists. Final local targets use the quantized played policy; imported
node targets are independently remeasured instead of trusting reported success.

Validation: 16 product/loading/training tests pass, including a forged node-local
success report rejected by remeasurement, observable-only case collection,
continuing beyond an already-met global goal, and unchanged grading after
tightening the solve target. The other 68 native/math tests passed after the
shared advice refactor (84 total across batches). Independent old/new native
advice comparisons matched exactly on 23 decisions. All 17 browser tests pass,
including correct/mistake scoring, reset and persistence, subordinate ungraded
feedback and a real local-target Library training flow. TypeScript, production
build and diff whitespace checks pass. Release float32/float64 binaries built.
No performance speedup or full-hand quality claim. User saves preserved.

## 2026-12-08 — Stop acknowledgement and triangular holding view

The reported solve had already stopped training at 27 iterations and had a
resume checkpoint; it was finalizing the played policy while Library still
labelled it running. Stop now acknowledges immediately, persists the request,
and displays finalizing status across refreshes. Stage messages distinguish
measurement, resume-checkpoint saving and played-policy writing/checking. Repeat
stop, continuation and deletion are disabled during finalization. No force-kill
or change to training/finalization arithmetic was introduced.

Strategy now displays all 91 private rank pairs in a triangular grid. Coloured
widths represent action frequencies. Seventh-card rows combine using actual
node-reach weights rather than equal weights. Grey cells are outside the range
or have zero reach. Selection gives exact percentages; the detailed table
remains expandable and stays expanded across seventh-card filter updates.
Bricked is explained inline from the existing exclusive classifier definition.

Validation: 12 product/loading tests plus four finalization-state tests pass;
the real stop test resumes its checkpoint and matches a fresh solve. All 19
browser tests pass, including immediate stop acknowledgement before the HTTP
reply, save-stage controls across reloads, weighted 25%/75% seventh-card mixes,
zero-reach cells, and sixth/seventh filtering. TypeScript, production build and
diff checks pass; screenshots inspected. Solver arithmetic unchanged. Main app
restarted only after it was idle; test server uses disposable storage.

## 2026-12-08 — Strategy loading progress

Strategy now reuses the native policy-loading progress endpoint and shared
Practice indicator: real byte-based percentages, stage labels and elapsed time.
Pending view/class-EV work remains indeterminate when no measurable percentage
exists. Polling stops and the indicator disappears when the browse completes.
Shared styles were moved into the component stylesheet. Backend/solver unchanged.

Nine targeted browser tests pass: Strategy and Practice loading percentages,
quality-verification phase and polling cleanup, class summaries/triangle, and
all five practice-table checks. Progress presentation uses delayed real browse
responses with controlled stage samples; existing native progress tests cover
actual counters. TypeScript, production build and diff checks pass; screenshot
inspected. Updated frontend is served by the existing app; no restart required.

Strategy acting-seat headings now include public board ranks, e.g.
“Street 5 · Seat 1 (K78) to act”. Fifth-root reviews append the selected public
sixth card on later streets; private cards are never included. Frontend-only.
TypeScript/build and five existing strategy/late-street browser checks pass.

## 2026-12-08 — GitHub and GPL-3.0

Configured https://github.com/HAWinther/RazzSpotSolver.git as origin for the
product branch, published as main. Added the unmodified GNU GPL version 3 text,
GPL-3.0-only frontend metadata and README notice; retained vendored MIT notices.
Node source bundles include LICENSE. Generated dependencies/builds, user solves
and study workspaces remain excluded. No study branch or local runtime data is
included in this push.

## 2026-12-08 — Alternating DCFR player updates

The former solver computed both players’ deltas against one frozen strategy and
committed them together. Alternating now lets the second traversal see the first
player’s updated regret-matched strategy. Both traversals still count as one
iteration. DCFR parameters stay alpha=1.5, beta=0, gamma=2. A virtual staged view
preserves full-sweep cancellation without copying persistent tables.

Exact best-response pilot curves, float32 tables, double values/BR, threads=8:
all rank pairs per player, starting pot 18, big bet 8. Sixth/river cap four;
fifth cap one. Weighted case uses nonuniform rank holdings. Equal-sweep figures:

| Spot | Simultaneous at 100 (mbb) | Alternating at 100 (mbb) | Ratio | Simultaneous at 400 | Alternating at 400 |
|---|---:|---:|---:|---:|---:|
| sixth-unpaired | 19.099069 | 1.604199 | 11.91x | 3.683010 | 0.083071 |
| sixth-paired | 0.871793 | 0.310508 | 2.81x | 0.013775 | 0.004906 |
| sixth-weighted | 19.399689 | 2.470833 | 7.85x | 4.027740 | 0.122902 |
| river-unpaired | 16.396692 | 0.869665 | 18.85x | 4.496424 | 0.110227 |
| fifth-cap-one | 4.558316 | 0.226731 | 20.10x | 0.428519 | 0.014428 |

Pilot wall times overlapped compilation/tests and are not clean performance
claims. All pilot numerical endpoints remain valid. Curves against sweeps and
wall time, requests and CSV are retained at
workspace/validation/2026-12-08-alternating/. Convergence plot: convergence.png.

CLEAN NATIVE REPEATS
Three sequential, order-balanced repeats per mode after our builds/tests ended,
using the production solve/export path on full-range K78J / 269Q, cap four.
These include quantized-policy exact BR and export time. Ordinary background
Mac workload remained and timing variance was visible.

| Setting | Simultaneous median wall | Alternating median wall | Simultaneous median mbb | Alternating median mbb |
|---|---:|---:|---:|---:|
| 100-sweeps | 1.703s | 1.950s | 19.099176 | 1.606755 |
| 3-second-budget | 3.092s | 3.084s | 10.818794 | 0.933805 |

At the equal three-second training budget, total wall time including finalization
was about 3.09s in both modes and median exploitability was 11.59x lower. Paired
repeat ratios ranged from 5.02x to 11.77x. At 100 sweeps, alternating cost about
14.5% more median wall time but had 11.89x lower exploitability. This isolates
schedule effects inside Spot Solver; the unnamed other solver was not run.
There is no universal 10x guarantee, no cap-four fifth timing claim and no
full-hand claim. The paired-board gain is materially smaller.

VALIDATION AND ROLLOUT
The literal half-commit reference agrees bit for bit in float32 and float64,
for CFR and DCFR, all three commit modes, and threaded traversal. Cancellation
during the second traversal leaves the persistent tables and iteration count
unchanged; a subsequent complete iteration matches the reference. New and
actual legacy checkpoints resume identically to matching fresh runs. The old
50-sweep simultaneous value regression remains explicitly tested.

91 Python/native tests pass across batches. The initial suite had 88 passes
and three obsolete product-test expectations: fixed simultaneous profile value,
fixed 50-sweep stopping count (now 25), and a stop/resume comparison accidentally
using the old installed engine. Those were corrected; all ten targeted product
and checkpoint checks pass on the final build. The independently installed
engine checkpoint check also passes. Five real browser solve/library/practice
workflows pass. Separate Release float32/float64 builds and diff checks pass.

Fresh Mac/node solves now default to alternating. Existing saved policies and
running native processes are preserved. Old checkpoints retain simultaneous
updates for reproducibility; use a fresh solve for the new schedule. Checkpoint
and policy metadata record it. CLI can explicitly select either schedule, with
matching required on resume. Both tested binaries installed atomically.

Reference: Brown & Sandholm, Discounted Regret Minimization (2019), and the
authors’ alternation overview:
https://www.cs.cmu.edu/~sandholm/cs15-888F25/CFRspeedups-Slides.pdf
Next useful comparison: reproduce the user’s exact spot and target with both
solvers, including iteration definitions and exported-policy quality.

## 2026-12-08 — Full-range cap-four fifth readiness

Three frozen conditional HU games: K78/269 uniform, K77/269 uniform, K78/269
with symmetric full-support low-card-biased weights. All have 91x91 holdings,
starting pot 18, big bet 8, cap four, alternating DCFR (1.5,0,2), float32 tables,
double values/BR, eight threads. No checkpoint writes; played policies retained.
Nonuniform weights are synthetic analysis priors, not inferred early-street GTO
ranges. Manifest, engine hash, exact inputs, plans, native curves and sampled
observable decisions are retained in:
workspace/validation/2026-12-08-fifth-readiness/

Before running, the gate was frozen: exported-policy exact gap <=0.1% of pot;
<=600 seconds end to end; >=90% grading on seeded on-policy observations at the
separate 1%-of-pot grading tolerance; observations on all remaining streets.
The native training budget was 600s with independent bounded finalization.
Each case used eight fixed seeds per seat per mode: 16 profile hands plus 16
passive check/call stress hands. Counts below are observations, correlated within
hands; they are not all-information-set guarantees or confidence intervals.

| Case | Sweeps | End-to-end seconds | Exported gap (% pot) | Profile graded | Passive graded | Gate |
|---|---:|---:|---:|---:|---:|---|
| unpaired | 98 | 647.7 | 0.109264 | 36/36 | 23/50 | failed |
| paired | 100 | 641.6 | 0.060706 | 17/17 | 31/49 | failed |
| nonuniform | 55 | 646.3 | 0.394393 | 23/26 | 27/52 | failed |

All policies were independently measured after uint16 quantization. The paired
case reached the accuracy target; uniform ended just above it; nonuniform did
not reach it. Both uniform cases narrowly exceeded the end-to-end time gate,
including about 40–45 seconds of finalization. The cohort did not pass, so the
larger trainer-pack expansion was not launched and no certified pack was released.
All three measured policies remain available in Library under Readiness titles.

The nonuniform timing is environmentally confounded. During that run, a 33.8s
vm_stat sample measured 246.4 MiB/s swap-in, 223.4 MiB/s swap-out, 435.6 MiB/s
decompression and 454.4 MiB/s compression. pmset reported CPU_Speed_Limit=65
(with no recorded thermal warning). These resource conditions were not recorded
for the first two cases; no clean per-range speed comparison is claimed. The
nonuniform and uniform games have the same numeric table size, 4,989,336,320
bytes. Their timing difference cannot be attributed to algorithmic range scaling
from this run. Resource sample is saved beside the third result. No unrelated
process was stopped or changed.

On-policy grading passed 100%, 100%, and 88.5% of sampled observations. Passive
path grading was 46.0%, 63.3%, and 51.9%. At the stricter 0.1%-pot LOCAL threshold,
profile samples passing were 14/36, 15/17 and 4/26 respectively; this tests local
regret only and does not override global/coverage requirements. Passive maximum
local regrets reached 8.02 and 17.56 chips in the first two cases. Improving the
overall gap alone does not establish reliable grading after arbitrary deviations.
The existing ungraded fallback is correctly retaining that distinction.

The standard-library runner scripts/benchmark_fifth_readiness.py preserves
existing Library jobs and measures native solve/export and seeded grading
separately. A disposable narrow-range end-to-end control passed before the full
runs; it is not included in numerical conclusions. Three app/native solves and
96 seeded hands completed. No solver arithmetic or browser code changed.

A source-only node-batch.tar.gz (about 199 KiB) is prepared in the campaign
directory. It builds once, runs the same three cases sequentially at 32 threads
with up to 30 minutes training per case, measures the exported policy, assesses
the same seeds and writes results/summary.json plus standard per-case import
archives. Run in a new directory with: bash run-batch.sh 32. Archive paths, source
hashes, Python/shell syntax and normalized requests were verified. It has NOT
been run on the node. SSH hostname and working directory were requested.

Next: obtain a clean node measurement to finish the 0.1% target; then address
local grading after deviations before claiming a broadly reliable full-runout
trainer pack. Full-hand research remains parked.
