---
type: pitfall
title: "QE: species labels are not elements (Fe1, Fe2), and the moment per site is not a Mulliken population (#181)"
area: codereg
section: "Pitfalls found more than once (check for siblings)"
paths: ["scripts/parsers/ai.qe", "scripts/parsers/qe.sitemag", "scripts/parsers/qe.desc", "scripts/codereg/qetheory.dlg", "data/client/config/properties", "data/client/config/PropertyPanelDescriptor.xml", "src/tdat/reaction/EnergySums.C"]
issues: [181, 592, 616]
---
pw.x takes `starting_magnetization` per species label. `ai.qe` therefore keeps
two lists: `self.species` (elements: pseudopotentials, cutoffs, valence) and
`self.kinds` (label, element, start: `ntyp`, `ATOMIC_SPECIES`, positions,
`Hubbard_U(i)`, the `HUBBARD` card). A new card indexed by species must use
`self.kinds`; with no magnetization rows the two are the same.

`qe.sitemag` writes the "Magnetic moment per site" table as `SPHERESPIN`, a
key of its own: `SPINMOM` is the Mulliken spin population. The values are
integrals in atomic spheres and do not add up to the total magnetization.
The table is printed at the end of every SCF cycle; the last one stands.
Row format `atom:    1    charge: .. magn: ..` checked on pw.x 6.7. The
form with `(R=..)` and `magn=` of pw.x 7 is accepted but not checked on
an output. Noncollinear runs print another table, which is not read.

The voltage in the Energy Calculator (`cellVoltage`) uses the E row only, and
is absent when the sides are not balanced.
