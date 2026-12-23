# Polymer crystals

**Tools > Polymer Crystal** in the Builder makes a polymer crystal from its
repeat unit, or cuts one chain out of it. Use it when a paper gives the cell
and the fractional coordinates, but no structure file.

## Build a crystal

1. Choose a polymer under **Repeat unit**, press **Open...** to read a text
   file or a CIF, or type the repeat unit in the box.
2. Set **Cells a, b, c**: how many cells you want along each cell axis.
3. Press **Build Crystal**. It replaces the structure in the window.
   **Edit > Undo** brings the old one back.

If the box is empty, the structure in the window and its cell are used. This
is the way to cut a chain out of a crystal you have already opened.

## Type a repeat unit

One line for the cell, the symmetry, then one line for each atom:

```
cell 7.40 4.93 2.534 90 90 90
symmetry x,y,z
symmetry -x,-y,1/2+z
C 0.0380 0.0650 1/4
```

- **cell**: a, b, c in Å and alpha, beta, gamma in degrees.
- **symmetry**: one line for each operation of the space group. Give all of
  them, also x,y,z. You can write **spacegroup** and a name instead, such as
  `spacegroup Pnma`. Papers on polymers often use another setting of the axes,
  such as Pnam; then list the operations. Without either, the atoms you type
  are the whole cell.
- Atoms: the element and its fractional x, y and z. Fractions such as 1/4 are
  read. Include the hydrogen atoms.

The example shows the form only. Choose **polyethylene** in the list to see a
complete repeat unit.

## What the report says

- The number of endless chains, and the cell direction they run along. A
  polymer crystal has chains along one direction only. If the report says that
  atoms are bonded in more directions, the chains are too close: check the
  cell.
- The bonds through the cell faces and their lengths in Å. These join a chain
  to itself in the next cell. They are not drawn, so the chains look open at
  the faces. A length far from a normal bond length shows an error in the
  coordinates or in the cell.
- The density in g/cm³. Compare it with the measured one.
- The shortest hydrogen bond, from H to N or O in Å, if there is one.

## Cut out a chain

Set **Repeat units** and press **Cut Out Chain**. You get one chain of that
length without a cell, with a hydrogen atom on each end. Use it for a
calculation on a molecule, to compare with the crystal. The chain is cut at a
single bond between two carbon atoms if there is one, and never in a ring.

## Limits

- The chain is not built from torsion angles: you give the coordinates.
- Do not press **Add H** on the crystal. The chain ends at the cell faces are
  bonded to the next cell, not open.
