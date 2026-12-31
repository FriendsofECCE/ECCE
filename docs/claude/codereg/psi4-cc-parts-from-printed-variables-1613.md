---
type: map
title: "Psi4 coupled cluster: the energy parts are Psi4 variables the input prints, not the module's own printout (#1613)"
area: codereg
paths: ["packs/Psi4/parsers/ai.psi4", "packs/Psi4/parsers/psi4.desc", "packs/Psi4/parsers/psi4.results", "packs/Psi4/properties/properties", "tests/packs/psi4_pack_test.py"]
issues: [1613]
---
Conventional, DF and CD CCSD(T) run in different Psi4 modules (ccenergy, fnocc/occ),
each with its own printout. ai.psi4 therefore makes a CC input print the variables
`SCF TOTAL ENERGY`, `MP2 TOTAL ENERGY`, `CCSD CORRELATION ENERGY`, `CCSD TOTAL ENERGY`,
`(T) CORRECTION ENERGY`, `CCSD(T) TOTAL ENERGY` (those set) under a line `ECCE energy parts`,
followed by the blank line that opens `ECCE total energy`. The desc entry ends on that blank
line, so the TE entry still sees its own Begin line. Keys: ESCF, EMP2, CORRELTN (the CCSD
part, as NWChem), ECCSD, ECCSDTPERT; the (T) correction had no key in any code, so the pack
brings `ECCSDTCORR` (Components). An output made outside ECCE has none of these.

Psi4 1.11 facts (water, OH, cc-pVDZ): the SCF takes the CC's kind of integrals
(`scf_type pk`/`df`/`cd` with `cc_type conv`/`df`/`cd`); DF/CD CC is RHF only, so UCCSD
is always conventional; `oeprop(wfn, ...)` works on the CC wavefunction (SCF density);
all three kinds set the MP2 variables.
