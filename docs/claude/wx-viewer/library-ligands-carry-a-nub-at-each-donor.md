---
type: map
title: "Structure Library ligands: a Nub atom bonded to each donor atom, pointing at the metal site"
area: wx-viewer
paths: ["data/client/StructureLibrary/Inorganic/Ligands", "src/viz/sgcommands/SGFragment.C", "src/apps/builder/StructLib.C", "src/tdat/chemistry/Fragment.C", "src/tdat/chemistry/MetalPi.C", "src/tdat/ffield/PBonds.C", "tests/structlib/pi_ligand_check.py"]
issues: [327]
---
A library fragment attaches through its `Nub` pseudo-atoms (symbol `Nub`, one
bond to the parent atom, as in `Biomolecules/Amino_acids/Interior`). In Add Structure mode
the Builder fuses the fragment's selected nub (the only nub, if there is just
one: `StructLib::getSelectedAtom`) to the nub selected in the molecule, and
`SGFragment::bondingAtoms` bonds the two parents; a metal added with a shape
(octahedral, ...) has the nubs to receive it. The nub's distance from its
parent is reset by `fixAllNubs`, only its direction matters.

`Ligands/*.mvm` put one nub on each donor atom. A monodentate ligand's nub
points along the lone pair (away from the donor's neighbours); a chelate's
nubs both point at the metal position on the ligand's symmetry axis (2.0 A
from the donors), so after attaching through one donor the other is closed
with Bond on the two nubs. Cyclopentadienyl, a π ligand, has no nubs: it is bonded with the Metal
order, and a nub left on an unbonded ring carbon (η3) made Clean bend its H. Geometries are MOPAC PM7 (anions with the
charge; `charge:` is not read by the .mvm reader, so the charge is only in the
comment line); 2,2'-bipyridine is the rigidly rotated cis conformer.

The later π ligands (Cp*, indenyl, C6Me6, p-cymene, C7H7+, COT2-, COD, NBD, dba,
alkynes) are GFN1-xTB: GFN2 gives C=C 1.325 A in COD and NBD, and as a free
dianion a COT2- with alternating bonds. COD is stored as the tub, which is not
its free minimum: only there do the two C=C share the plane a metal needs.

`metalPiLength` (`tdat/MetalPi.H`) is the one table of metal-carbon lengths, for
`Fragment::bondPiLigand` and for the stretch term of Clean (`PBonds`); UFF's own
half-order bond put Fe-arene at 1.69 A just after it was attached at 1.50. It is a
length (iron: 2.05 A, six- and seven-rings 2.08, C=C 2.11; others by the Cordero
radius in `ElementData`), not a constant distance to
the centre: that put Ru-arene at 1.84 instead of 1.70 A. `TPerTab::covalentRadius`
holds bond-guessing radii; do not take distances of heavy metals from it.
