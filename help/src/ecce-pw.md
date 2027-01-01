# ECCE-PW

ECCE-PW is the plane-wave program that comes with ECCE. It calculates the energy
of a crystal with density functional theory, on the computer you are sitting at,
with nothing to install and nothing to register. It is meant for teaching: cells of
a few atoms, to see what a band structure is, how a crystal finds its lattice
constant, and why a metal needs smearing.

**It is not a research code.** It is slow for more than about ten atoms, it has
one pseudopotential for each element it knows, and it has none of the methods a
publication on a solid usually needs. For larger cells, surfaces, other elements,
spin-orbit coupling or anything that must run for hours, use Quantum ESPRESSO or
CP2K: the same structure can be given to them.

## What it does and does not do

| It does | It does not |
|---|---|
| PBE and LDA (LDA for silicon only), the dispersion correction D3(BJ) for PBE | hybrid functionals |
| 28 elements: H, Li, C, N, O, F, Na, Mg, Al, Si, P, S, Cl, Ar, K, Ca, Ti, Fe, Ni, Cu, Zn, Ga, Ge, As, Ag, Cs, Au, Po | any other element |
| neutral cells, and charged cells with a uniform background | the stress, or relaxation of the cell, with a charge |
| collinear spin polarisation (spin up and down), non-magnetic calculations when it is off | spin-orbit coupling, non-collinear moments |
| energy, forces, stress and pressure, vibrations with the period of the cell | molecular dynamics, infrared intensities |
| bands along a path, density of states, relaxation of the atoms, or of atoms and cell at a given pressure | elastic constants, phonon bands |

The pseudopotentials are those of PseudoDojo, so ECCE chooses them for you.

## A first calculation: silicon

1. In the Organizer, create a project and choose **File > New > ECCE-PW
   Calculation...**. Enter `si-energy`.
2. Select it and click **Builder**. Build the silicon crystal as in
   [Your first Quantum ESPRESSO calculation](qe-first-calculation.md): one `Si` atom,
   **Tools > Periodic Builder**, **Create Lattice**, `5.43` for a, b and c,
   space group `Fd-3m`, **Generate**. Save and quit the Builder. The cell has
   8 atoms.
3. Click **Editor**. In **Theory Details** the **Functional** is PBE, the
   **Wavefunction cutoff** is Normal (the value recommended for silicon) and the
   **k-points** are `Automatic (from the cell)`, 4 x 4 x 4 for this cell. Leave
   them. How ECCE chooses the grid is in
   [Choosing settings](qe-choosing-settings.md).
4. Click **Launch**. When the job has finished, the total energy, the forces
   and the pressure are in the Progress box and under **Properties**.

### Bands

Bands need the smallest cell that repeats, with 2 atoms. The cube above holds four
of them: its bands are folded on top of each other, the gap seems to be in another
place, and the run takes minutes instead of seconds.

1. Make a new calculation, `si-bands`. In the Builder, make the cube as above:
   one `Si` atom, `5.43` for a, b and c, space group `Fd-3m`, **Generate**. Then
   click **Primitive Cell**. The cell now has 2 atoms, a, b and c are 3.84 Å
   (5.43 divided by √2) and the three angles 60°. Save.
2. In **Runtype Details**, under **Band Structure**, tick **Bands along a path**.
   Leave **Path** empty: ECCE knows the path of a cubic, tetragonal, hexagonal or orthorhombic
   lattice (Γ, X, L, ...) and takes the one that suits the cell. For another lattice, type one in the
   form `G 0 0 0; X 0.5 0 0`.
3. Launch, then open **Band Structure** from the **Properties** list; see
   [Band structure](band-structure.md).

### Density of states

Under **Density of States** in Runtype Details, tick **Density of states**. The
k-point grid is empty by default, which means twice the grid of the SCF; a
Gaussian width of 0 eV uses linear tetrahedra, a value above 0 broadens each
level. The **Band Structure** panel then draws it beside the bands, or alone
when the calculation has no path. For a spin-polarised calculation the density of
states of each spin is stored as well as the total.

**By element, site and shell** divides the density of states by the s, p, d and f
orbitals of each atom. Atoms with the same site label (Fe1, Fe2) are added
together; atoms without a label are added by element. The list under
**Energy window and export** in the **Band Structure** panel shows the curves by element, by shell or by site
label. The parts are found by projecting each state on the atomic orbitals of
the pseudopotential files, made orthogonal to each other (Löwdin). Spilling is
the share of the filled states that these orbitals do not describe; the output file
gives it in per cent, and the parts add up to less than the total by this amount.
It is typically 1 to 2 % for filled bands. Empty states high above the gap or the
Fermi level resemble free electrons and are described less well. The division
depends on the choice of orbitals: compare parts between similar calculations
and do not read them as exact numbers of electrons.

