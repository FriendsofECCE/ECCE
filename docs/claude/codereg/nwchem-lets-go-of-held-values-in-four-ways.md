---
type: pitfall
title: "NWChem reads zcoord constants and then ignores them: autosym, noautoz, Stepper, a linear molecule"
area: codereg
section: "Input writers"
paths: [scripts/parsers/ai.nwchem, tests/held_values/run_tests.py]
issues: [1514, 306]
---
Asked of NWChem 7.2.3, each time from a structure with another value; it ends with
"Optimization converged" and no warning about the constraint:
- **`autosym`** when the hold breaks the point group (one O-H of C2 HOOH): `ai.nwchem`
  writes `noautosym` whenever anything is held, fixed or restrained.
- **`noautoz`** (Use AutoZ unticked): left out when there is a `zcoord`.
- **`stepper`**: Driver is written instead when there is a `zcoord`. Fixed atoms do hold in Stepper.
- **a linear molecule**: "AUTOZ failed", then Cartesians. Not repaired; the generator says so.
  The same fallback can meet any molecule autoz cannot describe, so the check after the
  run (`HeldValues`) is what finds it.

`tests/held_values/run_tests.py` asks Gaussian 16, ORCA, NWChem and ECCE-QM, whichever is
installed. Loud, so not repaired: Gaussian 16 stops ("FormB failed") when an angle is held
at 180, ECCE-QM when one is brought there from a bent start, ORCA with `UseSym` when the
hold breaks the symmetry, NWChem with a fixed atom beside a zcoord.
