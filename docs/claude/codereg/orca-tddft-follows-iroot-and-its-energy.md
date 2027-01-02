---
type: pitfall
title: "ORCA %tddft: any run type but Energy follows excited state IRoot, and FINAL SINGLE POINT ENERGY is that state's energy"
area: codereg
paths: ["scripts/parsers/ai.orca", "scripts/parsers/verifyinput", "scripts/parsers/orca.desc", "scripts/parsers/orca.energy", "tests/tddft/run_tests.py"]
issues: []
---
With a `%tddft` block, ORCA's Opt, Freq, EnGrad, NEB, IRC and GOAT work on
excited state IRoot (default 1), not the ground state. ai.orca therefore
refuses Calculate excited states for any RunType but Energy, and the checker
calls a deck with `%tddft` and such a keyword BAD unless `%tddft` has `iroot`.

Even in an Energy run, ORCA 6.1.1 prints `FINAL SINGLE POINT ENERGY` as
E(SCF) + DE(CIS) of root IRoot (`tests/parsers/fixtures/orca/h2co_tddft.out`:
-114.2082 against the SCF -114.3559), and `orca.energy` stores that line as
TE. A second `$new_job` step with `%tddft` after an optimisation would put
that excited-state energy at the end of the optimisation's energy trace,
which is why the two-step form was not used.
