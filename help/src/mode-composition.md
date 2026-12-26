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

There is nothing to type. Without a stored Hessian the set of
coordinates is every bond, the bends at every atom other than hydrogen, and
one torsion about each bond (through the heaviest neighbour at each end).

**Include C-H bends** (only for the older measure, without a Hessian) adds the bends that move a hydrogen on carbon (H-C-X and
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

When the calculation has its Hessian (the force constants of the frequency
run), the numbers are a **potential energy distribution (PED)**. ECCE builds a
complete set of internal coordinates for the molecule (stretches, bends,
torsions, out-of-plane motions and ring deformations, as many as there are
vibrations) and gives each coordinate its **diagonal share**: the part of the
mode's potential energy that lies in that coordinate on its own. Rows of the
same kind, such as the six C-H stretches of a ring, are added up and written
`C-H stretch (x6)`.

The shares are **not scaled to 100 %**. What is left over is the **cross
terms**: the energy that two coordinates share when they move together. It is
shown in the **Cross terms %** column and in the Mode column's tooltip when it
is above 10 %. It can be negative, and the shares can add up to more than
100 %. The out-of-plane modes of an aromatic ring are the usual case: a mode
of benzene near 780 cm⁻¹ has about 200 % in the ring torsion and about -140 %
in cross terms. That is the definition of the PED, not an error. A share can
also be negative for an imaginary mode.

Example, N-methylacetamide (PBE0): amide I, near 1850 cm⁻¹, is 90 % C=O
stretch. Amide II, 1514 cm⁻¹, is 26 % C-N stretch and 19 % N-H bend, together
with 28 % and 14 % in methyl bends: the N-H bend is spread over four modes, so
"amide II is mostly N-H bend" is not what the numbers say for the ordinary
molecule. With CD3 groups instead of CH3 the methyl bends move away and amide
II is 41 % C-N stretch and 38 % N-H bend.

The frequency table lists the vibrations. Tick **Show translations and
rotations** under it to see also the rows near 0 cm⁻¹, in which the whole
molecule moves or turns.

The **Mode column** of the frequency table uses the same numbers: its two
largest contributions in full, all the rest in the tooltip. The amber
highlight in the spectrum uses them as well: the share of a mode in the
coordinates that lie entirely within the selected atoms.

The first sentence of the window says which measure it shows and why.
Without a stored Hessian, or when the structure has no complete set (more than
four bonds at an atom, as in metal complexes, cages, several separate
molecules, a straight ring) or the frequencies do not belong to this Hessian,
the window gives the older measure: the share of each mode's kinetic energy
along bond stretches, bends and torsions, normalised to 100 % over that set,
and says in one sentence why. That measure is a good guide for naming a band
but is not a PED. For a molecule of more than about 40 atoms the PED takes a
few seconds; until it is ready the older measure is shown and the window
updates by itself.

A calculation made before ECCE stored the Hessian has none until its output is
read again (import it again or rerun it).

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
an imaginary frequency is displaced and optimised again. The new calculation is
an optimisation with frequencies where the code has one, so that it shows
whether the imaginary mode has gone. Displaced off a transition state, along its
imaginary mode, it looks for a minimum (**Find:** in **Runtype Details...**).
If the structure has several imaginary modes and you choose one of them, it
goes on looking for a transition state.

When an optimisation with frequencies (run type **GeoVib**)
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
has the same code, theory and basis, the run type Geometry, and
an annotation such as "displaced +0.10 Å along mode 1 (412i cm⁻¹) of
source". Refresh the Organizer to see it.
