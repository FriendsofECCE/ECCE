# Contacts: first shells and hydrogen bonds

The **Contacts** panel (Properties, group Geometry) lists the first coordination shell of every metal ion and the hydrogen bonds of the structure shown. It needs coordinates only, and is therefore available before a calculation has results.

**Show** selects the content of the table:

- **Metal ions and hydrogen bonds**, **Metal ions** or **Hydrogen bonds** for the whole structure;
- **Selected atom** for the contacts of one atom. Select the atom in the structure; the table lists its coordination contacts, its hydrogen bonds and its covalent neighbors, nearest first.

| Column | Content |
|---|---|
| Centre | the metal ion, or the donor atom D of a hydrogen bond |
| Partner | the donor atom of the ligand, or the acceptor atom A of a hydrogen bond |
| Distance (Å) | centre to partner; for a hydrogen bond, H···A |
| Kind | coordination, hydrogen bond or covalent bond |
| Angle (°) | the angle D-H···A of a hydrogen bond |
| Hydrogen, D···A (Å) | the hydrogen atom of a hydrogen bond, and the distance between its donor and acceptor |
| Molecule of partner, Denticity | the formula of the molecule the partner belongs to, and the number of its atoms bound to the metal ion |

Atoms are numbered as in the structure, from 1. Select a row to mark its two atoms and draw the distance in the structure. The table follows the frame shown when a geometry trace, a trajectory or an ensemble is stepped or played, and the marked distance follows with it.

The line under the table gives the coordination pattern, for example `Na: 4×O(H2O), 1×O2(ClO4, bidentate)`: four water molecules bound through one oxygen atom each, and one perchlorate ion bound through two.

**Copy** places the table on the clipboard, and **Export .csv** saves it. Both contain all columns, with the units in the header.

## Criteria

- **Coordination**: the distance between a metal atom and N, O, F, P, S, Cl, Se, Br or I is at most the sum of the covalent radii (Cordero et al., 2008) plus 0.5 Å.
- **Hydrogen bond**: the hydrogen atom is bound to N, O, F or S; the distance H···A to N, O, F, S, Cl or Br is at most 2.01 Å; the angle D-H···A is at least 120°.
- **Covalent bond**: the distance is at most the sum of the covalent radii plus 0.4 Å.

These criteria are geometric. A contact close to a limit can appear in one frame and be absent in the next. Contacts across the faces of a periodic cell are not listed.

The command `ecce-contacts` applies the same criteria to a structure file; `ecce-contacts --hbonds FILE.xyz` lists both kinds of contact.
