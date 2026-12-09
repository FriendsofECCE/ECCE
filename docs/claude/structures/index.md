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

- [`.cif` is two formats; which one decides whether residues survive (#1415)](cif-is-two-formats.md)
