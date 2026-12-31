# Contacts: first shells and hydrogen bonds

The **Contacts** panel (Properties, group Geometry) lists the first coordination shell of every metal ion and the hydrogen bonds of the structure shown. It needs coordinates only, and is therefore available before a calculation has results.

**Show** selects the content of the table:

- **Metal ions and hydrogen bonds**, **Metal ions** or **Hydrogen bonds** for the whole structure;
- **Selected atom** for the contacts of one atom. Select the atom in the structure; the table lists its coordination contacts, its hydrogen bonds and its covalent neighbors, nearest first.

| Column | Content |
|---|---|
| Centre | the metal ion, or the donor atom D of a hydrogen bond |
| Partner | the donor atom of the ligand, or the acceptor atom A of a hydrogen bond |
| Distance (Å; H-bond D···A) | centre to partner; for a hydrogen bond, donor to acceptor (D···A) |
| Kind | coordination, hydrogen bond or covalent bond |
| Angle (°) | the angle H-D···A of a hydrogen bond: between the bond D-H and the line D···A |
| Hydrogen, H···A (Å) | the hydrogen atom of a hydrogen bond, and its distance to the acceptor |
| Molecule of partner, Denticity | the formula of the molecule the partner belongs to, and the number of its atoms bound to the metal ion |

Atoms are numbered as in the structure, from 1. Select a row to mark its two atoms and draw the distance of the Distance column in the structure. The table follows the frame shown when a geometry trace, a trajectory or an ensemble is stepped or played, and the marked distance follows with it.

The line under the table gives the coordination pattern, for example `Na: 4×O(H2O), 1×O2(ClO4, bidentate)`: four water molecules bound through one oxygen atom each, and one perchlorate ion bound through two.

**Copy** places the table on the clipboard, and **Export .csv** saves it. Both contain all columns, with the units in the header.

## Criteria

- **Coordination**: the distance between a metal atom and N, O, F, P, S, Cl, Se, Br or I is at most the sum of the covalent radii (Cordero et al., 2008) plus 0.5 Å.
- **Hydrogen bond**: the test of **Options > Show Hydrogen Bonds**, so the table lists the bonds the structure shows. The donor D is the N, O, F or S the hydrogen is bonded to; the acceptor A is N, O, F or S, or a chloride or bromide ion with no covalent bond; the distance D···A is at most 3.5 Å and the angle H-D···A at most 30°. **Options > Hydrogen Bond Settings...** changes both limits for the drawing and the table together. Hidden atoms take no part.
- **Covalent bond**: the distance is at most the sum of the covalent radii plus 0.4 Å.

These criteria are geometric. A contact close to a limit can appear in one frame and be absent in the next. In a structure with a unit cell, a hydrogen bond across a face of the cell is listed with the distance to the nearest image of the acceptor; the distance drawn when its row is selected is the one between the two atoms in the cell. Coordination across a face is not listed.

The command `ecce-contacts` applies the same criteria to a structure file, with 3.5 Å and 30° unless `--hbond-distance` and `--hbond-angle` give others; `ecce-contacts --hbonds FILE.xyz` lists both kinds of contact. A file carries no bonds and no cell: each hydrogen belongs to the nearest heavy atom within covalent range, and no bond across a periodic face is found.
