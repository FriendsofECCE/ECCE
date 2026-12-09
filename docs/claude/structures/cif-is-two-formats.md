---
type: pitfall
title: "`.cif` is two formats; which one decides whether residues survive (#1415)"
area: structures
paths:
  - src/tdat/chemistry/MmcifIO.C
  - src/tdat/chemistry/CifIO.C
  - src/tdat/chemistry/Fragment.C
  - src/tdat/chemistry/FragUtil.C
  - src/apps/organizer/DockSetupDialog.C
  - tests/cifio/mmcif.C
issues: [1415]
---
# `.cif` is two formats

A small-molecule CIF (`_atom_site_fract_x`, a cell, symmetry operations) and a
PDBx/mmCIF (`_atom_site.Cartn_x`, residues and chains) share the extension and
nothing else. The RCSB's Download button gives the second, and gives only the
second for entries too large for the legacy PDB format. `Fragment::restoreCIF`
therefore picks by content — `MmcifIO::isMmcif` — and never by extension.

An mmCIF is read by writing its `_atom_site` loop out as PDB records and
handing those to `restorePDB`, not by building a Fragment directly. That is
what keeps residues, chains, insertion codes, alternate locations and the
ATOM/HETATM distinction, and the receptor/ligand split, the contacts panel and
the alternate-conformation count all work from exactly those. **Converting
through Open Babel loses it**: `obabel -icif x.cif -opdb` writes every atom as
ATOM, so the ligand, the ions and the waters stop being HETATM and
`DockSplit` finds no ligand at all.

Traps in the conversion itself, each of which cost a round of oracle diffs:

- **A HETATM can be inside a chain.** A modified residue (CSO in 1HVR) or a
  covalently bound inhibitor (PJE in 6LU7) is a HETATM in the middle of the
  polymer. TER goes where `label_seq_id` stops being set, not where ATOM
  stops.
- **TER takes a serial number of its own**, so every atom after it is numbered
  one higher than the atom count.
- `auth_*` is what the published entry shows (`auth_seq_id` 225 where
  `label_seq_id` is 1); `label_*` is the internal numbering. Prefer `auth_*`
  and fall back.
- A quoted CIF value ends at a quote **followed by a blank**, so a nucleic
  acid's `O5'` and `"N1'"` survive.
- A one-letter element starts the atom name in column 14, a two-letter one in
  column 13 — otherwise calcium reads as a C-alpha.
- No CRYST1 is written. A protein's cell must not turn an X-ray structure into
  a periodic crystal.
- **A loop is a stream of values, not a table of lines.** Blank lines, comments
  and a row wrapped over several lines are all legal CIF; reading one line as
  one row loses atoms over any of them without a word.
- **Reading it is not writing it.** ECCE has no mmCIF writer, and the fragment
  has no cell for `CifIO::write` either, so `CifCalculation::canSaveInPlace()`
  is false for one and Save asks for a new name.
- **The reader is only half of it.** `restorePDB` with `selectAlt == " "` keeps
  the blank alternate location and silently drops the rest, so an import path
  that does not ask (`WxPDBPrompt::askIfNeeded`) loses 175 of 1ejg's 637 atoms
  without a word. Every GUI path that reads PDB records has to ask.

## How it is checked

The RCSB publishes most entries in both formats, so the entry's own PDB file is
an independent oracle: `tests/cifio/mmcif.C` converts the mmCIF and compares
every ATOM/HETATM/TER/MODEL record with it, column for column. 1iep (ligand,
ions, waters), 1bna (DNA) and 1ejg (alternate locations) match exactly, as do
4hhb, 1hvr, 6lu7, 1err, 2jef (an NMR ensemble) and 5xjy when checked by hand.
A ribosome (6ek0, 219,596 atoms, no PDB file of its own) converts in two
seconds; its chain ids are longer than one character and are mapped onto free
single characters rather than merged.
