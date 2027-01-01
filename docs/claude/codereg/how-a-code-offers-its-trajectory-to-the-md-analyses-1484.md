---
type: map
title: "How a code offers its trajectory to the shared MD analyses: <code>.mdsystem and a description script; which GROMACS analyses still call gmx (#1484)"
area: codereg
paths: ["include/util/MdSystem.H", "src/util/mdanalysis", "src/apps/mdanalysis/mdanalysis.C", "scripts/ecce_gmxanalysis.py", "scripts/parsers/lammps.mdsystem", "scripts/parsers/lammps_mdsystem.py", "scripts/parsers/lammps_job.py", "scripts/parsers/ai.lammps", "tests/lammps/analysis_test.py", "tests/lammps/shared_analyses_test.py", "scripts/parsers/lammps_energies.py", "tests/mdanalysis/rdf_density_oracle.py"]
issues: [1484, 1181, 1030]
---
Analyses are written once, in `src/util/mdanalysis`. They need four things of a
run: open and next frame (`MdTrajectoryReader`), masses, groups.

- **What a code brings** (all files in its pack, matched by its `parsers` line):
  - `scripts/parsers/<code>.mdsystem`: name of the trajectory and input, the
    analyses offered, the name of the script. `ecce-gmxanalysis` finds a run by it.
  - the script, which prints `ecce-mdsystem 1` from the input: factors to nm, ps
    and nm/ps, ps per step, temperature, and a line per atom (id, type, element,
    mass, molecule number and name). The format is in `MdSystem.H`.
- **Viscosity** needs no trajectory: `pressures` in `<code>.mdsystem` names a script
  that prints the pressure tensor from `output` (`MdViscosity.H`). The LAMMPS table
  has 21 columns since then; three patterns in `lammps.desc` count them (values,
  progress), and older outputs have 15. ECCE-MD keeps only the diagonal of its virial.
- **C++ reads the same file** (`MdAnalysisRun::offer`): Launch fetches the
  `trajectory` under the size limit, JobStore stores it and runs `mdanalysis`
  here if the host had none, the MD Analysis panel lists `analyses`, the Speed
  panel shows `novelocities`. ECCE-MD has one with `reader --eccemd` instead of
  a script. A second `filesToTransfer` line would replace the first.
- `mdanalysis --system FILE --traj FILE` takes it for speeds, displacement,
  `--rdf` and `--profile`. Only a new trajectory *format* needs C++: a
  `next...()` in `MdTrajectory.C`, told from the start of the file.
- **Group numbers count atoms in order of id**, and so do the lines of the
  description. Speeds and displacement need whole molecules and use
  `MdSource::order` when the ids of a molecule are apart; groups must not.
- **`MdFrame::unwrapped`** (xu, xsu, or image flags): no nearest-image step, or a
  fast atom or a chain longer than half a box is folded back. From wrapped
  coordinates in a box that changes, the displacement is approximate (0.7 % for
  a box that varies by 1 %).
- **Tilted box**: BOX BOUNDS are those of the box around it. A profile is taken
  along the fraction of the box vector, over the height of the cell: a Cartesian
  y depends on which image of the atom is stored. For z, and any rectangular
  box, this is what it was.
- **Reduced units** have factors 1 and names of their own (σ, τ). `mdanalysis`
  writes no `ecce-parse-md.txt` for them: the panels label m/s and nm^2.
- Two types with one label get "-2" etc.; an atom of no molecule is one by
  itself, named by its type, so a mineral gives a displacement per type.
- ECCE's LAMMPS dynamics decks save velocities, with 8 decimals: 5 are too few
  for Angstrom/fs. The bead melt does not.

**GROMACS runs**: `rdf` and `density` go through `GromacsRun`, an `EcceMd` whose
groups come from `gmx dump` of the .tpr. gmx still does them for `--surf`, the
charge density, a box not periodic in xyz, and when `mdanalysis` fails (`shared`
puts the reason in the notes). `gmxanalysis_rdf_density_oracle` compares the two.
- `gmx rdf -cn` leaves r = 0 out of its file, so its rows are one behind those of
  g(r): the old wrapper drew cn(r) one bin (0.002 nm) too far in.
- Without `--rmax` gmx ends at 0.99 of half the edge of the first box, ECCE at
  half the shortest edge of all frames. A larger `--rmax` is cut there; gmx is not.
- Speed, 9600 atoms and 100 frames, C with C (3000 atoms): 2.4 s to 1 nm and to
  half the box (gmx 5 s and 40 s); all with all to 1 nm 31 s (gmx 35 s). Every
  pair is looked at, so it does not get faster with a shorter `--rmax`.

**No trajectory file** (#1183): the examples and imported runs have none. `StoredFrames`
in `ecce_gmxanalysis.py` writes a .gro from GEOMTRACE, LATTICEVEC and FRAMETIME for
`groups`, `rdf` and `density` of any code. Molecules come from the bonds of `chemsys.mvm`
and are named by formula, so a topology's names (`residue:SOL`) do not select there.
The other analyses keep needing the file: they follow atoms from frame to frame. Of the
examples, NaCl dissolving and Trp-cage stored frames without a box and stay without g(r).

**LAMMPS runs share `rms`, `rmsf`, `gyrate`, `hbond`** (the module `do_*` functions):
`Described.selection` stands in for `selection_tool`/`topology`, with the bonds from
`lammps_mdsystem.py --bonds` (asked for by `bonds yes` in the .mdsystem). The bond lines
are cut out of `run.mdsystem`: `readMdSystem` refuses a key it does not know, and the job
on an older host runs the same script. `--whole`, `--gyrate` and `--hbonds` take `--system`
for the units; `--rmsd`/`--rmsf` read the whole .trr, already in nm. `energy` of a code
comes from its `energies` script (`term NAME KIND`, `row TIME ...` in ECCE's units), shared
with ECCE-MD through `EcceMd.energy_result`.

**Ion charges for `conductivity`** come the same way: `charges yes` in the .mdsystem makes
`Described.atoms` pass `--charges`, the script prints `charge ID Q` (LAMMPS: the Atoms column
of styles full and charge), those lines are cut out of `run.mdsystem` too, and
`Described.charges()` hands them to `EcceMd.ions`, which sums them per molecule. Without
the key, or with any atom uncharged, the charges stay None and +1/-1 are ASSUMED.
