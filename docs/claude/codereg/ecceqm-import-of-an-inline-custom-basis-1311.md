---
type: pitfall
title: "An imported ECCE-QM run with an inline custom basis had no stored basis, so its orbitals were refused"
area: codereg
paths: ["scripts/parsers/ECCE-QM.expt", "tests/parsers/ecceqm_custom_basis_test.py", "src/tdat/chemistry/ResultsFromCalc.C", "src/comm/commxt/JobParser.C"]
issues: [1311]
---
The ECCE-QM output says only `basis custom`, not the shells, so
`ECCE-QM.expt` wrote no `.gbs` and the calculation had no basis record
(a named basis is written as `NameBasis`). The MO coefficients then could
not be matched to AOs ("the stored basis set does not match the orbital
coefficients"). `ECCE-QM.expt` now reads the `basis_data` block from
`<root>.qmin` beside the output and writes a `NumericalBasis`. An output
imported without its deck still has no basis; the engine does not echo the
shells. The import stages the output in a temp directory as a link, so `JobParser::importCalculation` links the deck in beside it. Shipped examples must be re-stored (`tools/examples/preparse.py`)
after a change here.
