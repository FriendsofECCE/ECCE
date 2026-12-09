# Vina: docking a ligand into a receptor

**Vina** is the code button for AutoDock Vina 1.2, a docking program. It places
a small molecule (the ligand) in a larger one (the receptor), tries many
positions and orientations, and ranks the poses it finds with an empirical
scoring function. Typical uses are a drug-like molecule in a protein pocket, or
a guest in a host cavity, as a quick first look before a quantum chemical
calculation.

Vina is not part of ECCE. On Debian it is the package `autodock-vina`. On the
**Codes** tab of the machine in **Register Machines**, register **Vina** and
set **Program** to the program, for example `/usr/bin/vina`; **Find** looks for
it. The Vina button in the code bar sits with the semi-empirical codes. The
code icon is a placeholder.

## The score

Vina reports a score for every pose, shown as **Vina score (kcal/mol)**. It is
an estimate of the binding affinity from a fitted function, chosen in
**Theory Details** as **Scoring function:** **vina** (the default) or
**vinardo**, a simpler function with retuned atom terms. vinardo needs Vina
1.2 or later; on an older Vina the job warns in its output and scores with
vina. Scores of the two functions are not comparable with each other. It is
not an energy from
a quantum calculation. A more negative score is a better pose. Scores are
never comparable with the energies of other codes, and ECCE does not offer to
compare them. Only compare Vina scores with other Vina scores from the same
receptor, and treat differences of less than about 1 kcal/mol as noise.

## Setting up a calculation

Build the whole system in the Builder, receptor and ligand together, and start
a **New Docking (Vina)**. There is one run type, **Docking (Vina)**.
**Runtype Details** holds these options. In the Organizer's editor tab they
open in the set-up area beside the editor, like the details of the other
codes; the editor in its own window opens them in a separate window. The
Calculation Editor shows no Charge, Spin Mult., Open Shells or Symmetry for
Vina: Vina does not use the charge, spin or point group of the whole system,
and the ligand's charge is set below.

**Receptor and Ligand.** The receptor and the ligand are told apart by atom
numbers.

- *Ligand molecule* is a list of the molecules of the structure that can be
  the ligand: the residues that are not protein and not water, the most likely
  ligand first, then crystallisation additives, then single atoms and ions.
  Choosing one fills *Other (atom numbers)* with its atoms. A structure with a
  ligand starts with the first entry chosen. The list is not shown for
  a structure without residues.
- *Other (atom numbers)* holds the atoms of the ligand, by their number in the Builder,
  written as a list such as `1-5,9`. Every other atom belongs to the receptor.
  Empty means the smallest of the separate molecules in the system, which is
  the guest in a host-guest pair. When the whole system is one molecule you
  must give the ligand atoms.
- *Ligand charge* is the charge of the ligand. Vina does not use it directly;
  it is kept with the calculation so the split is complete.

**Search Box.** Vina searches for the ligand only inside a box.

- *Centre the box on the ligand* is on by default. The box is then the
  ligand's own extent with the margin added on every side, and never less
  than 16 Å in any direction, so the ligand can move about its starting
  place. The six numbers below it are ignored.
- *Margin around the atoms* is how much room, in Å, is left around the atoms
  the box is built from, 5 Å by default. It is used both by the automatic box
  and by **Docking Box Around Selection** in the Builder.
- *Centre X, Y, Z* are the centre of the box in Å, in the coordinates of the
  structure. Used when the box is not centred on the ligand.
- *Size X, Y, Z* are the lengths of the box in Å. A box much larger than the
  pocket makes the search slower and less reliable; 20 to 25 Å is common for a
  protein pocket.

**Finding the pocket.** **Tools > Find Binding Pockets** lists the pockets of
the protein and places the box around the one you choose; see
[Binding Pockets](binding-pockets.md).

**A box that has not been placed.** A calculation made with New > Docking
(Vina) sets the ligand beside the receptor, so the automatic box around the
ligand is not on a binding site. Verify then reports "the search box has not
been placed" until you use **Tools > Docking Box Around Selection**. It is
information only; Launch stays available.

**The box in the Builder.** With the calculation open in the Builder, select
the atoms the box should cover -- the co-crystallised ligand, or the residues
that line the pocket -- and choose **Tools > Docking Box Around Selection**.
The centre and the size are set from those atoms plus the margin, *Centre the
box on the ligand* is turned off, and the box is drawn in the viewer as a
green wireframe. The box is also drawn for an automatic box, and it follows
the numbers in the Runtype Details dialog as you change them. The Calculation
Editor picks the new box up; save the calculation there to write it into the
input file.

**Search.**

- *Exhaustiveness* is how much effort the search spends. The default is 8.
  Larger values (16 to 32) find the best pose more reliably and take
  proportionally longer. Use a higher value for a large ligand or a flexible
  one.
- *Number of poses* is the most poses Vina keeps, 9 by default.
- *Energy range* is how much worse than the best pose (in kcal/mol) a pose may
  be and still be kept, 3.0 by default.
- *Random seed* fixes the search so a run can be repeated. 0, the default,
  takes a different seed every time.

**Preparation.**

