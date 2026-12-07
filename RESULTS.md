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
