---
type: pitfall
title: "ECCE-QM Refine Ensemble reads its members from the staged ensemble.xyz"
area: codereg
paths: [scripts/parsers/ai.ecceqm, scripts/parsers/verifyinput, scripts/parsers/ecceqm.desc, data/client/cap/ECCE-QM.edml]
issues: [1590]
---
The run types "Refine Ensemble (Energy)" and "Refine Ensemble (Geometry)" write
`runtype refine_energy` / `refine_opt` and an `ensemble` block that ai.ecceqm copies
from the staged input file `ensemble.xyz`: one xyz frame per member, the comment line
optionally `member K source_energy_kcal X` (members are numbered by frame order when K
is missing). Every frame must have the same atoms in the same order, or ai.ecceqm stops.

Like neb_product.xyz, the file must be listed in ECCE-QM.edml as an input file, and
Save removes staged inputs (`removeInputFiles`): whatever stages it (stage 2b, the
Organizer item) must write it again from a stored link to the source ensemble on every
Save, not once.

verifyinput counts the atoms of the first member only, and checks every member line.
ecceqm.desc stores the conformer blocks as GEOMTRACE + CONFREL; TE and the orbitals
are those of the lowest member, which the engine writes as the run's own output.
