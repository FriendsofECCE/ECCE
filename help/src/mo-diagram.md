# The MO diagram

The MO diagram draws the molecular orbitals of a calculation as energy levels
and connects each one to the orbitals of the parts it is built from, so you
can see which orbitals bond, which antibond and which do not take part. Open
it from the **Properties** list, beside the **MOs** panel. It is
experimental: read it as a model of the bonding, and check a surprising level
against the orbital itself.

For a relaxed scan or an IRC the diagram belongs to the last computed point.
For ECCE-QM it follows the point selected in the **Relaxed Scan** or **IRC
Path** panel instead, as do the **MOs** panel and its orbital list. An ORCA
IRC has orbitals at the TS point only; select it to see them.

For an ORCA or Gaussian 16 relaxed scan, these views follow the selected scan point when
its orbitals are available. Select a row in **Relaxed Scan**; the note names
the point used for the orbitals and density. If an older calculation has
only the final orbitals, the views retain the last computed point and say so.
Import the output again if it contains orbitals for every point; otherwise
rerun the scan with ECCE's generated input.

An orbital drawn in 3-D is drawn again for each point you select. If the MOs
surface is hidden, it is drawn when you show it again; during Play, when you stop.

For a MOPAC calculation the diagram shows the levels only, with the symmetry
labels and occupations MOPAC reports; there are no fragment columns, because
orbital composition is not available for semi-empirical results.

Click a level and its orbital is drawn in the 3-D view by the **MOs** panel.
Click an atom or a bond in the 3-D view first to choose the part the diagram
is built around.

## Columns

The molecule is in the middle. Its parts are at the sides. A part is a
fragment: a central atom and its ligands, two halves of the molecule, or a
group of equivalent atoms, depending on the construction the diagram chose;
the line under the diagram names it. Energy runs upwards. Lines join a level
of the molecule to the fragment levels it is made from.

With the calculation as a column of its own, the model is drawn beside your
calculation and the two are matched level by level. Each matched level shows
how close the match is as an overlap between 0 and 1.

## Labels

Each level has two labels, one on each side.

- **On the left**, the label from the construction: how the level is built
  from the parts, for example a bonding combination, written σ, π or δ, with a
  star for an antibonding level.
- **On the right**, the symmetry label of the level in the point group of the
  molecule, for example a₁ or e.

The letters σ, π and δ follow the nodal-plane rule for the bond or axis the
diagram is built around: an orbital with no nodal plane containing the axis is
σ, with one nodal plane is π, with two is δ.

- **\*** after a label marks an antibonding level: the parts overlap with
  opposite signs. The star comes from the overlap population between the parts,
  not from the energy of the level.
- In brackets are the orbitals that contribute most to that overlap. In HF,
  σ(H 1s/F 2p) is the bonding level, and σ\*(H 1s/F 2s+2p) is antibonding with
  both the 2s and the 2p orbital of fluorine.
- **nb** marks a non-bonding level: the parts barely overlap in it, or a bonding
  and an antibonding contribution nearly cancel, as in 4σ and 5σ of CO. The
  shells in brackets are those of the part that holds most of the level, or of
  both parts when it is shared. Click the level to see which two contributions
  cancel.
- A level with no partner on the other side is drawn without a line. That can
  be correct, for example for a level that is bonding but has no antibonding
  partner in the model.
- A fragment level can hold orbitals of two symmetries at the same energy. Its
  label then names both: in SF₆ picked at S, the fluorine combinations eg and
  t₁ᵤ have one energy, and their level is labelled eg + t₁ᵤ, five orbitals.

The energy axis always covers at least 4 eV, so levels that are almost equal in
energy are drawn close together. For two helium atoms 3 Å apart, the σ and σ\*
levels differ by only 0.08 eV. Such levels are still moved apart enough to
read their labels; the energies beside them give the real difference.

### When levels lie close together