### A metal: aluminium

1. In the Builder, place one `Al` atom and make the cube: `4.05` for a, b and c,
   space group `Fm-3m`, **Generate**. Click **Primitive Cell**: 1 atom is left, with
   a, b and c 2.864 Å and the three angles 60°.
2. In **Theory Details** choose **Smearing (metal)** under Occupations. Keep the
   width of 0.02 Ry. Leave **k-points** at `Automatic`: it takes 16 x 16 x 16
   here.
3. Tick the bands and the density of states as above, and launch.

**Fixed (insulator)** fills the same number of bands at every k-point, which is wrong
for a metal. With one aluminium atom (three valence electrons) ECCE makes no input
and says which setting to change. With the cubic cell of four atoms the number of
electrons is even and the program can run, but its energy is 0.3 eV per atom too high
and the bands are filled wrongly: ECCE warns when it makes the input of a cell that
holds only metal atoms.

### Relaxation

1. Make a calculation with the run type **Geometry**. In **Runtype Details**,
   leave **Optimize the cell too** unticked to move the atoms only, or tick it
   to let the cell change as well; **Pressure** is then the pressure the cell
   is relaxed to.
2. Displace one atom a little in the Builder first, or the atoms are already
   in their places and the first step ends the run.
3. Launch. The steps of the relaxation are the trace in the Viewer.

### Vibrations

The run type **Vibration** calculates the frequencies and the modes with the
period of the cell (the Gamma point of the phonons). **GeoVib** relaxes the
structure first. The atoms are displaced by 0.01 Å, and the change of
the forces gives the second derivatives of the energy. The space group decides
which atoms are displaced and in which directions.

1. Relax the structure with the same functional, cutoff and k-points, or
   choose **GeoVib**. Away from the minimum some frequencies can be imaginary,
   and the output has a warning.
2. Launch. The modes are in the Viewer under **Properties**, as for a molecule.

The first three modes are translations of the whole crystal, with frequency 0.
The output also gives the frequencies the translations had before the acoustic
sum rule was applied. They measure the error of the grid on which the
exchange-correlation energy is calculated.

A single molecule in a box can also turn as a whole. When its images are at least
4.5 Å apart, its three rotations (two for a linear molecule) follow the
translations, also with frequency 0. They are not vibrations. The output gives
the frequencies they had in the box: the grid and the forces between the images
of a polar molecule make them differ from 0, up to 65 cm⁻¹ for water in a box of
8 Å. In a layer or a molecular crystal all modes are kept.

Checks with the pseudopotentials delivered with ECCE, in cm⁻¹. The structures
were relaxed with the same functional; "other programs" are published plane-wave
calculations with the same functional, at their own relaxed structures. For NaCl
the relaxed lattice constant is 5.70 Å with ECCE-PW and 5.65 Å in [4]; at 5.65 Å
ECCE-PW gives 161 cm⁻¹.

| crystal | mode | ECCE-PW | other programs | measured |
|---|---|---|---|---|
| silicon, LDA | optical | 514 | 514 [1] | 520 [2] |
| silicon, PBE | optical | 504 | 502 [1] | 520 [2] |
| diamond, PBE | optical | 1293 | 1289 [6] | 1332.5 [3] |
| MgO, PBE | transverse | 366 | 373 [1] | 396 [1] |
| NaCl, PBE | transverse | 150 | 154 [4] | 164 [5], 167 [4] |

Molecules, relaxed with PBE in a box of 8 Å with 90 Ry, against ECCE-QM (PBE,
def2-QZVPP), in cm⁻¹:

| molecule | ECCE-PW | ECCE-QM |
|---|---|---|
| water | 1604, 3702, 3814 | 1596, 3709, 3813 |
| carbon dioxide | 643 (twice), 1319, 2346 | 643 (twice), 1321, 2355 |

Between a cutoff of 60 and one of 160 Ry the mode of NaCl at a fixed lattice
constant changes by 0.7 cm⁻¹, and that of MgO by 17 cm⁻¹, of which 0.1 cm⁻¹
above 90 Ry. Repeat the calculation with a higher cutoff and more k-points
before the result is used.

