---
type: pitfall
title: "NWChem import stored no basis when the input said `basis` or `basis spherical` instead of `basis \"ao basis\"`"
area: codereg
paths: ["scripts/parsers/NWChem.expt", "tests/parsers/nwchem_basis_forms_test.py"]
issues: [567]
---
In NWChem a basis block without a name is the default "ao basis", and that is
what hand-written decks use (`basis spherical` / `* library 6-31G*`).
`NWChem.expt` only matched the quoted `basis "ao basis"` that ECCE itself
writes, so such an output got an empty `.gbs`; the orbitals and properties
then failed the basis check. A block named otherwise (`"cd basis"`) is still
not read.