The levels stay where they are; only their labels move. A thin grey line joins
each label to its level. In a low panel you can also see:

- Smaller labels, so that each level can keep a line of its own.
- Two or more labels on one line, with a comma between them, as in
  "7a₁g, 5eᵤ". The upper level is named first. In the column of the calculation
  such a line gives the range of the energies.
- **+2** after a label: two more levels belong to this line, and their labels
  did not fit.
- **σ(…)**: the orbitals in the brackets did not fit.

Make the panel higher or wider to see every label.

## Larger molecules: the frontier levels

The correlation diagram, with its fragment columns and lines, is drawn for
molecules of up to six atoms other than hydrogen (benzene still has one), and for
larger molecules with a point group other than C1, Cs, Ci and C2, such as Cr(CO)₆
or SF₆, where symmetry keeps the diagram readable. For a larger molecule with
little or no symmetry it would be a tangle of levels and lines, so the panel draws
the frontier levels instead: from five below the HOMO to five above the LUMO, each
with its energy, occupation and symmetry label, without fragment columns or lines.
Click a level to draw the orbital, as in the full diagram.

Click an atom or a bond in the 3-D view to get the full diagram for that part of
any molecule, whatever its size: pick the metal of a large complex to see its
d orbitals with the ligand orbitals.

## Core orbitals

Tick **Show core orbitals** to draw the core orbitals, which are otherwise left
out. They sit below a break in the energy axis, labelled **core, not to scale**,
each as a non-bonding level named by its shell, for example F 1s, with a line to
the atom it belongs to. An orbital counts as core when it is at least 90 % the
orbitals of one element with the same angular momentum and lies among the
deepest of them. The option is on by default for molecules of up to five atoms
and off for larger ones; your choice is remembered, separately for molecules of
up to five atoms and for larger ones. The frontier levels never include the
core. A one-atom calculation has
its own view and does not offer it.

## Shell names

Orbitals described by their atomic contributions, here in the hover text and
under the diagram and in the **Main atoms** column of the MOs table, are named by
element and shell with the principal quantum number: F 1s, F 2s, F 2p, H 1s.
The number comes from the element: the deepest orbitals made of one element's
functions take its core shells (1s, 2s, 2p, ...) in order, and the others take
the valence shell, the period of the element for s and p. When an element occurs
more than once its atoms are numbered, H(1) 1s and H(2) 1s.

## Lines

A line joins a level of the molecule to a level of a fragment. Its weight shows
the share of that fragment level in the molecule's level: a heavy line is a
large share, a thin line a small one. Shares below ten per cent get no line,
so a level can appear less connected than it is.

## Electrons

Arrows on a level show its electrons. Degenerate levels, which have the same
energy, are drawn as one level with the number of orbitals it holds. When the
calculation gives no symmetry labels, levels within 0.5 mEh of each other are
drawn as one degenerate level. For an open-shell molecule alpha and beta
electrons are drawn separately.

## Under the diagram

The text under the diagram says what was built, how many levels are hidden,
and, only if something is wrong, why: an incomplete pairing, a wrong electron
count, or a fragment level that is poorly covered. **About this diagram...**
explains how the labels and lines were chosen.

For a molecule of two equal atoms (H2, N2, O2, F2) the text also gives the
bond order of the model: half of the bonding minus the antibonding valence
electrons, for example ½(8 − 4) = 2 for O2. For other molecules this count is
not given, because two levels can both be bonding (HF) and the sum would be
too high; **Properties > Population analysis > Bond Orders** has their bond orders.

Clicking a level also writes its description under the diagram. Untick
**Describe clicked level** to hide that text; hovering a level still shows it
as a tip.

## Ligand-field view

