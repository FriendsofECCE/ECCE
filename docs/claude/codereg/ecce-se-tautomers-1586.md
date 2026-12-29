---
type: map
title: "ECCE-SE tautomers: protonate, then deprotonate; what counts as a tautomer and the atom order"
area: codereg
section: "New-code checklist (gotchas found integrating ORCA, issue #38)"
paths: ["src/xtb/conformers.cpp", "src/xtb/run.cpp", "scripts/parsers/ECCE-SE.expt", "scripts/parsers/ai.eccese", "tests/xtb/tautomer_test.py"]
issues: [1586, 1585]
---
`runtype tautomerize` of `ecce-se`, run type `Tautomers` (the name the
Tautomers panel knows from CREST). It reuses the sites and the coarse step of
`protonationSites`, and the output blocks of the conformer search.

* **Protonate, then take an N/O/S hydrogen off.** The one that goes leaves its
  slot to the new proton, so every structure has the atoms of the input in the
  same order (the Builder and the Conformers panel rely on that).
* **A tautomer is a hydrogen on another atom.** Kept: the heavy-atom bonds
  equal to the molecule's, every H with one heavy neighbour, and the count of H
  per heavy atom different from the input. `bondGraph` equality cannot be used:
  its atom kinds include the neighbours, so a moved H changes them.
* **The input form is one candidate**, not a by-product of removing the added
  proton; the others with the same H counts are dropped, not deduplicated.
* The charge is the input's (`ECCE-SE.expt` adds nothing, unlike protonate);
  `begin tautomers` gives `rank from to` (atom numbers), `0 0` for the input form.
* H can go to any site (carbon included) but only N, O, S hosts lose one, so
  a C-H that moves away is not searched, and tautomers that need two protons moved are found only if they arise from one
  protonation.
