# CP2K: the SCF loop

In **Theory Details** the **SCF** box sets how CP2K finds the electronic
ground state. With **Orbital transformation (OT)** checked, which is the
default, CP2K minimises the energy directly and is robust for molecules and
other systems with a band gap. Uncheck it to use diagonalisation with
mixing, which is the choice for metals together with a smearing temperature.
The diagonalisation-only fields are disabled while OT is on:

- **Mixing alpha** (0.4 by default) is the linear mixing fraction CP2K uses
  in Broyden mixing before it has a history to improve on.
- **Broyden history** (8 by default) is the number of previous iterations
  the Broyden mixer keeps, CP2K's `NBROYDEN`.
- **Added MOs** (0 by default) is the number of unoccupied orbitals CP2K
  computes beyond the occupied ones, its `ADDED_MOS` keyword; with 0, ECCE writes 1 when the
  HOMO-LUMO gap is printed, 20 when smearing is on, and nothing otherwise;
  a non-zero value is written with or without
  smearing.

- **Print HOMO-LUMO gap** makes CP2K print the molecular-orbital eigenvalues
  at each SCF step, and ECCE reads the gap of the last step into the
  results. When **Added MOs** is 0 it writes `ADDED_MOS 1` so there is an
  unoccupied orbital to form the gap.

**Outer SCF loop** is available with OT and is on by default. CP2K then runs
several short OT minimisations one after another, up to **Max. outer
cycles** (10 by default), and stops when the SCF Convergence threshold is
met. **Max. SCF Iterations** is then the limit of each inner minimisation,
30 by default for a new calculation; unchecking OT sets it to 100, which
diagonalisation needs, and checking OT again sets it back to 30, unless you
had changed it. This often converges large cells, such
as oxides, where one long OT loop of 100 steps does not. Calculations you
saved earlier keep the iteration limit they were saved with. Uncheck the
outer loop to run a single OT loop with the limit you set.

# CP2K: the spin density

An unrestricted run (**Spin** set to **Unrestricted (UKS)**, or a
multiplicity above 1) shows which atoms carry the unpaired electrons:

- **Mulliken Spin Moments** and **Hirshfeld Spin Moments** give a number per
  atom.
- Check **Spin density (cube file)** under **Spin Polarization** before the
  launch to see the density itself. The finished calculation then has a
  **Cube File** panel with the spin density and the total density of the last
  structure. A restricted run writes no cube file.

The panel draws rectangular cells only. The cube files of other cells are
stored with the results, for use in another program.

## Density of states

**Density of states by element** in Runtype Details (run type Energy) divides
the density of states among the elements, the site labels of the CIF and the
s, p and d shells. Atoms without a label are named by element and number. A
cell with more than 24 different sites is divided by element only. **Empty
orbitals** sets how far the curves extend above the filled levels, and
**Gaussian width** the broadening.

The calculation uses the Gamma point only, so a small cell gives few levels.
The Band Structure panel shows the total and one curve for each element.
**Energy window and export** has the list of the other divisions.

## Change of the charges between two calculations

The panel of the Hirshfeld or Mulliken charges of a periodic cell has the
button **Compare With...**. Choose another calculation of the same framework,
for example the cell without added sodium. Each atom is coloured by its charge
in this calculation minus its charge in the chosen one. Red and blue are the
two signs; the scale above the list gives the largest change. The list has the
change of every atom, the sums by element and site label, and the atoms that
only one of the cells contains. These are grey in the structure.

The cells can have different origins: the common shift is found first and is
stated above the list, with the largest distance between two paired atoms. A
comparison is refused when the axes differ by more than 15 % in length, or
when fewer than two thirds of the atoms have a partner. **Show Values** returns
to the charges.
