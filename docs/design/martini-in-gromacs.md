# Martini 3 in GROMACS (#1201): the lipid bilayer

**Force field.** Martini 3.0.0 with the lipids of the Martini 3 Lipidome (2025,
version 2), Apache License 2.0. The files ship unchanged, with licence and
source, in `packs/MARTINI/forcefield`; the 16 MB pair table is compressed (0.3 MB).
Another folder can be named (`--forcefield`), which gives the other lipids.

**Builder.** `packs/MARTINI/parsers/martini_bilayer.py`, Python only, so it runs
on the client. It takes the lipids and their number in each leaflet, water beads
per lipid, salt, temperature and length. Lipids stand on a grid, tails to the
middle, with their shape from the bonds of the topology; water and ions fill
sites above and below; ions neutralise the charge. It makes phospholipids with
two unbranched tails and a head in one line and refuses others by name. No
external tool: a bilayer needs only a grid, and insane.py brings its own tables
of lipids, which would have to be kept in step with the files.

**Lipids and mixtures.** All PC, PE and PG lipids of the lipidome with two
unbranched tails (`--list`) and cholesterol (`CHOL`, sterols v1), mixed as wanted;
`--upper` and `--lower` give each leaflet its own lipids. PG gets its sodium ions.
Cholesterol is a rigid triangle with virtual sites: flexible in the minimisation
only (`-DFLEXIBLE`), LINCS order 8 with 2 iterations in the dynamics. Its masses are not
those of the bead types, so `gmx_beads.py` reads the type's mass when a molecule
has virtual sites. A note is printed below the melting point of a lipid, and
when the leaflets need areas that differ by more than 5 %.

Runs of 1 ns (32 lipids per leaflet) are stable for DPPC, DOPC, POPE, POPG, POPC and
POPC:32,CHOL:14, but their areas lie 2 to 7 % below the published simulations: the grid
start first shrinks too far and then widens for some ns (DOPC, 64 per leaflet: 0.546
to 0.622 nm^2 within the first ns, 0.627 +- 0.008 over the next 1.5, published 0.653). They are no test of the areas;
that needs some 20 ns or more, with the first 5 left out.

**Random start.** `--random` puts the same molecules at random in a cube, with
steps `assemble` (isotropic) and `relax` (anisotropic). Built and tested as input;
no such run has been made yet.

**Input.** The run gets only the bead types and molecules it uses, lines
unchanged. Steps: minimise, settle (2 fs), equilibrate (10 fs), production
(20 fs). Forces and coupling follow the authors' `martini_v3.0_prod.mdp`:
reaction field with epsilon_r 15, cutoffs 1.1 nm, a fixed neighbour list of
1.35 nm (`verlet-buffer-tolerance = -1`), v-rescale, semi-isotropic c-rescale.
ECCE's usual GROMACS settings (PME, automatic list) must not replace these.

**Pack.** `packs/MARTINI` is a pack without a code (`codes` is empty): builder, analysis
and parameter files, the latter in the part `forcefield`. It comes with ECCE
(`packs/preinstalled.txt`), so licence and version stay with the force field.
GROMACS Prepare takes its system as `SOURCE=built` (#1204); the settings of the
later steps travel as `; ECCE-RUN` lines at the top of the topology, and the task
editors take them over while the user has changed nothing.

**Viewer.** `beads.json` gives name, radius (half of sigma of two equal beads, in
Angstrom), colour and mass of each type, and the types and bonds of each molecule.
These are the `bead_types:` and `bead_list:` of `chemsys.mvm` (#1202); the
structure is in Angstrom. A `.gro` must not be read as elements: `W` would be
tungsten. Frames go to `BEADTRACE`, as for the LAMMPS melt.

**Analysis.** Expected to work through `mdanalysis` (#1484), not tried on beads:
displacement, g(r), profiles. New: area per lipid and thickness,
`martini_membrane.py`, with the Luzzati thickness as the lipidome's benchmark
defines it. It should move into `src/util/mdanalysis` when the panel shows it.

**Check.** Published for POPC at 303.15 K with these lipids: area per lipid
0.600 nm^2 (+- 0.006), Luzzati thickness 4.00 nm (+- 0.05); experiment 0.643 and
3.91 (M3-Lipid-Parameters, `Martini_lipid_Benchmark`; doi:10.1021/acscentsci.5c00755).
A run of 5 ns with 128 lipids (the first 0.5 ns left out) gave 0.592 +- 0.002 nm^2
and 4.04 +- 0.02 nm, two dry leaflets of 64. The area is 1.4 % below the published
one. The benchmark had 200 lipids and 800 ns and used FATSLiM, whose area may
follow the undulations where ours is that of the box; which of these it is needs
the long run.
