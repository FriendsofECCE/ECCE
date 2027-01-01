# Bonds in the Builder

You do not choose a bond order in the Builder. A bond is **covalent** or
**metal-π**, and the only thing you set on an atom is its geometry, that is
how many nubs it has. A trigonal planar carbon has three, a linear carbon
two, a tetrahedral carbon four.

Every covalent bond is drawn as one stick, in every display style, however
the structure was made or read.

## Building

- **Atom** mode adds an atom of the element and geometry shown in the Build
  panel. Its first bond is covalent.
- **Bond** mode joins two atoms you select with a covalent bond. The tool's
  drop-down offers one other kind, **Metal-π**, for a π ligand over a metal
  (see [Organometallic complexes](organometallics.md)).

To build ethene, give two carbons the trigonal planar geometry and bond them;
for ethyne use the linear geometry. Ethane cannot be given a triple bond,
because tetrahedral carbons have no spare valence to put in one.

## What Clean assumes

Force Field Clean needs a bond order to know a bond's natural length, so it
works one out from the atoms alone, by this rule. A nub or hydrogen counts as
a neighbour. Each carbon, nitrogen, oxygen, sulfur and phosphorus atom has
as many spare valences as its usual valence (4, 3, 2, 2, 3) minus its
neighbours, and bonds between atoms with spare valence are raised until none
is left.

| Atoms | Result |
|---|---|
| two trigonal carbons (or C and N) | double bond |
| two linear carbons | triple bond |
| linear C and terminal N | triple bond (nitrile) |
| terminal O or S on a trigonal C | double bond (C=O, C=S) |
| linear C with two terminal O | two double bonds (CO2) |
| six trigonal C or N in a ring | alternating double bonds, drawn and treated as aromatic (1.5) |

A sulfur or phosphorus atom with more neighbours than its usual valence (2,
3) has its expanded valence (6, 5): in SF₆, SF₄ and PF₅ every bond is single,
and in DMSO, a sulfone or a phosphate the spare valence makes S=O or P=O. A
formal charge from SMILES is taken into account (O⁻ has one valence, N⁺ four),
so a carboxylate or sulfate is settled.

Anything the rule cannot settle stays single and the atom is selected after
Clean: a radical, a sulfate written without its charges, and so on. Metals
take no part.

Clean says what it did in the log: for example *Clean treated as multiple
bonds: C1=C2 double (both trigonal). Not resolved, treated as single and
selected: C5.* After the optimisation it also compares each bond with a typical
length for its elements and order, and names those more than 0.15 Å
off. This is a warning only; nothing is blocked.

The orders Clean used can be drawn: **Options > Advanced > Show Bond Orders
Used by Clean**. It is off by default.

## Refine: a quick optimisation

The **Refine** button, next to Clean, optimises the geometry of the whole
structure with a quantum-chemical method: GFN2-xTB, run by ECCE-SE, which
ships with ECCE. Clean is an instant force field that works from the atoms and
their bonds alone; Refine takes a few seconds to a minute and also gets the
bond lengths and angles of the electronic structure right, for example for
metal complexes, charged species and unusual bonding. Use it after Clean, or
instead of it, before a calculation.

The charge is that of the structure: the charge of the open calculation, or,
without one, the charge its atoms brought with them. An ion from the Structure
Library keeps its charge (the charge of [MoO₄]²⁻ is −2) as long as all its
atoms are there, and a SMILES brings the formal charges of its atoms; these
add up, so [MoO₄]²⁻ beside methylammonium from `C[NH3+]` is refined with
charge −1. Delete a part of such an ion and its charge is left out, and the
log says so. Partial charges never count, and a structure with no charge of
its own is refined as neutral. The number of unpaired electrons is that of the
spin multiplicity of the open calculation, otherwise the lowest the electron
count allows (zero or one). The log line of a finished Refine names the charge
it used, for example "Refined with GFN2-xTB (charge −2)."

Refine runs in the background. The Builder stays usable, the button reads **Stop**
while it runs, and its tooltip shows the optimisation step. **Stop** ends it
and changes nothing. A finished Refine is one step: **Edit > Undo** gives
back the old coordinates exactly, and **Edit > Redo** the refined ones. If it
stopped without converging, the log says so, and the structure is still the
best one found.

If you edit the structure while Refine runs, the result is discarded and the
log says so; the atoms were not those that were optimised.

Refine is refused, with the reason in the log, when

- the structure is periodic (use Clean);
- an atom still has an open bond (a nub) or is a dummy: add the hydrogens first;
- an element lies beyond radon: GFN2-xTB has no parameters for it, and the
  message names the elements.

Above 300 atoms Refine asks first, because the optimisation may then take
minutes. The button is disabled, with a tooltip saying so, when no installed
code pack offers a quick optimiser. Refine does not choose the spin state and
does not include a solvent; for those use a calculation.

## Building from SMILES

