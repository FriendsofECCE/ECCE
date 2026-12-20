# Mode composition of vibrations

The **Vibrational Frequencies** panel can tell you what each normal mode is
made of: how much of its motion is a bond stretch, how much an angle bend.
This is how the amide bands are assigned: amide I is mostly the C=O stretch,
amide II mostly the N-H bend together with the C-N stretch.

## The table

Click **Composition...** at the bottom of the panel. The window is a
read-only table for assigning bands and for pasting into a report. Each
vibration has its frequency, its short label (the one in the frequency
table's Mode column) and its largest contributions, in percent, for example
`C2-O3 stretch 80 %`. Every mode's cell lists its three largest
contributions, also when all of them are small, as in a large molecule with
many coordinates; the percentages say how small. The last column fills the
window and grows with it; hold the pointer over a cell to read all of it.
Atoms are numbered as in the structure, starting at 1, so `C2-O3` is the bond
between atoms 2 and 3.

There is nothing to type. The set of coordinates is every bond, the bends at
every atom other than hydrogen, and one torsion about each bond (through the
heaviest neighbour at each end), the same torsions the Mode column uses, so a
torsion is called a torsion in both. The Mode column also uses every bend and
the out-of-plane motions, grouped by equivalence, so its percentages differ.

**Include C-H bends** adds the bends that move a hydrogen on carbon (H-C-X and
H-C-H) to the set. They overlap the stretches and bends around that carbon,
so with them the shares of the other coordinates become smaller; the choice
is remembered.

**Copy table** puts the table on the clipboard, tab-separated (Mode, cm⁻¹,
Mode type, contributions), ready to paste into a spreadsheet or a document.
**Export .csv...** writes the same table to a comma-separated file.

## Colouring the spectrum

Select a bond (two atoms) in the 3-D view and the peaks of the modes that lie
mostly along that bond are drawn thick and in amber in the spectrum; the
stronger the share, the stronger the colour. Modes below 10 % stay as they
were. Select a larger group of atoms, such as a CH3 group, the amide C(=O)NH
or a carboxylate, and the share of every stretch, bend and torsion lying
entirely within those atoms is added up. The key in the spectrum says what is
highlighted. Select fewer than two atoms to clear it. Clicking a peak still
selects the mode.

## What the percentages are

For each mode ECCE finds how its atoms move along each chosen coordinate and
shares the mode's kinetic energy out over the coordinates, taking into account
that coordinates which overlap (the C=O stretch and the neighbouring C-C-N
bend, say) move together. The shares add up to 100 % over the chosen set, so
they change when the set changes (for example with the C-H bends).

This is **not a full potential energy distribution (PED)**. A PED needs a
complete, non-redundant set of coordinates and the force constants of the
calculation, and ECCE uses neither. The percentages show which motions
dominate a mode and are good for naming a band; do not expect them to match a
published PED to the percent, and treat shares of a few percent as noise. A
full PED may follow later.


## Where else a mode is described

- **Spectrum window** (**Open in window...**): under the plot a strip shows the
  selected mode: its number, frequency, irrep, IR intensity and short label,
  and below them its contributions in two columns. Hovering a peak shows the
  mode number and frequency, the short label and the IR intensity and Raman
  activity. Its **Other spectra** group has **Compare...**, **Difference**,
  **Experimental...**, **Remove** and **Export .csv...**; see the
  [Spectrum window](importing-a-calculation.md#spectrum-window) for details.
- **Panel**: the selected mode's line sits in its own bordered box under the
  plot. It wraps; nothing is cut off.
  When the Scale factor is not 1 it also gives the scaled wavenumber, for
  example 1842.8 cm⁻¹ (scaled 921.4).
- **Width and Scale factor** (in the Spectrum window): the factor multiplies every wavenumber in the
  plot. It starts at 1 each time the panel opens and is not remembered; the
  width is. A decimal comma is accepted in both fields, so 0,96 means 0.96.
- **Frequency table**: wavenumbers are shown with one decimal and intensities
  with two. The Mode column can be dragged wider; hover a Mode cell for the
  label and the shares.

## Displacing along a mode

**Displace...** beside **Composition...** makes a new calculation next to
the open one, with the structure moved along the selected mode or along all
imaginary modes. This is the usual way off a saddle point: a structure with
an imaginary frequency is displaced and optimised again.

When an optimisation with frequencies (run type Optimisation + Frequencies)
ends with imaginary modes smaller than 100 cm⁻¹ in magnitude, a line at the
top of the panel says so: the optimisation stopped at a saddle for a soft
motion, such as a methyl torsion. It is a warning only; **Displace...** along
that mode starts a new optimisation off it. A frequency run on its own gets no
such line, since a transition state is expected to have one imaginary mode.

Choose the amplitude (the distance the atom that moves most is displaced)
and the direction: **+**, **-**, or **Both**, which makes two calculations.
Left empty, the amplitude is 0.10 Å, or 0.60 Å for a soft mode (below
200 cm⁻¹; for all imaginary modes, when the softest is). A soft mode, such as
a nearly free methyl rotation, needs the larger push: from 0.10 Å the new
optimisation stays in the flat region and returns to the same saddle point.
If it still does, displace again with a larger amplitude or the other
direction. The stored mode vectors are scaled to that amplitude; for
all imaginary modes each is scaled first, then the sum is rescaled. The copy
has the same code, theory and basis, the run type Geometry optimisation, and
an annotation such as "displaced +0.10 Å along mode 1 (412i cm⁻¹) of
source". Refresh the Organizer to see it.
