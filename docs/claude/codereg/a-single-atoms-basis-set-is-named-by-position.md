---
type: pitfall
title: "A basis set for one atom needs its own centre name in the dump, or the whole element gets it"
area: codereg
paths: ["src/dsm/chemistry/TGBSConfig.C", "src/dsm/edsiimpl/DeckWriter.C", "scripts/parsers/atom_basis.py", "rdStandardGBS.py"]
issues: [1105, 1490]
---
`TGBSConfig::dump()` strips the digits of a group's tag, so "H" and "H1" both
reached the writers as `H`: by name the last set won for every H, with
exponents every H got both sets added up. No code complained.
`DeckWriter` now passes names of element and position in the atom list
("H3" = atom 3), and `atom_basis.py` places them: NWChem by the geometry tag,
ORCA after the atom's coordinates, Gaussian 16 by centre number. Gaussian adds
up blocks that name one centre, so the element's other atoms are numbered too,
and it needs `NoSymm`: its symmetry ignores the basis.

Core potentials are placed by element, not by tag (#1490). NWChem 7.2.3 gives
the ECP of `Br`, or of `Br2` alone, to every Br without an entry of its own;
`nelec 0` ends it. So a mix is refused; two different ECPs in one element
work. ORCA needs `DelECP` after the atom without one. Gaussian 16 is right
once the centres are numbered. Check by the electron count.