Sources: [1] L. He and others, arXiv 1309.4805, Tables III and VII; the measured
value is the one cited there. [2] Himanshi and others, arXiv 2001.08458.
[3] H. Boppart and others, Phys. Rev. B 32, 1423 (1985). [4] M. Pols and
N. A. Spaldin, arXiv 2606.08820, Table S1, with the measurement of G. Raunio,
Phys. Rev. 178, 1496 (1969). [5] J. A. Reissland, The Physics of Phonons (1973),
as cited in arXiv 1601.08107. [6] N. Mounet and N. Marzari, arXiv
cond-mat/0412643, Table III.

Limits:

- Infrared intensities are not calculated: they need the Born charges.
- In a polar crystal such as NaCl the frequencies are those of the transverse
  modes. The splitting into longitudinal and transverse modes (LO-TO) is not
  included.
- Vibrations with a longer period need a larger cell.

### Charged cells

The charge of the structure is the charge of one cell. A uniform background
makes the crystal neutral. The energy then depends on the size of the cell and
is not that of an isolated ion or defect. The output gives the first correction
of Makov and Payne for a molecule in vacuum; compare cells of several sizes.
The stress and the relaxation of the cell are refused: the energy of the
background changes with the volume.

### Dispersion: graphite

PBE describes the bonds inside a layer or a molecule, but it lacks the attraction
between layers or molecules that do not overlap. The setting **Dispersion** in
**Theory Details** adds it: **Grimme D3 (Becke-Johnson damping)**, or D3(BJ), sums
a term for each pair of atoms that depends on their distance and on the number of
neighbours each atom has. The default is **None**. The correction has parameters for
PBE and none for LDA.

The correction is included in the total energy, the forces, the stress and the
relaxation. Its own share is the property **Dispersion Correction**. The output
states the parameters and the distances up to which atoms are counted.

Graphite shows the effect. The table gives the energy of the cell of four atoms
against the cell length c (two layer distances), for a = 2.461 Å, 6 x 6 x 2 k-points and
cold smearing of 0.02 Ry, relative to the lowest energy of each row:

| c (Å) | 6.2 | 6.5 | 6.7 | 6.9 | 7.3 | 8.0 | 9.0 |
|---|---|---|---|---|---|---|---|
| PBE (meV per atom) | 32.3 | 16.8 | 10.3 | 6.1 | 1.7 | 0.0 | 0.7 |
| PBE with D3(BJ) (meV per atom) | 7.2 | 0.7 | 0.0 | 1.2 | 6.6 | 19.0 | 33.5 |

With PBE alone the layers are hardly bound, and the lowest energy lies near 8
Å. With D3(BJ) the minimum is at 6.67 Å; the value
measured at room temperature is 6.71 Å (J. Y. Howe et al., Powder Diffr. 2003, 18, 150). Each energy takes about five seconds with three threads.

1. Build graphite and make a calculation with the run type **Geometry**.
2. In **Theory Details**, set **Occupations** to **Smearing (metal)** and
   **Dispersion** to **Grimme D3 (Becke-Johnson damping)**.
3. In **Runtype Details**, tick **Optimize the cell too**, and launch. From c = 7.0
   Å the run takes about a minute and ends at a = 2.466 and c = 6.66 Å.

Without the correction the same run stops at 7.45 Å, short of the minimum:
the energy is so flat that the stress falls below the limit before it is reached.

Only the term for pairs of atoms is calculated, not the term for three atoms. A
program that includes the latter gives a slightly different energy.

References: S. Grimme et al., J. Chem. Phys. 2010, 132, 154104 and
J. Comput. Chem. 2011, 32, 1456.

### Spin: iron

1. Make a bcc iron cell: one `Fe` atom, `2.83` for a, b and c, space group `Im-3m`,
   **Generate**, then **Primitive Cell**. 1 atom is left.
2. In **Theory Details** choose **Smearing (metal)** under Occupations, tick
   **Spin polarised** under Spin and set **Start moment** to 2.2 (Bohr magnetons
   per atom, applied to Fe, Co, Ni, Mn, Cr and O only; 0 keeps the value for each element: Fe 3, Co 2, Ni 1, Mn 4, Cr 3,
   O 1; all other elements always start from 0.5). Set a `Monkhorst-Pack grid` of 8 x 8 x 8: the moment needs it, on
   4 x 4 x 4 it comes out as 2.47.
