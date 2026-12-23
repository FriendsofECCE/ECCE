---
type: map
title: "ECCE-QM transition-state search (#452): runtype ts, P-RFO with mode following, run type name"
area: codereg
paths: ["src/qm/optimizer.cpp", "src/qm/tspath.cpp", "src/qm/main.cpp", "src/qm/input.cpp", "scripts/parsers/ai.ecceqm", "scripts/parsers/verifyinput", "data/client/cap/ECCE-QM.edml", "tests/qm/ts_test.py", "tests/qm/ts_two_ends_test.py"]
issues: [452, 419, 509, 1474, 1480]
---
`runtype ts` in the engine input is `optimize_ts` (partitioned RFO from a
computed Hessian, Bofill updates, `ts_hessian_every n` to recompute) followed
by the ordinary frequency run; stage 1 of #452, IRC is not part of it. The
Hessian is the one frequency runs use (analytic for RHF/UHF and RKS/UKS,
finite differences otherwise), now behind the `derivatives` lambda in
`main.cpp`.

* The output is an optimisation's (`progress opt`, GEOMTRACE, TE) plus the
  frequency blocks, so no parser key was added; the Progress box shows the
  `opt` stage. The run exits 1 unless the final frequencies have exactly one
  imaginary mode.
* The run type in the Calculation Editor is `Transition State (Opt-TS)`
  (`ECCE-QM.edml`, `RunType()` in `ai.ecceqm`). The existing "Transition
  State (QST)" and "(NEB-TS)" names are not reused for it: they belong to
  the #419 flow (reactant and product structures picked
  from other calculations, `CalcEd::tsRuntypeSelected`), which ORCA and
  Gaussian use to build their own guess; a search from the editor's own
  structure needs none of it. ECCE-QM's search from two ends does use that
  flow, as `Transition State (Two Ends)` (#1480). A single atom is not offered the run type
  (the exclusion list in `CalcEd.C`).
* No constraints and no dummy atoms (input error; `ai.ecceqm` and
  `verifyinput` say so too).
* The followed mode is the lowest at step 1, then the one with the largest
  overlap with the previous step's mode (not "the lowest" each time).
* Oracle: ORCA 6.1.1 `OptTS TightOpt Freq` (`gen_ts_oracle.py`,
  `ts_oracle.json`), HCN <-> HNC HF/STO-3G and HF/6-31G*; the start
  geometry is a bridged guess in `ts_cases.py`.
* #509: from a relaxed-scan point (Cl- + CH3F, C-Cl 2.0 A) the updated Hessian
  lost its negative eigenvalue after two steps and the walk drifted along a
  flat ridge. Fixes: exact Hessian at every step by default wherever
  `analytic_hessian_available` holds (`ts_hessian_every` -1 = auto, decided in `main.cpp`), recompute when no
  negative curvature is left, overlap-follow falls back to the lowest mode
  below 0.5 overlap, wrong-sign steps are retried shorter. `ts_follow` picks
  the first mode by overlap with a scanned coordinate but is NOT the default:
  a scanned bond overlaps most with the symmetric stretch, not the reaction
  mode. Test: `tests/qm/ts_scanpoint_test.py` (ORCA oracle).
* #1474: overlap following alone can hand the walk over to a stiff vibration
  of positive curvature. From that scan point the reaction mode's curvature
  went from -0.045 to about zero in one 0.6 bohr step, and the best overlap
  (0.65) was the umbrella mode at +0.136; the walk climbed it by 2 hartree into
  a collapsed structure, where rounding decided what came next. Two rules now
  hold together: once the followed mode has been negative, a positive one is
  not followed while another is negative, and a step is at most 0.3 bohr.
  Both are needed: with the cap alone none of 17 starts arrived, with the rule
  alone one of four failed.
* That start has C3v symmetry and its saddle point only Cs: the gradient along
  the bend is rounding noise, so runs differ in when and which way they leave
  the axis. Judge any change to the search on many starts moved by 1e-7
  angstrom, not on one; one run passes or fails by luck.
* Search from two ends (#1480, `tspath.cpp`): the pair potential of the path is
  blind to rotation and to handedness. For an inversion the two ends have the
  same distances, and without `remove_turns` the images fall onto the ends and
  the path becomes a rotation that the last superposition removes: no barrier,
  for some orientations only. Test with randomly turned ends.
* An end that is no minimum at the level of the run optimises to the other one
  (F- + CH3Cl in HF/3-21G gives CH3F + Cl-); "the same structure" is then right.
