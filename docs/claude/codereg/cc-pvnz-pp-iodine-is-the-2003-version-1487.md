---
type: pitfall
title: "cc-pVnZ-PP for iodine is the 2003 version; NWChem's library, ORCA and the BSE have that of 2006"
area: codereg
paths: ["data/admin/basissets/STUTTGART-MCDHF-RSC.POT", "data/admin/basissets/CC-PV*Z-PP.BAS", "data/admin/basissets/AUG-CC-PV*Z-PP*.BAS", "scripts/parsers/wrNWChemGBS.py"]
issues: [1487]
---
Two potentials ECP28MDF for iodine are published, each with its own
cc-pVnZ-PP orbitals:

| | Reference | s channel starts | DZ s exponent | HF, HI (1.609 Å), cc-pVDZ-PP |
|---|---|---|---|---|
| ours, and def2-ECP | Peterson et al., J. Chem. Phys. 119, 11113 (2003) | 40.015835 | 14.5856 | -297.2317 hartree |
| BSE, NWChem 7.2.3, ORCA 6.1.1 | Peterson et al., J. Phys. Chem. A 110, 13877 (2006) | 40.033376 | 14.4058 | -295.2344 hartree |

Ours is a consistent pair, not a fault: HI has re = 1.6024 Å and 1.6049 Å.
The total energies differ by 2 hartree and must never be mixed.
Replacing only the potential gives a third energy (-295.1342 hartree).

They can be mixed today: an NWChem deck that names the set gets NWChem's 2006
version, one with exponents (Use Exponents, and always aug-cc-pV5Z-PP, see
`explicit` in `wrNWChemGBS.py`) the 2003 one. ORCA's deck carries ours.
The cure would be the 2006 iodine from the BSE in the .POT and in the eight
orbital files, aggregates rebuilt. The def2 files keep the 2003 potential,
which is the one def2 was made with.
