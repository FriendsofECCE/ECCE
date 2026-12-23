---
type: pitfall
title: "A basis set for one atom needs its own centre name in the dump, or the whole element gets it"
area: codereg
paths: ["src/dsm/chemistry/TGBSConfig.C", "src/dsm/edsiimpl/DeckWriter.C", "scripts/parsers/atom_basis.py", "rdStandardGBS.py"]
issues: [1105]
---
`TGBSConfig::dump()` strips the digits of a group's tag, so "H" and "H1" both
reached the writers as `H`: by name the last set won for every H, with
exponents every H got both sets added up. No code complained.
`DeckWriter` now passes names of element and position in the atom list
("H3" = atom 3), and `atom_basis.py` places them: NWChem by the geometry tag,
ORCA after the atom's coordinates, Gaussian 16 by centre number. Gaussian adds
up blocks that name one centre, so the element's other atoms are numbered too,
and it needs `NoSymm`: its symmetry ignores the basis.