- *Amide bonds of the ligand may rotate* is off by default. An amide C-N bond
  is nearly a double bond and normally stays fixed.

## Results

The poses are stored with the calculation. They appear in the **Poses** panel
of the Builder, one row per pose with a picture of it and its Vina score, best
first, and in the Geometry Trace. There is no population column: a Boltzmann
weight of an empirical score would not mean anything.

### RMSD to the input and contacts

Two columns follow the score.

**RMSD to input (A)** is the heavy-atom RMSD of the pose's ligand against the
structure the calculation started from. It is measured in place in the
receptor's frame, with no fitting, because a best fit would make a pose that is
flipped end for end, or sits in another subsite, look close to the crystal
ligand. Atoms are compared in the order they were docked and there is no
symmetry correction, so a symmetric ring flip reads higher than it is. (The
column of the RMSD table below the poses is a different number: it is a best
fit between selected poses and is headed **RMSD to selected (A)**.)

The number means something only when the ligand started at the site. If the
input ligand is not inside the search box, or the box holds fewer than 10
receptor atoms, every row shows a dash instead, and the reason is shown as a
tooltip on the cell and in the line under the table, for example "the ligand's
input position is not in the search box". A ligand drawn in the Builder is the
usual case. The exported .csv carries both `rmsd_to_input_angstrom` and
`rmsd_to_input_status`.

**Contacts** lists the receptor residues with a ligand heavy atom within
4.5 A, the ones with most contacts first, at most 14, with the chain letter when
the structure has more than one chain. Waters, ions and additives are left out.
An asterisk marks a residue that makes a hydrogen bond to the ligand, with the
same distance and angle as Tools > Hydrogen Bonds. If the structure has no
hydrogens the angle cannot be tested, nothing is marked and the line under the
table says "hydrogens not present - contacts only". When residues are left out
it says how many, for example "labelled=14 of 19 contacting".

### Pose pictures and retained poses

Each Structure thumbnail shows only the ligand pose as balls and sticks,
framed to the ligand, including when Pocket view is off. Pictures are cached
and rendered in small batches.

The line above the table reads, for example, **1 pose within 3 kcal/mol of the
best (Vina keeps at most 9)**. The energy range and maximum come from the saved
input deck, with settings as a fallback. Fewer rows than requested can be
expected: Vina retains only poses within that score range.

Click a row to show that pose. With **Pocket view** ticked, which it is by
default, the viewer shows the pose's ligand as balls and sticks and only the
receptor residues that have an atom within 6 Å of it as sticks; the rest of
the receptor is hidden, so the pose in its pocket is visible instead of being
buried in the protein. Untick it to get the whole receptor back. Hydrogen
bonds between the pose and the pocket are drawn by **Options > Show Hydrogen
Bonds**, as for any structure. Select several rows with Ctrl or Shift to
superpose poses and read their RMSD. Each pose is the whole system: the receptor stays where it
was and the ligand is moved to the pose. The atom order is the one of the
calculation. The Progress box shows the grid and the search, and the best
score when the run ends.

Hydrogens on carbon that Vina merges into their carbon (see below) are put
back in the stored poses from the ligand's own geometry. Their positions are
approximate and were not part of the scoring.

## How the molecules are prepared

Vina reads its molecules in the PDBQT format, which ECCE writes for you from
the structure. The preparation follows what AutoDock expects.

- Only polar hydrogens, those on N, O and S, are kept. Hydrogens on carbon are
  merged into their carbon, and their charge goes with it.
- Every atom gets an AutoDock atom type: aromatic and aliphatic carbon,
  hydrogen-bond donor and acceptor nitrogen and oxygen, and so on.
- Partial charges are Gasteiger charges.
- The receptor is rigid.
- The ligand is flexible. A bond can rotate when it is a single bond, outside
  a ring, and neither end is a terminal atom once the merged hydrogens are
  gone. Amide bonds are treated as rigid unless you tick the option above.
- Bonds are taken from the structure; when it holds none they are perceived
  from the geometry.

## Docking set-up: a protein and a molecule of your own

Select a folder and choose **New > Docking (Vina)**. The *Docking set-up* dialog has two
pickers, **Receptor** and **Ligand**, both listing the structures in the project with their
thumbnails. The receptor is preset to the selected structure when it looks like a protein;
the ligand has no preset. **Open File...** beside either picker reads a
structure file and stores it in the project first; a path cannot be typed.

A file downloaded from the RCSB works in either of the two formats its
Download button offers, PDB and PDBx/mmCIF, and mmCIF is the only one for
entries too large for the legacy PDB format. A file that holds the protein
and its ligand together is offered as a receptor/ligand pair; see
[Importing a structure](importing-a-structure.md) for the formats ECCE reads.

The line below the pickers reads, for example, `Receptor 1IEP (4,538 atoms, 2 chains) -
Ligand benzoate (14 atoms, net charge -1)`. The net charge is the one the preparation will
use; when it cannot be decided from the ligand's bonding, the line says so and why.

**Create** makes a docking calculation holding both structures, with the ligand moved clear
of the receptor and recorded as the ligand, and opens the Builder. Place the search box
before launching (Tools > Docking Box Around Selection).