3. Run it. The result is the moment of iron, about 2.2 Bohr magnetons per atom,
   stored as the properties `TOTALMAG` (total) and `ABSMAG` (absolute) in
   Bohr magnetons per cell, shown under Summary, **Magnetisation**.

**Fix the total moment** holds the cell at a given moment. A multiplicity above 2,
or a doublet that is not a metal with an odd number of electrons, switches spin on by itself, with the total moment
multiplicity - 1 (O₂ as a triplet: 2). The density of states is
stored for both spins and as their sum. Bands (and the k-point levels) are stored for spin up, the majority
spin; the spin-down levels are in the output file.

## How long it takes

Measured with two threads on a desktop computer, at the default settings:

| Calculation | Time |
|---|---|
| Silicon, energy | 2 s |
| Silicon, bands, 2 atoms | 6 s |
| Silicon, relaxation | 4 s |
| Aluminium, relaxation of the cell | 4 s |
| Iron, bands | 15 s |

An NVIDIA graphics card makes larger calculations faster: about 1.5 times with
8 atoms, more than twice with 64.
**Compute on** in the theory settings chooses it:

- **Automatic** uses the card for the early iterations when the calculation is
  large enough to gain, from about 8 atoms.
- **Processor** never uses it.
- **Graphics card (NVIDIA)** uses it for small calculations too, which can take longer.

The card works in single precision. The last iterations, the forces and the
stress are always calculated on the processor in double precision, so the results
are the same. The output says how many iterations the card calculated. Without a
card, or with too little free memory on it, the processor does all the work.

Examples, whole calculations with forces and stress, in seconds, on a desktop
computer with 4 processor cores and an NVIDIA RTX 3050:

| System | Processor | With the card |
|---|---|---|
| Silicon, 2 atoms | 0.3 | processor (too small) |
| Silicon, 8 atoms | 1.5 | 1.1 |
| MgO, 8 atoms | 1.7 | 1.1 |
| Aluminium slab, 8 atoms | 2.1 | 1.5 |
| Water molecule in a box of 8 Å | 4.8 | 3.9 |
| Silicon, 64 atoms | more than 58 | 25 |

A cell with much empty space takes longer: the bands of graphene need more than
40 seconds. The program is meant for cells of a few atoms.

The early iterations of the self-consistent field run in single precision to save
time. The last ones, the energies and the forces are in double precision, so the
results are the same as with double precision throughout.

## The band gap is too small

The band gap of this kind of density functional theory is too small. For silicon
the calculation gives about 0.6 eV; the measured gap is 1.1 eV. This is how the
method behaves, not a fault of the calculation, and a larger cutoff or more
k-points do not repair it. Use the gap to compare crystals calculated the same
way, and the shape of the bands for what they show, but not as a number to
quote against experiment.

## A metal, a semiconductor and an insulator

**File > Open Example Calculations > General Chemistry** has the topic Metals,
semiconductors and insulators: finished runs of aluminium, silicon and sodium
chloride at their measured lattice constants, each with bands and density of
states. The Band Structure panel opens all three from -15 to 10 eV, so they can be
put side by side.

| Crystal | k-points | Cutoff | Time, two processors | Gap |
|---|---|---|---|---|
| Aluminium | 16 x 16 x 16, smearing 0.02 Ry | 40 Ry | 35 s | none |
| Silicon | 8 x 8 x 8 | 36 Ry | 20 s | 0.57 eV, indirect |
| Sodium chloride | 6 x 6 x 6 | 88 Ry | 60 s | 5.11 eV, direct |

A coarser k-point grid (6 x 6 x 6 for silicon, 4 x 4 x 4 for sodium chloride)
changes the gaps by less than 0.01 eV. PBE gaps are strongly underestimated
(J. P. Perdew et al., *Understanding band gaps of solids in generalized Kohn-Sham
theory*, [arXiv:1608.06715](https://arxiv.org/abs/1608.06715)): a published table has
0.58 eV for silicon and 6.4 eV for lithium chloride, measured 1.17 and 9.4 eV
(S. Jana et al., [arXiv:1707.01071](https://arxiv.org/abs/1707.01071), Table II).

## Checking the input

The Input Checker reads the input before it is run and tells you, in plain
words, about a keyword the program does not know, a pressure without cell
relaxation, missing or wrong k-points, an element it has no pseudopotential for,
an odd number of electrons without smearing and a cutoff of zero. It only
warns; you can still launch.
