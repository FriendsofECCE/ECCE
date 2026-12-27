# Choosing Quantum ESPRESSO settings

This page is for readers who know molecular codes with localised basis sets,
such as ORCA or NWChem, and want to know how to choose the settings of a
plane-wave calculation. [Your first Quantum ESPRESSO
calculation](qe-first-calculation.md) shows where the settings are; this page
says what values to give them.

## What is different

| With a localised basis set | With plane waves |
| --- | --- |
| You choose a basis set by name. | You choose one number, the **Wavefunction Cutoff:**, and raise it until the result stops changing. |
| Empty space costs nothing. | Empty space costs as much as space with atoms in it: the cell is filled with plane waves. |
| All electrons are treated. | A pseudopotential replaces the core electrons. Only the valence electrons are treated. |
| The molecule is alone. | The structure repeats in all three directions. A molecule is a crystal with a lot of vacuum. |
| | A crystal also needs a grid of **k-points**. |

Two things follow:

- Absolute energies mean nothing outside the calculation. The −45.68 Hartree
  of eight silicon atoms is the energy of the valence electrons with these
  pseudopotentials. Compare only energies computed with the same
  pseudopotentials, the same cutoff and, for crystals, comparable k-point
  grids.
- Every number on this page is a starting value. You check it by changing it
  and watching the result, one setting at a time.

## How to check a setting

Run the same calculation twice, once with the setting increased, and compare
the quantity you care about (an energy difference, a bond length, a lattice
constant). If it changes by less than you need, the smaller value is good
enough. A common target is 1 meV per atom for energies, which is 0.07 mRy or
0.04 mHartree.

Check energy differences, not total energies. A total energy can still be
moving while the difference you want has settled.

## Wavefunction cutoff

- Leave **Recommended for these elements** ticked. ECCE then takes the highest
  of the cutoffs recommended for the elements in the structure. For the pseudopotentials of the SSSP library
  (version 1.3, efficiency) these are the values tested by its authors: 30 Ry
  for silicon, 60 Ry for hydrogen, 90 Ry for iron and copper, for example. For
  any other pseudopotential file ECCE takes the value written in the file.
- When the number in the field is not the recommended one, a line in grey gives
  the recommendation, for example `Recommended: 60 Ry (H)`, and where it comes
  from. With the box ticked ECCE uses that value; a number you typed is never
  changed.
- If a file suggests no cutoff, ECCE uses at least 30 Ry and says that this is
  a guess. Look the value up, or compare with a higher cutoff.
- To use a cutoff of your own, untick the box and type it. A calculation made
  before ECCE had this box keeps the cutoff stored in it.
- Leave **Charge Density Cutoff:** unticked. ECCE then writes 8 times the
  wavefunction cutoff for ultrasoft and PAW pseudopotentials and 4 times for
  norm-conserving ones, which is the usual choice.
- To check: raise the cutoff by about a quarter and compare.
- A cell optimisation (**Optimize cell** in **Runtype Details...**) needs a
  higher cutoff than a single energy, about 30 % more. Too low a cutoff makes
  the stress wrong and the cell too small.
- With **Optimize cell** ticked, **Pressure Convergence:** says how small the
  pressure that is left must be before the run stops, in kbar. The default is
  0.5. Use a smaller value for exact cell sizes; the run then takes more steps.

## k-points

The k-points sample the electrons across the repeating crystal. A larger cell
needs fewer k-points in that direction, because the cell itself already
covers more of the crystal.

- **Molecule in a box:** choose `Gamma point only`. The molecule does not
  repeat in any meaningful way, and the Gamma point is the fastest choice.
- **Crystal:** leave `Automatic (from the cell)`. ECCE makes each grid number
  times the distance between the lattice planes at least 20 Å for an insulator
  or semiconductor, and at least 36 Å for a metal. When the grid in the
  fields is another one, a line in grey gives the recommended grid. After a
  change of the cell it is worked out again when the calculation is saved. In a rectangular cell the distance between the planes is the cell
  length; in a skewed cell it is shorter:

  | Distance between planes | Insulator (20 Å) | Metal (36 Å) |
  | --- | --- | --- |
  | 3.14 Å (silicon, 2 atoms) | 7 | 12 |
  | 5.43 Å (silicon, 8 atoms) | 4 | 7 |
  | 10 Å | 2 | 4 |
  | 20 Å | 1 | 2 |

  ECCE counts a crystal as a metal when **Occupations:** is
  `Smearing (metal)` or a tetrahedron method. Choose that first.
- **Your own grid:** choose `Monkhorst-Pack grid` and type the three numbers.
- **Surface (slab):** `Automatic` uses 1 in the direction across the vacuum, and
  the rule above in the two directions along the surface. For a molecule in a
  box it uses the Gamma point.
