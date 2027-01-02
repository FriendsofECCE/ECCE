---
type: pitfall
title: "ORCA's FINAL SINGLE POINT ENERGY of a TD-DFT run is the excited state: orca.energy takes DE(CIS) off"
area: codereg
paths: [scripts/parsers/orca.energy, scripts/parsers/orca.cisde, scripts/parsers/orca.desc, tests/parsers/orca_tddft_te_test.py]
issues: []
---
With `%tddft` (or `%cis`) ORCA prints a "CIS/TD-DFT TOTAL ENERGY" block,
`E(tot) = E(SCF) + DE(CIS)` of IRoot (root 1 by default), and its
"FINAL SINGLE POINT ENERGY" is that E(tot). Stored as TE it made the Total
Energy, the Energy Calculator and Compare Energies use S1.

`orca.cisde` ([CISDE], no property of its own) leaves DE(CIS) in
`orcaCisDE`; `orca.energy` subtracts it from the next final energy and removes
the file, for TE and TEVEC alike. Subtracting from the final energy, rather
than reading E(SCF), keeps whatever else ORCA adds to it (dispersion, gCP).
The excited states themselves stay in EXCIENERGY. Tests that replay blocks
must run them in file order in one directory (`run_tests.py` does).