For a transition-metal complex, tick **Ligand-field view** to draw the
diagram as the textbook does. An octahedral complex (six ligand atoms around
the metal, levels labelled t2g and eg) opens with the box already ticked;
untick it for the full diagram. Empty levels that sit on the ligands, such as
CO π*, are counted under the diagram instead of drawn. The ligand-heavy partner
of the metal t2g (t2g*) stays, and when a ligand has two σ donor sets (CO 4σ
and 5σ) only the upper one is drawn; the lower one is counted under the diagram
("lower CO σ levels: 6 levels, 12 e").

For an octahedral complex the word beside the title says which case the
calculation shows, from how much of its t2g is on the metal: **σ only** when at
least 85 % is, otherwise **π acceptor** when the ligand partner of t2g is empty
(CO, CN⁻) and **π donor** when it is filled (halides). The text under the
diagram gives the share. In the σ only case a metal d level with less than
10 % on the ligands is marked non-bonding ("t2g nb"), as textbooks draw it,
whatever the sign of its small overlap population; π cases keep the
calculated character ("t2g*"). An arrow in the calculation column, between t2g and
eg*, marks Δo and is labelled with its value ("Δo 3.9 eV"). For a Hartree–Fock
calculation the arrow is labelled only "Δo": Hartree–Fock virtual orbitals lie
far too high and overestimate the gap, and the text under the diagram says so.

"Octahedral" is judged from the metal and its six donor atoms (the core), not
from the whole molecule: the hydrogens of [Co(NH₃)₆]³⁺ leave the whole molecule
with little symmetry, while its CoN₆ core is Oh. The levels are then labelled
in the core's group, and the About text says so ("Symmetry from the CoN6 core:
Oh; the whole molecule is C1, so a level's label describes its part on the
core"). The core counts as Oh when its six M–L distances agree within 0.05 Å
and its angles lie within 3° of 90° and 180°. Two trans bonds longer or shorter
than that give a D4h core, named in the same text ("CuN6 core: D4h, Jahn–Teller
elongated"), and such a complex does not open in the Ligand-field view.

## Saving the diagram

Click a small phase sketch beside a ligand or fragment orbital to see it larger, in the top right corner of the diagram, with the atoms named and the two signs in blue and orange. A three-dimensional ligand set turns slowly about the vertical axis; click the sketch, or rest the pointer on it, to hold it. Press Esc or click anywhere else to close it.

**Export...** saves the model diagram as SVG or PNG for a report or a slide.
Only the model is saved: the "Your calculation" column and the text under the
diagram are left out. In an SVG the text stays text and the colours are those
on screen. A PNG has a white background; you choose its size as one to
four times the window. The dialog opens in the folder you used last. The result, or an error, is written under the diagram.

## A single atom

For a calculation on one atom there is nothing to correlate, so the panel
shows the atom's orbitals filled with electrons, the way aufbau is drawn in a
textbook. The staircase has one column per principal shell n, with s, p and d
subshells stepping to the right inside it; the lowest energy is at the bottom.
The boxes fit the panel, and empty subshells have dashed grey outlines. Arrows show the
electrons: in a partly filled subshell the orbitals take one electron each
before any takes a second (Hund's rule). The lowest empty subshells are drawn
empty. The electron configuration, for example O: 1s² 2s² 2p⁴, is written
above the drawing. The rows are in the right order but not to scale, and a
subshell is placed by the mean energy of its orbitals.

Tick **Energies to scale** to draw the orbital energies to scale on an eV
axis instead. The core levels are below a break in the axis and are not to
scale, with the lowest at the bottom. The s, p and d columns form a centred
group. Energies appear to the right of the levels in grey; degenerate levels
share one value. A value is omitted if it would overlap another label or
level; hovering still shows the energy. In a restricted open-shell
calculation (ROKS or ROHF) the orbitals of a partly filled subshell do not
have the same energy, and this drawing shows the splitting. For an
unrestricted calculation up arrows are the alpha electrons and down arrows the
beta electrons.

Click a box or a level and its orbital is drawn in the 3-D view by the **MOs**
panel, as in the diagram of a molecule.
