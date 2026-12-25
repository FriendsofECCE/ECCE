---
type: index
title: "Structure file formats"
area: structures
---
# Structure file formats

Readers and writers for the files a structure comes from or goes to:
`src/tdat/chemistry` (`CifIO`, `MmcifIO`, `DockFragmentIO`, `Fragment::restore*`,
`FragUtil::load`) and the dialogs that call them. Read what applies before
changing a reader: the formats look interchangeable and are not.

## Entries

- [A picker that needs a name and a thumbnail writes to the project before the user agrees to anything (#1416)](opening-a-file-writes-to-the-project.md)
- [`.cif` is two formats; which one decides whether residues survive (#1415)](cif-is-two-formats.md)
- [0.33333 in a CIF hides symmetry from plane-wave programs (#1525)](rounded-fractions-hide-symmetry-1525.md)
- [The COD drops connections and has no row limit; the PDB answers "nothing" with 204 (#959)](fetching-from-pdb-and-cod-959.md)