**Tools > Add from SMILES...** builds a molecule from a SMILES string with
ECCE's own reader; nothing else needs to be installed. It reads the organic
subset and bracket atoms (isotope, charge, hydrogen count, `@`/`@@`), branches,
ring closures (`1`-`9` and `%10`), aromatic atoms (`c`, `n`, `[nH]`, `o`, `s`
and so on), `/` and `\` double-bond marks, and `.` for separate parts such as
`[Na+].[Cl-]`. Quadruple bonds, `@TH`/`@SP` chirality forms and dative bonds
are not read, and an error names the column of the character it stopped at.
The result is a starting structure with ideal bond lengths and angles, rings
and stereochemistry as written (a chiral centre not marked in the SMILES, or a
double bond with no `/` `\`, gets whichever form the build produced); optimise it
before relying on the geometry. Isotope labels are read, but the atoms are
built as the ordinary element.

Formal charges and stereochemistry in the SMILES are kept: the zwitterion
`[NH3+][C@@H](C[S-])C(=O)[O-]` comes with its charges (each charged atom
carries its formal charge, so the structure's charge is their sum, -1 here)
and its chirality at the alpha carbon. The 3-D structure is cleaned, and when
a structure is already open the new molecule is placed beside it, without
overlap, and only the new atoms are cleaned. **Fully extended start** sets
every chain torsion (single bonds outside rings) to 180 degrees first.

**Tools > Replace Group...** replaces a terminal group by a fragment. Select
the bond that joins the group, or the group's first atom, then give the
fragment as SMILES with `[*]` where it attaches, for example `[*]C(=O)O` for
a carboxylic acid. The new group takes the old bond's direction and a length
from the sum of the covalent radii, and is turned about that bond to keep as
far as possible from the rest of the structure. A bond in a ring has no
terminal group and is refused.

Instead of SMILES the fragment can be a structure of the Structure Library:
select it there (Mode > Add Structure shows the library; its search box finds
a structure by name), then press **From the Structure Library...** in the
dialog. The hydrogen of the library structure that is replaced by the bond is
the only one, or the first on a carbon; if there are several you choose one
from a list by atom name. The piece keeps its own geometry, is placed the same
way as a SMILES group, and **Edit > Undo** takes the whole replacement back in
one step.

The fragment can also come from another calculation: press **From Another
Calculation...**. Choose the calculation in the list on the left; its last
geometry is drawn, and dragging turns it. Click the hydrogen that the new bond
replaces, or type its name, such as `H5`. To leave out a larger end group, such
as a methyl group, click its first atom. The atoms left out are drawn dashed,
and the atom that will be joined has a red ring. The rest of the molecule
becomes the new group, with the geometry it has in that calculation.

ECCE warns when the fragment brings a charge, when that calculation has
unpaired electrons, and when the bond that is cut is a double bond. Check the
charge and the spin multiplicity of your calculation then.

## Distorting the bonds to one atom

To start a small distortion, such as a Jahn-Teller elongation or a polaron
around a metal ion, select the centre atom and choose **Edit > Distort
Bonds...**. The dialog lists every atom bonded to it with its present
distance and a field for the change in Å: positive stretches the bond,
negative shrinks it. Each neighbour moves along the bond, and the centre does
not move. Atoms hanging off a neighbour, such as the hydrogens of a water
ligand, move with it, so the ligand keeps its shape.

**All the same** fills every field with one value. **Jahn-Teller** fills the
fields for an atom with six bonds: the pair of trans bonds closest to the
chosen axis (x, y, z, or the longest pair) changes by the value, and the other
four by minus half of it. Press OK to apply. It is one step in **Edit > Undo**.

This only moves atoms to seed a distorted geometry. Run **Clean** or an
optimisation afterwards and the structure will relax towards its own minimum.

## Taking coordinates from another calculation

To put the cluster from one calculation together with the counter-ion from
another, choose **Edit > Take Coordinates From...**. Pick a calculation in
the same folder, and give the atoms to take from it as numbers from 1, such
as `1-12,40`; the field starts with the atoms currently selected. The two
structures must have the same number of atoms in the same element order. If
they do not, nothing changes and the message names the first atom that
differs.

The chosen atoms get the other structure's coordinates and every other atom
keeps its own. If the two were built in different frames, tick **Align
first**: the other structure is fitted onto this one over the atoms that are
not taken, by rotation and translation only (a mirror image is never fitted),
and the RMSD of that fit is shown. At least three atoms must remain outside
the chosen set. It is one step in **Edit > Undo**.

## Hydrogen bonds

**Options > Show Hydrogen Bonds** draws a dashed line from a hydrogen to the
atom it is hydrogen-bonded to, and redraws the lines at every step of a
trajectory or geometry trace. The test is the one `gmx hbond` uses, with sulfur
added: the donor D (the N, O, F or S the hydrogen is bonded to) and the acceptor
A (N, O, F, S, or a chloride or bromide ion with no covalent bond) are at most
3.5 Å apart, and the angle H-D...A is at most 30°. The same test lists the
hydrogen bonds in the **Contacts** panel and in the Poses panel, and
`ecce-contacts` and `ecce-dock-compare` use it with 3.5 Å and 30°. A C-H...O contact is not drawn, because C is
not a donor. In a structure with a unit cell the nearest periodic image of the
acceptor is used; a line to an image is drawn to the acceptor in the cell.

**Options > Hydrogen Bond Settings...** changes the distance and the angle.
The values are remembered by the Builder.

## Bond orders from a calculation

**Bond Orders** (Properties, under Population analysis) lists the Mayer bond order of each
pair of atoms: roughly, how many electron pairs the two atoms share in the
computed wave function. A single bond gives about 1, a double bond about 2, and
a C–C bond in benzene about 1.4. Compare similar bonds computed with the same
method and basis set. A bond order is not a bond energy, it is not measured,
and it changes with the basis set, most of all with diffuse functions. Polar
bonds often come out lower than the number of lines in the Lewis structure,
since the electrons are shared unequally. Pairs below 0.1 are left out. Each
row gives the pair (He1-He2: atoms numbered from 1), the distance in Å with
three decimals and the order with two.

Tick **Show on the bonds in the Viewer** under the table to write each bond
order on its bond. The numbers follow the molecule when you turn it. A number
that would cover an atom or another number is left out until you turn or zoom
in. They belong to the final geometry and are not drawn on any other. Untick
the box or close the panel to remove them.
