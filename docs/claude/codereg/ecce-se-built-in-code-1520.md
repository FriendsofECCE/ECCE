---
type: map
title: "ECCE-SE is a built-in code from a pack: <BuiltInProgram>, ecce-qm's output format, and the optimiser both programs share"
area: codereg
section: "New-code checklist (gotchas found integrating ORCA, issue #38)"
paths: ["src/xtb", "src/qm/optimizer.cpp", "src/qm/geom.cmake", "packs/ECCE-SE", "data/client/cap/ECCE-SE.edml", "scripts/parsers/eccese.desc", "scripts/parsers/eccese_job.py", "scripts/parsers/ECCE-SE.expt", "tests/xtb"]
issues: [1520]
---
**ECCE-SE** (program `ecce-se`, `src/xtb`) is GFN2-xTB written from the papers;
never read xtb, tblite or dftd4 source for it. The tables come from Apache-2.0
projects through `src/xtb/extract_data.py` (`third_party/gfn2-tables`).

* **No code name in C++.** `<BuiltInProgram>ecce-se</BuiltInProgram>` in the
  `.edml` is what makes `RefMachine::bundledCode()` offer it on `localhost`
  without registration. A new built-in code needs only that line.
* **Output is ecce-qm's.** `ecceqm.parse` reads it, so a change of a block there
  must be made with `tests/xtb/ecce_code_test.py` in mind. `eccese.desc` holds
  copies of the entries of `ecceqm.desc`.
* **Status 2 is not a failure.** The program returns 2 for a run that ended
  without converging; `eccese_job.py` turns it into 0 so that gensub's
  `NOT_CONVERGED` marker (`^not_converged`) gives the state. Without that the
  job is Failed. Unconverged charges give no `energy_total`, atoms or orbitals:
  the parser would show them as results.
* **The optimiser is shared.** `min_curvature`, `hessian_memory` and
  `gradient_suffices` of `qm::OptOptions` are off for ecce-qm and set in
  `src/xtb/run.cpp`. The three belong together: a softer start Hessian alone
  sends caffeine's methyl groups to another minimum. Steps, 82-atom peptide:
  154 without, 48 with them.
* **Compare steps at equal energy.** The peptide's surface has a plateau at
  -128.92016 Eh; a step criterion alone walks across it to a minimum 0.6 mEh
  lower, which looks like a slow optimiser.
