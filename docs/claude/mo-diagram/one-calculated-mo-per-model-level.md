---
type: pitfall
title: "One calculated MO per model level; a merged C1 level keeps its first MO's number (#1595)"
area: mo-diagram
paths: ["src/tdat/chemistry/ModelDiagram.C", "include/tdat/ModelDiagram.H", "tests/modellabels/modellabels_test.C", "tests/modiagram/expected/orca-nh3-c1.dump"]
issues: [1595, 1212]
---
`ModelDiagram::matchCalculated()` pairs model levels with calculated levels.
Matching each model level on its own (argmax overlap) let two close model
levels take the same calculated level, and nothing complained: NH3 without
symmetry drew two levels both labelled 7*. It is now an assignment, best
overlap first, and no calculated MO is used twice.

Only for levels named by bare MO numbers (C1, the levels the merge below
applies to). With symmetry labels a label names an irrep's level, and two
model levels of one irrep on the same calculated level is the calculation's
answer: the assignment there pushed benzene's second e2g* onto a split-off
MO labelled "1e2g*" and Cr(CO)6's a1g* from 11a1g to 10a1g, so symmetric
spectra keep the per-level best match (benzene case in tests/modellabels).

Without symmetry labels, `mergeNearDegenerate()` joins levels closer than
0.5 mEh into one (#1212). That makes a calculated level bigger than the model
level it is matched to: a single model sigma* scored against the merged pair
{9,10} beat the pair {7,8}, because a two-MO subspace holds more of it. So a
model level takes only as many MOs of a calculated level as it has orbitals,
and a calculated level shared out like that is split into the parts taken
(and what is left).

The merge used to renumber the merged list 1..n, so every label after a
merged pair was one too small (the NH3 lone pair, MO 5, read "4"). A merged
level now keeps its first MO's number; the hover lists all of them ("Matches
MO 3–4").

The capture fixture orca-nh3-c1 is the only stored dump with a merged level,
and it failed from #1212 (909e647f6) until this fix without anyone reading the
diff; tests/modellabels holds the NH3 case as a unit test.
