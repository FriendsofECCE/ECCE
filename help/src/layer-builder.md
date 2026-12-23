# Stacking layers: the Layer Builder

The Layer Builder (**Tools > Layer Builder**) turns one layer into a stack
of layers. Use it for graphite, layered oxides, clays and layered hydroxides.
It only draws the structure. It knows nothing about force fields or about
the code that will run the calculation, and it proposes no spacings, shifts
or counts: you give them.

## Before you start

The structure in the Builder, with its cell, is the layer. It needs a cell
(**Tools > Periodic Builder**, then **Create Lattice** or open a periodic
CAR file) and the vectors a and b must lie in the plane of the layer. The
layer can be a unit cell made with **Generate**, or a larger one made with
**Replicate**. A replicated layer is used as it is shown, replication
included.

## The fields

In the Layer Builder panel:

- **Layers**: the number of layers in the new cell.
- **Spacing (Å)**: the distance from one layer to the next, measured along
  the normal of the a-b plane. The new cell has the same a and b, and its
  c has the height **Layers x Spacing** along that normal. If the old c
  was tilted, its sideways part is kept, so the angles of a tilted cell
  stay close to what they were.
- **Shift a** and **Shift b**: how far each layer is displaced sideways
  from the one below it, as fractions of a and b. The shift adds up: layer
  *i* is displaced *i* times the shift. Two layers in AB stacking need the
  shift once; for ABC stacking use three layers.
- **Ion**, **n**, **q**, **min Å** (three rows): an element symbol, how many
  of them go in **each** gap between layers, their charge, and the smallest
  distance each may have to any atom already there. The charge is stored as
  the atom's charge.
- **Water**, **min Å**: how many water molecules go in each gap, and the
  smallest distance from a water oxygen to any atom already there. Each
  water is a whole molecule with an O-H distance of 0.9572 Å and an H-O-H
  angle of 104.52 degrees, in a random orientation.
- **Seed**: ions and water are placed at random. The same seed on the same
  layer gives the same placement; change the seed for another one.

The ion and water counts start at zero, so **Build Layers** with only the
spacing gives a bare stack. The minimum distances start at 3.5 Å for ions
and 2.0 Å for water. These are starting values to change, not
recommendations.

A stack of N layers has N gaps: the gap between the top layer and the
periodic image of the first layer is one of them.

## Build Layers

**Build Layers** replaces the structure with the stack, in the new cell, and
puts every atom inside the cell. Bonds are found again for the whole
structure, so the bonds within each layer are the ones the layer had. If
there is no room for what you asked for (for example 500 waters in a narrow
gap), ECCE says so and leaves the structure as it was; lower the count or
the minimum distance, or increase the spacing.

**Edit > Undo** undoes the whole operation, including the new cell. Build
Layers again with the same fields (including the seed) gives the same
result.

## Examples

- Graphite, Bernal (AB) stacking: draw one graphene layer in a hexagonal
  cell with a = b = 2.464 Å and gamma = 120 degrees, with a c of any
  length. Set **Layers** to 2, **Spacing** to 3.355, **Shift a** to 0.6667
  and **Shift b** to 0.3333. The new c is 6.71 Å.
- A clay with sodium ions and water: use a layer of the mineral, set
  **Layers**, the basal spacing for **Spacing**, the shift for your
  structure, the element and number of ions for each gap, and the number of
  waters for each gap.

## Sites: replace, remove, add, and voids

Doped crystals and ion-exchanged zeolites are made by changing a few sites of
a larger cell. Open **Tools > Periodic Builder**, replicate the cell if you
need more sites, and press **Sites**.

1. Choose the **Action**: replace by an element, remove, add a group (H, F,
   OH, OH2, NH3, CH3), or select.
2. **Sites** takes the site labels of the CIF file (Al1), elements (Al), or
   several of them with a space between.
3. **How many** takes a number, a percentage (25%) or all.
4. **Distance to** is optional. With Ti, from 4 Å, only sites whose nearest Ti
   is at least 4 Å away are used. Neighbours in the next cell count.
5. With **Far apart** on, the chosen sites are as far from each other as
   possible. Off, they are chosen at random. The same **Seed** gives the same
   choice.
6. Press **Apply**. The text below names the changed atoms and the smallest
   distance between them. **Edit > Undo** takes the whole action back.

**Find voids** lists the largest empty spheres of the cell: the radius up to
the van der Waals surfaces of the atoms, the position as fractions of the
cell, the distance to the nearest atom centre and the atoms it touches.
**Fill voids** puts an atom in the largest ones, for example Na in a channel.
Fill one kind of ion at a time and look at the distance between the closest
two before you go on.

The action changes the cell you see: after a 2 x 2 x 2 replication the large
cell is the new cell. A label is kept whole (OW101 and OW102 stay two sites). A replaced
atom gets a new label (Al1 becomes Ga1). Every action that changes the structure
adds a line to its site history, saved with the structure (for example
"Replaced 4 of 16 Al1 by Mg, spread, seed 1") and listed below the answer in the
Sites fold. A copy made with the last geometry of a cell optimisation, and a
workflow step that takes the last geometry, have the cell of the last step too. The program does not balance the charge:
if you replace Si by Al, add H or Na yourself. Relax the structure afterwards.

## Limits

- The three ion rows cover up to three kinds of ion; a fourth kind has to be
  added by hand afterwards.
- Water placement is random and does not relax: it avoids overlaps, nothing
  more. Minimise and equilibrate before using it.
- Atoms are wrapped into the cell with the **Fold** rules of the Periodic
  Builder; bonds are not drawn across the cell faces.
