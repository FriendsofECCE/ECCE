# MD Analysis of a GROMACS run

The **MD Analysis** panel runs GROMACS's own analysis tools on the files a
GROMACS run brought back: the trajectory (`traj.xtc`), the run input
(`topol.tpr`) and the energy file (`ener.edr`). Open it from the
**Properties** list, in the Energies group beside **Speed Distribution** and
**Displacement (MSD)** (see [Speeds and diffusion](md-speeds-and-diffusion.md)).
GROMACS (`gmx`) must be installed on the computer the Builder runs on.

## Using the panel

1. Choose the **Analysis**.
2. Choose the groups. The lists hold every molecule type, residue name,
   element and atom name of the run's topology. A group may also be typed:
   `residue:SOL & element:O` is the oxygen atoms of the water (both conditions
   hold), `element:Na,K` is the sodium and potassium atoms, `all` is every atom.
3. Set the parameters of the analysis, and **From** and **to** (ps) to use
   part of the run only.
4. Press **Run**. The tool runs in the background; the line at the bottom of
   the panel shows that it is running, then how long it took and any notes.

The plot shows the result; the box below it gives the numbers (positions,
averages) and the GROMACS commands that were run, and can be copied.
**Export .csv...** writes the curves and the numbers.

## Analyses

- **Radial distribution g(r)**: `gmx rdf`. g(r) of the **Selection** around
  the **Reference**, and the coordination number cn(r), the number of
  Selection atoms within r of one Reference atom (**Plot** switches between
  the two). The numbers give the first peak, the first minimum after it and
  cn(r) at that minimum: the number of neighbours in the first shell.
  **Cut-off** is the largest r (empty: half the shortest box edge), **Bin
  width** the resolution, 0.002 nm unless set.
- **Energy terms**: `gmx energy`. Every term of the energy file is listed;
  tick those to plot against time. For each the numbers give the average, the
  error estimate, the RMSD and the total drift (the change of a straight line
  fitted to the term from start to end), as GROMACS prints them. Terms of
  different units share one axis, so plot those with similar values together.
- **RMSD from the start**: `gmx rms`. The root-mean-square deviation of the
  **Group** from the starting structure of the run, after a least-squares fit
  on the same group.
- **RMSF per atom or residue**: how much each atom moves about its average
  position during the run (root-mean-square fluctuation). The RMSD above has
  one value per frame and tells whether the whole structure has drifted from
  the start; the RMSF has one value per atom and tells *where* the molecule is
  flexible. In a protein the helices and sheets stay low, and loops and chain
  ends stand out as peaks; a residue that becomes quieter when a ligand is
  bound is held by it. See [RMSF](#rmsf) below.
- **Radius of gyration**: `gmx gyrate`. The mass-weighted radius of gyration
  of the Group and its components about x, y and z. For a single molecule
  (a protein chain) it measures its size; for a group of separate molecules
  (ions, solvent) it is the spread of the whole group.
- **Density profile**: `gmx density`. The number density (nm⁻³), mass density
  (kg m⁻³) or charge density (e nm⁻³) of the Group in **Slices** along the
  **Axis**, averaged over the frames: layers at an interface or in a slab.
- **Hydrogen bonds**: `gmx hbond`. The number of hydrogen bonds within the
  Group, or between it and the second group, in each frame: donor-acceptor
  distance at most 0.35 nm, hydrogen-donor-acceptor angle at most 30°, donors
  and acceptors N and O.

## RMSF

Choose the **Group** and, under **Values**, *per atom* or *per residue*. The
plot has the atom number or the residue number of the run along x. The value
of a residue is the mass-weighted root mean square over its atoms in the
group: for a protein, choose `atom:CA` to see the backbone alone, or the whole
chain to include the side chains. **Export .csv...** names each atom or
residue beside its number.

**Colour atoms by RMSF** shows the result on the structure: pale yellow for no
fluctuation, over orange, to dark red for the largest value; atoms outside the
group are grey. Untick it to get the normal colours back. It needs the
structure in the viewer to be that of the run, with the same atoms.

How it is computed:

- Each frame is first moved and turned to fit the starting structure
  (mass-weighted least squares on the same group), as for the RMSD, so that
  the tumbling of the molecule does not count. The fluctuation is then taken
  about the average of the fitted frames. For one molecule the numbers are
  those of `gmx rmsf`.
- Periodic box: molecules cut by the box edge are made whole along their bonds
  before the fit. A molecule that is put back on the other side of the box
  between two frames is followed across the edge, so in a group of several
  molecules (a dimer, a protein with its ligand) a jump is not counted as
  motion. `gmx rmsf` does not do this and gives larger numbers there.
- A group of several molecules is fitted as one body. For a liquid the
  molecules diffuse apart: the RMSF then grows with the length of the run and
  says nothing about flexibility. Use
  [Displacement (MSD)](md-speeds-and-diffusion.md) for diffusion.
- The first part of a run, while the structure still relaxes, adds to the
  RMSF. Look at the RMSD first and start **From** where it has levelled off.
- When residue numbers repeat (several chains each starting at 1), the axis
  counts the residues of the run instead.

The fit needs at least three atoms.

## When the files are missing

A run fetches its `traj.xtc`, `ener.edr` and `topol.tpr` when it ends. The
panel says which file is missing and why: the task was set to **Leave
trajectory files on the machine**, the file was larger than the fetch limit
(500 MB unless the site sets another; fetch it with `ecce-fetch`), or the run
wrote no compressed trajectory (`nstxout-compressed` of 0). Runs made before
ECCE fetched these files have no MD Analysis data.

## From the command line

`ecce-gmxanalysis <calculation folder> rdf --ref residue:NA --sel "residue:SOL & element:O"`
prints the same numbers; `rmsf --group molecule:Protein_chain_A --per residue`
gives the RMSF (`--fit` names another group to fit on, for instance the
protein when the group is its ligand); `--csv` writes the curves and `--json` everything.
`ecce-gmxanalysis --help` lists the analyses and their options.
