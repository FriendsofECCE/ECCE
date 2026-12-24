---
type: pitfall
title: "Gaussian 16 reads the order in PG= as two digits: PG=D6H runs in D2h, PG=D06H in D6h (#1489)"
area: codereg
paths: ["scripts/parsers/ai.gauss16", "tests/symmetry/run_tests.py"]
issues: [1489]
---
`Symmetry=(PG=D6H,Loose)` is accepted without a word and lowers the group:
C2V ran in C2, C3V in C1, D3H, D5H and D7H in C2, D4H and D6H in D2h. With
two digits (`PG=C03V`, `PG=D06H`) each runs in the group named. TD, OH, IH, CS
and D10H have no single digit and were right all along.

**C2, C2V and C2H are not named at all**, only `Symmetry=Loose`. If the
molecule has a higher group than the one chosen (Td with C2v), `PG=C02V`
crashes l202 ("no axis specified"); with `Axis=` that runs, but the axis then
crashes a molecule that is C2v itself. No other table group crashed, on 35
molecules of different groups.

A name without a digit (`D H`, an axis above C10) is a syntax error and is left
out. C*V and D*H go as C04V and D04H; Gaussian still finds the linear group.

Quick check without an SCF: `%KJob L202`, then "Full point group" in the output.
`ai.gauss09` still writes one digit (retired; not tried).
