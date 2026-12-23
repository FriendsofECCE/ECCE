# Polymer crystals

**Tools > Polymer Crystal** in the Builder makes a polymer crystal from its
repeat unit, or cuts one chain out of it. Use it when a paper gives the cell
and the fractional coordinates, but no structure file. If you know only how the
chain is twisted, start from its torsion angles.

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

## Build from torsions

Use this to make a chain with a shape you choose, such as a zig-zag or a
helix, and to pack it at the density you want.

1. Draw one repeat unit with its hydrogen atoms: ethane for polyethylene,
   propane for polypropylene.
2. Select the two hydrogen atoms where the next units go. You can also leave
   two open ends in the drawing and select nothing.
3. Type the **Torsions** in degrees: one for each bond of the backbone, the
   bond to the next unit last. Start from the end atom with the lower number;
   the report names the backbone atoms in this order. Bonds in a ring
   are not counted. A shorter list is repeated, so **180** makes every torsion
   trans. A list two or three times as long makes two or three units different
   from each other. Write decimals with a point.
4. Type the **Density**, and choose one or two chains in the cell. In
   **Two, antiparallel** the second chain runs the other way.
5. Press **Build From Torsions**.

| Polymer | Draw | Torsions | Chain |
|---|---|---|---|
| polyethylene | ethane | 180 | zig-zag, c = 2.54 Å |
| polypropylene, isotactic | propane | 180 60 or 180 -60 | 3 units in 1 turn |
| PTFE | CH2F2 | 163.5 | 13 units in 6 turns |
| nylon 6,6, extended | one unit, from H-NH to CO-H | 180 | 1 unit, c = 17.4 Å |

A chain in a crystal must repeat along c. The program finds how many units
that takes, and changes the torsions (by up to 5°) and bond angles (by up to
3°) a little to make it exact. The report says how much. If you know the
number of units, type it in **Units along c**; 0 means that it is found. If no
chain closes, nothing is built, and the report says how far one unit turns and
moves the chain.

The two signs of a torsion are not the same when the unit has a side group. If
the report says that the chain runs into itself, try the other sign.

The size of the cell across the chains follows from the density. The program
turns and shifts the chains to avoid short contacts and to make hydrogen
bonds. This is a good start, not a measured packing: optimize the structure
before you use its energy.

To try another density or torsion, change it and press the button again. The
repeat unit you drew is kept.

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
- The shortest hydrogen bond, from H to N or O in Å, if there is one. Then
  each kind of hydrogen bond, with its lengths, its angle, and the cell it goes
  to. "To the next cell" means that it goes through a cell face.

## Cut out a chain

Set **Repeat units** and press **Cut Out Chain**. You get one chain of that
length without a cell, with a hydrogen atom on each end. Use it for a
calculation on a molecule, to compare with the crystal. The chain is cut at a
single bond between two carbon atoms if there is one, and never in a ring.

## Limits

- **Build From Torsions** makes regular chains only, and all of them have the
  same hand. For left and right helices in one cell, use coordinates.
- Do not press **Add H** on the crystal. The chain ends at the cell faces are
  bonded to the next cell, not open.
