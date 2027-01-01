---
type: map
title: "The Structure Library is data/client/StructureLibrary: each top-level directory is a Libraries drop-down entry"
area: wx-viewer
paths: ["data/client/StructureLibrary", "src/apps/builder/StructLib.C", "src/apps/builder/BuilderScript.C", "tests/structlib/diatomics.C", "tests/structlib/library_check.py", "tests/structlib/stereo_check.py", "tests/structlib/assign_orders.py", "tests/qm/diatomic_order_test.py"]
issues: [327]
---
A library is a directory of `.mvm` files (`#` starts a comment); the top-level
directories fill the Libraries drop-down, sub-directories are folders in the
list. The reader keeps atoms, bonds and the top-level `charge:` (the ion's total
charge; its atoms carry it as a charge piece, which Refine counts, #1616). There is
no spin multiplicity, so a triplet (O2) is set in the Calculation Editor.
Files with no bonds (`num_bonds: 0`) are fine. Lay a diatomic along x: the
preview looks down z and shows one atom if the bond is along z.
`Teaching/Diatomics` holds the first-year-lab molecules at experimental r_e;
`structlib_diatomics` checks the stored distances and `qm_diatomic_order` the
ECCE-QM valence orbital order at them. Headless: `ECCE_BUILDER_SCRIPT` command
`library Teaching/Diatomics CO`.

Bond orders come from the file, never from the geometry: a file without them
gives single bonds only.
`assign_orders.py -w` sets them (exact search, not ring-first: that leaves the
O of quinones open). `library_check.py` (ctest `structlib_all`) wants every
valence explained; an ion goes into its `CHARGED` list, and a named molecule
into `FORMULA`: a missing CH2 leaves all valences satisfied, and twelve such
wrong molecules were found only by the formula. The reader has no formal
charges, so a nitro group is N(=O)-O with N of valence 4. The element column
may read `P-` or `N+`; other programs do not know these. Stereocentres are the
business of `stereo_check.py` (ctest `structlib_stereo`, needs `obabel`): the
InChI of a named molecule against `stereo_expected.tsv`, a sign rule for the
C-alpha and ribose centres. A new or renamed molecule needs a line there. It
also finds a wrong regioisomer, which formula and valences do not.

The search field reads all files once, at the first search, for the formulas;
only the libraries are indexed, not the home and root folders of the drop-down.
