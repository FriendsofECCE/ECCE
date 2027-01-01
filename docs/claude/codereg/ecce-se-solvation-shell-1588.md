---
type: map
title: "ECCE-SE solvation shell: the input words, the growth and what the output holds"
area: codereg
section: "New-code checklist (gotchas found integrating ORCA, issue #38)"
paths: ["src/xtb/cluster.cpp", "src/xtb/run.cpp", "scripts/parsers/ECCE-SE.expt", "scripts/parsers/ai.eccese", "tests/xtb/solvation_shell_test.py"]
issues: [1588, 1585]
---
`runtype solvate` of `ecce-se`, run type `Solvation Shell`; the code is in
`src/xtb/cluster.cpp`, not in `conformers.cpp`.

* **The explicit solvent is `shell_solvent`, not `solvent`**: `solvent` is the
  implicit (CPCM) model that the optimiser carries, so both can be set at once.
  `nsolv` is the number of molecules; `conf_seed` seeds the placements.
* **The result is one cluster, written as an ensemble of one**: the results
  (`begin atoms`, `TE`, `MULLIKEN`) are the last cluster, solute atoms first,
  and so is `begin conformer 1`. Without that block the cluster was not stored:
  a `begin geometry` would be a one-step GEOMTRACE, which PropertyTask leaves
  out of the list unless CONFREL makes it an ensemble; a trace cannot grow step
  by step either (one row count per PropTSVecTable).
* **A placement is kept only if the bond graph is the previous cluster plus the
  solvent's own** (`bondGraph` equality); a proton that moved to the solute is
  dropped. If all ten fail the run stops with a message.
* **The trials are drawn serially from one seeded generator**, optimised in
  parallel: the result does not depend on the number of threads.
* Binding is against the previous cluster and one free solvent molecule that was
  optimised in the same implicit solvent. The progress line `progress solvation
  step=k/N` is shown as `refine point=k/N` by `eccese.desc`.
