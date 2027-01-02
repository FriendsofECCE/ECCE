---
type: pitfall
title: "A stored calculation without THERMOSIGMA gets sigma = 1: every recomputed G and reaction delta G is off by RT ln sigma (#1512)"
area: codereg
paths: ["src/apps/thermo/ThermoGather.C", "src/dsm/edsiimpl/DavPropCache.C", "src/tdat/thermo/ThermoChem.C", "scripts/parsers/orca.pntgrp", "data/client/examples", "tests/apps/gibbs_one_reaction_test.py"]
issues: [1512, 854]
---
`gatherThermoInput` takes sigma from THERMOSIGMA, else from PNTGRP, else 1.
Stored calculations are not re-parsed, so examples stored before a parser
learnt to emit THERMOSIGMA (ORCA's `orca.pntgrp`, #854) have neither, and
ecce-thermo, the Thermochemistry panel, Energy Calculator, Reaction overview
and workflows all used sigma = 1 without saying so. Butadiene + ethylene ->
cyclohexene came out RT ln 8 = 5.2 kJ/mol above ORCA's own delta G, although
ORCA's treatment (Grimme qRRHO, 100 cm-1) is ECCE's default. The 43 stored
ORCA examples now carry the sigma ORCA printed (copied from the last
"Point Group: X, Symmetry Number: N" line of the stored output); a new stored
example must have it too, which `gibbs_one_reaction_test.py` checks. The
near-symmetry warning (ecce-thermo without `--reactions`, 0.05 A) only warns.

The ORCA parses themselves never stored it either: `DavPropCache::put`
stopped reading a script's output after storing PNTGRP as metadata, and
`orca.pntgrp` prints THERMOSIGMA after PNTGRP. It now reads on, so a fresh
ORCA parse stores the same THERMOSIGMA as the stored copies
(`apps_examples_preparsed` compares the two).