- **Offset:** leave the offsets at `0`. That grid contains the Gamma point,
  which hexagonal cells need. A shifted grid (offsets `1`) can converge faster
  for cubic insulators.
- To check: add 2 to each grid number and compare. For silicon in the
  tutorial, going from 4 by 4 by 4 to 8 by 8 by 8 lowers the energy by
  0.2 mRy per atom. A small band gap, a density of states and magnetic moments
  need a finer grid than the energy.

## Band structure

Use the smallest cell that repeats: in the Builder, make the crystal and click
**Primitive Cell** in **Tools > Periodic Builder**
(see [The smallest cell of a crystal](importing-a-structure.md#the-smallest-cell-of-a-crystal)).
In the cube of silicon, with 8 atoms, the bands of four small cells lie on top of
each other.

To plot the bands of a crystal along a path, choose the run type `Energy`, and in
**Runtype Details** tick **Bands along a path** under **Band Structure**.

- **Path:** leave it empty and ECCE takes the usual path of the lattice (for
  silicon L, Gamma, X, ...). If it does not know the lattice, it stops with a
  message asking for a path. To give your own, write a label and three numbers
  for each corner, in reciprocal lattice vectors, with `;` between corners:
  `L 0.5 0.5 0.5; G 0 0 0; X 0.5 0 0.5`.
- **Points per line:** the number of k-points on each line between two corners,
  20 at the start. More points give a smoother plot and a longer second run.
- **One job:** the job runs `pw.x` twice, first the normal calculation and then
  the band run along the path with the density of the first. You get both in
  one job and one output file. The run is reported as a failure if the first
  calculation does not converge. The job's time is the sum of the two runs.
  The machine's Quantum ESPRESSO command must contain `$inFile` and
  `$outFile`; without them the job stops with a message saying so.
- **Spin:** with multiplicity above 1 or `Unrestricted` spin both spins are
  calculated; the plot shows spin up solid and spin down dashed.
- **Refused:** a path with a corner that is not a label and three
  numbers, fewer than 1 point per line, and a pseudopotential file from which
  the number of valence electrons cannot be read. The message appears when the
  input is made, before any job starts.
- **Run types:** the box is shown for `Energy` only.
- **Show it:** open **Band Structure** in the Properties list; see
  [Band structure](band-structure.md).
- **The gap is too small.** The gap of an ordinary DFT calculation is smaller
  than the real one. For silicon it is 0.60 eV against the measured 1.1 eV. Read
  the shape of the bands, not the size of the gap.

## Density of states

The density of states says how many electron states the crystal has at each
energy. To calculate it, choose the run type `Energy`, and in **Runtype
Details** tick **Density of states**.

- **k-point grid:** three whole numbers, as in `16 16 16`. Leave it empty for
  twice the grid of the normal calculation. A curve with spikes that have no
  physical cause needs a denser grid.
- **Gaussian width:** 0 joins the energies between the k-points (linear
  tetrahedra), which keeps edges sharp. A width in eV, such as 0.2, makes a
  smoother curve and blurs the edges.
- **One job:** `pw.x` runs once more with the density of the first calculation,
  after the band run if you asked for both. ECCE makes the curve from the
  energies, so `dos.x` is not needed.
- **Spin:** a spin-polarised run gives the density of states of both spins: the
  plot has one curve for spin up (solid) and one for spin down (dashed), and the
  stored `DOS` is their sum.
- **Refused:** a grid that is not three whole
  numbers above 0, and a negative width.
- **Show it:** open **Band Structure** in the Properties list. The curve stands
  beside the bands, or alone if you asked for no bands.

### By element

**By element (runs projwfc.x)** divides the density of states among the
elements. After the calculation of the levels, the job runs `projwfc.x`, which
is installed beside `pw.x`, and projects every state on the atomic orbitals of
the pseudopotentials. The **Band Structure** panel then draws one curve for each
element beside the total.

- Atoms of one element that have different starting magnetizations are separate
  species in the input (Fe1 and Fe2, for example), and each has its own curve.
- In a spin-polarised run every curve is given for both spins.
- The curves use the same k-points, energies and broadening as the total.
- The sum of the curves is slightly lower than the total, because the atomic
  orbitals do not describe the states completely. The difference is largest for
  empty states far above the band gap. The shares depend on the
  pseudopotentials, so only calculations with the same pseudopotentials should
  be compared.
- If `projwfc.x` is missing or fails, the job log contains a message and the
  total density of states is stored as usual.

## The number of valence electrons

pw.x treats only the valence electrons; the pseudopotential file of each
element says how many it has. After **Save**, the notes line of the
Calculation Editor gives the number for the whole run, for example:

> Valence electrons in this run: 8 (Si 4 per atom, from the pseudopotentials)

The charge is counted. Use the number to check the occupations: an odd
number needs smearing or a spin-polarized run. The line is missing when the
pseudopotential files are only on the compute machine.

## Metals: smearing

A metal has partly filled bands, and a sharp occupation makes the
self-consistent field oscillate. Smear the occupations:

- **Occupations:** `Smearing (metal)`, **Smearing:**
  `Marzari-Vanderbilt (cold)`, **Width:** `0.01` to `0.02` Ry.
- A larger width converges faster, but changes the energy. Check by halving
  it.
- Use `Fixed (insulator)` only when you know there is a band gap. An
  insulator computed with smearing is fine, only slower.

## Molecules: the box

- Leave about 10 Å of vacuum between the molecule and its copy in the
  next cell. A box of 10 Å around a water molecule leaves about 8.
- A larger box costs time in proportion to its volume, so check by making the
  box 2 to 3 Å larger and comparing.
- A charged molecule interacts with its copies even across a large box, and
  pw.x adds a uniform background charge to make the cell neutral. Its energy
  depends on the box size. Compare charged molecules only in the same box, or
  work with neutral species where you can.

## What Verify says about these settings

**Verify** in Final Edit, and the check before a launch, compare the input with
the rules above. They warn and never stop you:

- the wavefunction cutoff is less than 0.65 of the one recommended for a
  pseudopotential file. For a file of the SSSP library the tested value and the
  number in the file can differ, for copper 90 and 45 Ry; ECCE then warns only
  when the cutoff is too low by both. A file without a recommendation is not
  judged;
- few k-points for the cell: grid number times cell length is below 21 Å for a
  metal or below 12.5 Å for anything else. 21 Å is the coarsest grid of the
  published protocols, meant for tests only (G. de Miranda Nascimento et al.,
  *npj Comput. Mater.* 2026, 12, 272); 12.5 Å is well below the rule above;
- the empty space round a molecule or across a slab is less than 8 Å. 10 Å or
  more was enough for the surface energies of the elements (R. Tran et al.,
  *Sci. Data* 2016, 3, 160080).

The last two need the cell and the positions in the input as ECCE writes them.

## Spin

**Spin:** `Unrestricted` alone does not make a calculation magnetic. Give a
**Starting Magnetization:** as well (between −1 and 1, `0.5` is a good start).
Without it, a calculation that could be magnetic often ends up non-magnetic.
For iron, nickel and their oxides, check that the final magnetisation in the
output is what you expect.

**Different starts for different atoms:** the four rows below the starting
magnetization each take an element symbol or atom numbers, and a start. Atoms
that no row names keep the value of **Starting Magnetization:**.

- For a ferromagnet, enter the magnetic element, for example `Fe`, with the
  start `0.5`, and set **Starting Magnetization:** to 0 for the other elements.
- For an antiferromagnet, enter the atoms of one sublattice in the first row,
  for example `1, 3`, with `0.5`, and those of the other in the second row, for
  example `2, 4`, with `-0.5`. Atom numbers are those of the Builder, and a
  range is written `1-4`. The cell must contain both sublattices.

Atoms of one element with different starts are written to the input as separate
species, such as `Fe1` and `Fe2`, with the same pseudopotential and the same U.
The occupations must be `Smearing (metal)` or `Tetrahedra`: with fixed
occupations Quantum ESPRESSO requires the total magnetisation of the cell.

**Moment per atom:** after a spin-polarised calculation, **Properties >
Population analysis > Spin Moments (atomic spheres)** lists the moment of each
atom, spin up minus spin down, and colours the structure by it. For an
optimisation the values are those of the last step. Quantum ESPRESSO integrates
the moment in a sphere around each atom. The space between the spheres is not
included, so the sum differs from the total magnetisation of the cell. The
moment of a transition metal ion shows its spin state, and a change of the
moment between two compositions shows which ion was oxidised or reduced.

## Pseudopotentials

- Use pseudopotentials made for the functional you want. The SSSP set is
  made for PBE, and the functional is taken from the pseudopotential files
  unless you change **input_dft:**.
- Use the same pseudopotentials for every calculation whose energies you
  compare, for example the reactants and products of a reaction.

## A checklist before a production run

1. Cutoff at least the recommended value; raised for **Optimize cell**.
2. k-points checked by one larger grid, or `Gamma point only` for a molecule
   in a box.
3. Smearing for metals.
4. About 10 Å of vacuum around molecules and across slabs.
5. A starting magnetisation for anything that may be magnetic.
6. The same settings for every calculation you compare.
