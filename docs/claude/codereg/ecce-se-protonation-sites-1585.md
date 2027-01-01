---
type: map
title: "ECCE-SE protonation sites: where the proton goes, what is dropped, and the charge of the result"
area: codereg
section: "New-code checklist (gotchas found integrating ORCA, issue #38)"
paths: ["src/xtb/conformers.cpp", "src/xtb/run.cpp", "scripts/parsers/ECCE-SE.expt", "scripts/parsers/ai.eccese", "tests/xtb/protonation_test.py"]
issues: [1585, 1535]
---
`runtype protonate` of `ecce-se`, run type `Protonation Sites` (the name the
Protonation Sites panel knows from CREST). It reuses the conformer search's
output blocks, so `GEOMTRACE` and `CONFREL` come from the same `begin conformer`.

* **The header `charge` is the charge before protonation**; the structures, `TE`
  and `MULLIKEN` carry charge + 1. `ECCE-SE.expt` adds 1 when it imports, so the
  imported fragment is the cation.
* **The proton is the last atom** of every structure; `begin protonation_sites`
  names the atom that took it, by rank.
* **A structure is kept only if its bonds are the molecule's plus the new X-H**
  (`bondGraph` equality); a proton that moved on is dropped and counted in
  `conformer_bonds_changed`.
* **Equal sites are removed after the optimisation** (same atom kinds as a multiset, energy,
  rotational constants and `matchRmsd` with each side's own graph, rotation or mirror),
  not before: the lone-pair direction of
  two symmetric atoms need not be the same start.
* The default window is 120 kJ/mol (ECCE-SE's windows are kJ/mol); CREST's is
  30 kcal/mol. A weakly basic site such as the amine N of 4-aminopyridine can lie
  outside it; the test uses 400.
* **`Graph ==` compares bond lists by atom number**, so two protonated
  structures with the proton on symmetric atoms (C2/C6 of pyridine) never compare
  equal that way; compare `kind` multisets and match with the two-graph
  `matchRmsd` (`sameStructure`, used by protonation sites and tautomers).
* **The drop counters are not reset between the rough and the tight pass**: a
  start dropped by the rough one (acetamide's C-protonation) would vanish from
  the counts; candidates = duplicates + above window + bonds changed + not
  converged + found (tautomers: + `tautomer_unmoved`).
