---
type: pitfall
title: "Retired codes are not maintained; dialog generator probes still cover them"
area: codereg
section: "Pitfalls found more than once (check for siblings)"
paths: [".edml", "QuantumESPRESSO.edml", "tests/dialogs/cases.py"]
issues: [868]
---
**Retired codes are not maintained, but generator probes cover their
dialog choices.** `tests/dialogs/cases.py`'s `RETIRED` (Gaussian-03,
Gaussian-09, Gaussian-98, GAMESS-UK) marks unrelated blank dialog defaults
as review findings rather than failures. The mapping check still runs,
including stale `KNOWN_UNMAPPED` detection, so stored calculations retain
coverage. DirDyVTST, Polyrate and Amica were removed with their `.edml`
(#873), and stored calculations of them list read-only in the Organizer.
It is *not* the same as `NOT_IN_MENU`, which only means "absent from
the New Calculation menu" — GROMACS is in that one and
is maintained. **MetaDyn is not retired**: its `.edml` declares
`codeName="NWChem"`, so it is NWChem's plane-wave metadynamics front
end, and it is what `QuantumESPRESSO.edml` was modelled on.
