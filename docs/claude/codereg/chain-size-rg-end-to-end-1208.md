---
type: pitfall
title: "Chain size (Rg, end-to-end): one mdanalysis --chains for every code; without bonds a chain is followed atom to atom, and a chain without mass is refused (#1208)"
area: codereg
paths: ["src/util/mdanalysis/MdWhole.C", "include/util/MdWhole.H", "src/apps/mdanalysis/mdanalysis.C", "scripts/ecce_gmxanalysis.py", "scripts/parsers/eccemd.mdsystem", "scripts/parsers/lammps.mdsystem", "src/apps/builder/GmxAnalysisPanel.C", "tests/mdanalysis/chains_test.py"]
issues: [1208, 1484]
---
- `ecce-gmxanalysis chains --group SEL` (`chain_sizes`) is shared: GROMACS writes
  `whole.txt` with the bonds of ecce_pp.top; `EcceMd.do_chains` (ECCE-MD, and LAMMPS
  through `Described`) writes it without bonds, as their descriptions list none.
- `chainSizes`: a molecule whose chosen atoms touch no bond is followed from each
  chosen atom to the next by the nearest image. Right for a bead chain or a backbone
  in order along it; wrong if consecutive atoms of the group are more than half a box
  apart (a group skipping most of a long chain in a small box).
- End-to-end is first to last chosen atom *in atom order*, not along the bonds: for a
  branched molecule choose a group whose first and last atoms are the ends
  (`atom:CA` for a peptide).
- Masses come from the topology; a topology without them (the trimmed
  `tests/martini/data/dppc-32.top`) gives "a chain of the group has no mass" — the
  test adds Martini 3 masses.
- `gyrate` stays GROMACS-only and gives the Rg of the whole group, not per chain.
