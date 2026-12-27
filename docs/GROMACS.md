> **Status: experimental.** GROMACS MD studies are in ECCE as an experimental feature.

# GROMACS in ECCE: how it fits together

This is the page for someone who will change the GROMACS support. For why
it is shaped this way (and what was rejected), see `GROMACS_ROADMAP.md`
and issue #106.

## What a user does

1. **New GROMACS MD Study...** in the Organizer (right-click a project).
2. In the study, **New GROMACS MD Optimize / Energy / Equilibrate /
   Dynamics...**. Any of them can be the first task; each new task follows
   the last one.
3. Open a task (double-click). The first tab, **Inputs**, takes the system:
   a topology (`.top`), a starting structure (`.gro`) and any include files
   (`.itp`, `.ndx`) the topology reads. These come from `pdb2gmx`,
   CHARMM-GUI or a collaborator: ECCE does not build topologies yet (see
   "Step 2" at the end). A task without its own files uses those of the
   nearest earlier task, so they are attached once. **Launch stays
   disabled until a topology and a structure are found**, and says which is
   missing.
4. The other tabs are the NWChem MD editor's, with the controls that mean
   nothing to GROMACS hidden: **Interactions** (PME or plain cutoff,
   cutoff radius, pair-list interval), **Constraints** (bonds to hydrogen),
   **Optimize** (steepest descent) or **Dynamics** (time step, steps,
   thermostat, barostat, annealing), **Files** (trajectory and log
   intervals).
5. **Launch** works as for any code: locally or on a registered machine.
   The machine's **Codes** tab lists **GROMACS**; its *Program* is the full
   path to `gmx` (**Find** looks for `gmx`). A site whose GROMACS is an MPI
   build gives `gmx_mpi`; the job script then starts `mdrun` under
   `mpirun -np <processors>`.
6. Results: **TE** (total energy; the potential energy for a
   minimisation), **PRESSURE** and the per-step traces **TEVEC**,
   **TEMPVEC** and **PRESSVEC** (Builder, *Geometry Step Plots*), and the
   final structure, which the Builder shows and the next task starts from.

A study is a chain: Optimize, Equilibrate (NVT), Equilibrate (NPT),
Dynamics. A task that continues a dynamics run ticks *Continue from the
previous task's structure and velocities* (`continuation = yes`, no new
velocities); any other dynamics task makes new velocities at its
temperature.

## The pieces

| piece | where | does |
|---|---|---|
| resource types `gromacs_md_study`, `gromacs_md_{energy,optimize,equilibrate,dynamics}` | `data/client/config/ResourceDescriptor.xml` **and** `ResourceDescriptorRxn.xml` (keep in step) | what the New menu offers; application type `GROMACS` |
| code registration | `data/client/cap/GROMACS.edml` | data files, `TaskInputGenerator`, parse spec, launch preprocessor |
| model | `include/dsm/MDCompositeModel.H` (seven sub-models, shared), `NWChemMDModel`, `GromacsMDModel` | the values the panels edit; same XML for both codes |
| editors | `src/apps/mdenergy`, `mdoptimize`, `mddynamics` (one editor serves Equilibrate and Dynamics) on `src/wxgui/mdtools/MDEdBase` | chooses the model by the task's application type, hides controls (`applyGromacsProfile` in each panel, helpers in `GromacsProfile`) |
| Inputs tab | `src/wxgui/mdtools/GromacsInputsPanel.C` | attaches, lists and removes the system's files; reads the `.gro` (`GromacsStructure`) so the Builder can show it |
| `.mdp` | `scripts/parsers/md.gmxtask` (model XML to `.param` keys) and `ai.gromacs` + `gromacs.tpl` (the `.mdp` text) | one place per concern: the mapping is in `md.gmxtask`, `.mdp` syntax in `ai.gromacs` |
| launch | `src/comm/commxt/Launch.C`, `scripts/parsers/gromacs.launchpp` | stages the inputs under fixed names (`gromacs.mdp`, `topol.top`, `conf.gro`, includes); `launchpp` runs `grompp` on the launching machine when `gmx` is there, so a mistake stops the launch and `grompp`'s own words are shown; without `gmx` there, `gromacs.remotecheck` does it on the compute machine before the submission |
| job script | `sub gromacs()` in `scripts/gensub` | `grompp`, `mdrun`, `editconf` on the machine that runs the job; a failing `grompp` is copied into the output file |
| results | `scripts/parsers/gromacs.desc`, `gromacs.energy`, `gromacs.null` | frames the log's energy blocks and publishes the properties |

### Files and their types

| file | stored as | type (`httpd.conf.ecce` and `data/client/config/mimetypes`) | in the run directory |
|---|---|---|---|
| run control | `gromacs.mdp` | `chemical/x-gromacs-mdp` | `gromacs.mdp` |
| topology | `<name>.gmxtop` | `chemical/x-gromacs-topology` | `topol.top` |
| starting structure | `<name>.gro` | `chemical/x-gromacs-coordinates` | `conf.gro` |
| include files | as named | `chemical/x-gromacs-include` (`.itp`, `.ndx`) | as named |
| output | `gromacs.gmxlog` | `chemical/x-gromacs-log` | `gromacs.log` (mdrun insists on `.log`; the declared name is a symlink while it runs, a copy after) |
| final structure | `ecceSession_<calc>.gro` and `chemsys.pdb` | `.gro` as above; `chemical/x-pdb` | |
| energies, run input, trajectory | `ener.edr`, `topol.tpr`, `traj.xtc` | not declared in `GROMACS.edml`; fetched back by the monitor (see "Copy-back") | left in the run directory |

### Copy-back

`mdrun` leaves `ener.edr` (energies), `topol.tpr` (the run input grompp
built) and, for a Dynamics task that writes one, `traj.xtc` in the run
directory. At job end `eccejobmonitor` fetches them back (they are sent as
`filesToTransfer`, like ORCA's auxiliary files), unless the task's Run
settings page has **Leave trajectory files on the machine** ticked, which
fetches none of the three. Files over the fetch size limit (500 MB each by
default, `ECCE_GROMACS_FETCH_LIMIT` in MB to change) are left in the run
directory with a note in the job output; fetch them later with
`ecce-fetch`.

**Why `.gmxtop`.** `.top` is NWChem's topology type
(`chemical/x-nwchem-topology`) and a second `AddType` for it would change
what NWChem MD files resolve to. A GROMACS topology is therefore stored
under its own extension; the Inputs tab renames on attach and the job sees
`topol.top`. The final structure's name comes from `MdTask::getRestartName`,
which the launch code, the launcher and the job script all use; the PDB
name is `VDoc`'s constant `chemsys.pdb`.

### What the model values become in the `.mdp`

Values the editor does not show are not read. Units: the model holds nm, ps,
K, kJ/mol, Pa and 1/Pa; only the last two are converted (to bar and 1/bar).

| editor | `.mdp` |
|---|---|
| Interactions: PME / Cutoff only | `coulombtype = PME` / `Reaction-Field` (`epsilon-rf = 0`) |
| Interactions: cutoff radius | `rcoulomb`, `rvdw` |
| Interactions: B-spline order | `pme-order` |
| Interactions: pair-list update interval | `nstlist` |
| Constraints: none / bonds with hydrogen / all bonds | `constraints = none` / `h-bonds` / `all-bonds` |
| Optimize: maximum steps, initial step, maximum force | `nsteps`, `emstep`, `emtol` (integrator is always `steep`) |
| Dynamics: time step | `dt`; `nsteps` is equilibration steps plus data steps |
| Dynamics: initial time | `tinit`, never with `init-step` (GROMACS adds the two). A Dynamics task after another starts where the previous task's `.mdp` ended (`tinit + (init-step + nsteps)*dt`) unless an initial time is set; a zero initial time is the same as unset and means "continue". A pull with a rate starts at 0 (GROMACS places the spring at start + rate × clock); only one that resumes the same pull keeps the clock, with `pull-coord1-init` set to that pull's reference |
| Dynamics: remove centre of mass motion, interval | `comm-mode`, `nstcomm` |
| Dynamics: constant temperature, temperature, relaxation time | `tcoupl = v-rescale`, `ref-t`, `tau-t` |
| Dynamics: annealing | `annealing = single`, `annealing-time` (the times of the panel, from the start of this run, plus `tinit`), `annealing-temp` |
| Dynamics: constant pressure, pressure, relaxation time, compressibility | `pcoupl = C-rescale`, `ref-p`, `tau-p`, `compressibility` (default 4.5e-5, or 2e-6 with periodic molecules) |
| Dynamics: continue | `continuation = yes`, `gen-vel = no`; otherwise `gen-vel = yes`, `gen-temp` |
| Run settings: defines, restrain positions + name | `define` (user flags, then `-D<name>`); `refcoord-scaling = com` when a barostat is on |
| Run settings: groups, centre-of-mass and thermostat choice | `comm-grps`, `tc-grps` (with `tau-t`/`ref-t` repeated per group); `; ecce-group name = RES` comments that `gromacs.mkndx` turns into `ecce_groups.ndx` at launch, passed to grompp with `-n` |
| Run settings: barostat, coupling type, interval | `pcoupl`, `pcoupltype`, `nstpcouple`; `ref-p`/`compressibility` expanded per type |
| Run settings: extra lines | merged last by `ai.gromacs`; a key replaces ours (`-`/`_`, case ignored) |
| Files: write trajectory, interval | `nstxout-compressed` (`traj.xtc`, left in the run directory) |
| Files: write energies, interval | `nstlog`, `nstenergy` (default: about a hundred over the run) |

Not mapped, hidden: NWChem's parameter sets, polarization, Ewald
convergence and FFT options, dual-range cutoffs, SHAKE tolerances and
fixed atoms, conjugate gradient, recentring, split relaxation, velocity
rethermalization, volume adjustment, the whole **Control** tab (load
balancing, processor layout), solute/solvent file selections, and
Thermodynamics (PMF). Fixed atoms and position restraints need an index
file or a `define`; they belong with step 2.

Defaults a GROMACS task starts from (`GromacsMDModel::setGromacsDefaults`):
PME, steepest descent with 500 steps / 0.01 nm / 100 kJ/mol/nm, a 2 fs time
step, 5000 data steps, a 300 K thermostat, centre of mass removal on.
`MDCompositeModel::reset()` puts them back after a reset.

**An XML detail that bites.** The model's XML writer leaves out a value
equal to NWChem's default, and a reader fills it in from *its* defaults. A
default that differs between the codes would therefore reload wrongly for a
value set to exactly NWChem's. For a GROMACS task the writer writes the
optimize values that have GROMACS defaults (`dumpOptimize(..., all)`); any
new GROMACS-specific default needs the same, or has to stay equal to
NWChem's.

## How to add an `.mdp` option, end to end

Example: expose `nstcalcenergy`.

1. **Model.** If an existing control can carry it, use that. Otherwise add
   the field to the generic sub-model in `src/tdat/nwmdtask/` (and
   `include/tdat/`), with a default, a getter and a setter, and in its
   `reset()`.
2. **XML.** `NWChemMDModelXMLizer::dump<Panel>` writes it and `deserialize`
   reads it. Write it unconditionally (or see the XML detail above).
3. **Control.** Add it to the panel (`src/wxgui/mdtools/*Panel*.C`; the GUI
   file is generated by wxDesigner, `*GUI.C` and the `.pjd`), and make
   `applyGromacsProfile(bool)` show it for GROMACS and hide it otherwise if
   NWChem has no use for it.
4. **Mapping.** `md.gmxtask`: read the value with `get("<Section>", "<Key>",
   <default the model would have omitted>)` and put it in `%p` under an
   `ES.Runtype.MD.*` or `ES.Theory.MD.*` key.
5. **Text.** `ai.gromacs`: a sub that returns the `.mdp` lines from that key,
   and its `##tag##` in `gromacs.tpl`. A sub returns `""` for no line.
6. **Test.** Add the key to a stage's model in `tests/gromacs_md/run_tests.py`,
   assert the line in the `.mdp`, and assert its *effect* against `gmx`
   itself (`gmx energy`, `gmx check`), not against what you expect to have
   written. Run it.
7. **This table.**

## Running the tests

| test | needs | does |
|---|---|---|
| `tests/gromacs_md/run_tests.py` (ctest `gromacs_md`) | `gmx`, perl, python3; no build | Optimize, Equilibrate NVT, Equilibrate NPT, Dynamics on a water box: model XML to `.mdp`, `launchpp`, the real `gensub` script run as the Shell queue runs it, the real `eccejobmonitor` and parsers, checked against `gmx energy` |
| `tests/gromacs_md/groconv_test.py` (ctest `gromacs_structure`) | `gmx`, the build | the Inputs tab's `.gro` reader against `gmx editconf` |
| `tests/parsers/run_tests.py` | perl, python3 | the log parser on two real runs |
| `tests/e2e/run_tests.py` | the codes | a real run through the monitor and parsers |
| `tests/launch/gromacs_test.py` (ctest `launch_gromacs`) | `gmx`, the build, Xvfb, apache not needed (local data) | a study made through the classes, the real editors on a private X server (attach, save, screenshots), real launches, results |

Without `gmx` the first two exit 77 and CTest reports *skipped*. Set
`ECCE_GROMACS_REQUIRE=1` to make that a failure (CI does).

**Linux.** `apt install gromacs` (Debian: `gmx` at `/usr/bin/gmx`), then
`tests/gromacs_md/run_tests.py -v`; from a build, `ctest -R gromacs`.

**macOS.** `brew install gromacs` puts `gmx` on the path
(`/opt/homebrew/bin` on Apple silicon); then run
`tests/gromacs_md/run_tests.py -v`. It needs only perl and python3, both on
the system. The suite uses `~/.cache` for scratch and `sh` for the job
script, and nothing Linux-specific. `--keep` leaves the scratch directory
(printed) for inspection: one directory per task with the `.mdp`, the job
script, `grompp.out` and the log.

Writing a failing test first is easiest by copying a stage in
`STAGES`: a stage is only a model and the structure it starts from.

## Box of molecules (#543)

In Prepare, choose the source "Box of molecules" for a gas, a liquid or a
solution. Choose one or two kinds: argon, helium, another Lennard-Jones atom,
water, NaCl or KCl ion pairs, or a molecule from your own `.itp` and `.gro`
files. Give the numbers, or a total and a mole fraction, and the density
(g/cm³) or the box edge (nm). The panel shows the box that follows, or what is
wrong. The molecules are placed at random when the job is launched, on
this computer, so run Optimize next, then Equilibrate. If they do not all
fit, the box holds those that did and Launch warns before the job goes.

The first kind can also be ice Ih or a crystal of NaCl or KCl, by unit cells;
the salt gets a layer of water of the thickness you choose. "Vacuum along z"
makes a slab of any of these. The water model TIP4P/Ice is offered for this
source. The help page "GROMACS MD Prepare" has the steps.

## MINFF mineral topologies (#241, step 1)

`scripts/minff_topology.py` builds a GROMACS system for a mineral with the
[MINFF](https://github.com/mholmboe/minff) force field. It has no wx
dependency; the windows will only collect its options and show its summary.

```
minff_topology.py build CELL -o OUTDIR [--replicate NA NB NC]
    [--substitute FROM TO COUNT]... [--min-distance 5.5] [--seed N]
    [--variant gminff|tminff] [--mineral NAME] [--angle-k 0|250|500|1500]
    [--water opc3|opc|spce|tip3p|tip3p-fb|tip4p-fb|tip4pew]
minff_topology.py minerals [--angle-k K]     # the tailored (TMINFF) minerals
minff_topology.py fetch                       # download min.ff, print where
```

`CELL` is a `.pdb`, `.gro` or `.cif` unit cell (`.cif` needs
gemmi). `--substitute Al Mgo 4` replaces 4 atoms of type (or
element) `Al` by type `Mgo`, at least `--min-distance` angstrom apart;
`--seed` makes it repeatable. OUTDIR gets `min.itp` (the mineral molecule,
`MIN`), `conf.gro` (with the box), `topol.top`, `minff.json` (atoms, counts
per type, total charge, `untyped_atoms`, `types_missing_from_ff`, variant),
and a copy of `min.ff/` so the directory runs on any machine. For
`--variant tminff` also `min_bonded.itp`.

**Pieces.** `ecce_minerals.py` (derived from atomipy) assigns types by nearest neighbours and computes the
oxygen charges for the particular structure (so an Al-to-Mg substitution
changes the oxygens around it); its `write_itp` writes the bonds and
angles, with the angle constant `--angle-k` written into every O-M-O
angle. `topol.top` then selects the parameters the way min.ff expects:

* GMINFF: `#define MINFF_k<k>` and `#include "min.ff/forcefield.itp"`.
* TMINFF: `#define <Mineral>` and `#define MINFF_k<k>`, and the tailored
  `min.ff/ffnonbonded_tminff.itp` in place of the general file that
  `forcefield.itp` includes. `ffbonded.itp` lists bond and angle types a
  single mineral block does not define, which `grompp` rejects, so
  `min_bonded.itp` is `ffbonded.itp` restricted to the types of the block.
* both: the water model's `-D` name (`OPC3`) and its ion set
  (`OPC3_HFE_LM`), then `ions.itp` and the water `.itp`.

These are `#define`s in the topology, not `define =` in the `.mdp`, so the
`.mdp` need not know the variant. **The `.mdp` does need
`periodic-molecules = yes`**: the mineral is one molecule bonded across the
box, and without it `mdrun` stops with "inconsistent shifts" / a domain
decomposition error.

**min.ff is bundled** (`third_party/`, installed to `data/minff/min.ff` of the
client package; version in `third_party/README.md`) and the typing is ECCE's
own (`scripts/ecce_minerals.py`, Python's standard library), so the MINFF route
needs nothing installed or downloaded. Only `.cif` unit cells need
`python3-gemmi`, which the Debian client package depends on. `ECCE_MINFF_DIR`
(a minff checkout) overrides the bundled min.ff; with neither present the
script says the installation is incomplete.
`minff_topology.py fetch` downloads the pinned minff commit (`MINFF_COMMIT`)
into `~/.cache/ecce/minff/<commit>`; only the tests use it, for minff's
example systems.

**Tests**: `tests/minff/run_tests.py` (ctest `minff`; exit 77 = skipped
without `gmx` or network for the example systems). It builds kaolinite (GMINFF,
k=500), the montmorillonite layer of the authors' hydrated example
`Systems/conf/preem27.gro` (TMINFF; `UC_conf` has none) and pyrophyllite
with 4 Al-to-Mg substitutions. Types, charges and total charge are compared
with atomipy's own pipeline run directly (`oracle.py`), the montmorillonite
also with the authors' MATLAB-made `Systems/itp/min27.itp`; each system
then goes through `grompp` and 200 steepest-descent steps, and the
potential energy must be finite and lower at the end. Charged systems
(montmorillonite -48, substituted pyrophyllite -4) give grompp's net-charge
warning, which the test allows (counter-ions are a later step).
`minerals_test.py` (ctest `minff_minerals`, `minff_minerals_no_numpy`) compares
154 structures with atomipy; `topology_test.py` (`minff_minerals_topology`)
checks the bonds and angles by themselves: every angle's outer atoms are bonded
to its middle atom, and the numbers per cell do not depend on the order of the
atoms or the choice of the cell's axes.

* **Linux:** `apt install gromacs python3-numpy python3-tqdm python3-gemmi`
  (numpy and tqdm for atomipy, which only the tests use),
  then `python3 tests/minff/run_tests.py` or `ctest -R minff` from a build
  (the bundled atomipy in `third_party/` is used from a source tree).
* **macOS, Windows:** `minff_topology.py` runs on the Python of the package;
  `.cif` files are read where that Python has gemmi.

## Step 2 (scripts, task and editor built): Prepare

What exists so far is the part that runs, the resource type and the editor:

* `gromacs_md_prepare` ("New GROMACS MD Prepare...", first in a GROMACS
  study's list, a root task like NWChem's) in both resource descriptors;
  its tool `GMXPrepare` (`./gmxprepare`, "GROMACS MD Prepare Editor") opens
  the editor, one page on `MDEdBase` (`src/apps/gmxprepare`,
  `GromacsPreparePanel`): source (protein), structure (the Builder's or a PDB
  file stored as `.gmxpdb`), force field and the water models it offers
  (a static table of the 15 force fields of GROMACS 2025.2, plus "Other
  (GMXLIB)"), ignore hydrogens, merge chains (both on), box type and
  distance (dodecahedron, 1.0 nm), salt concentration (0.15 mol/L, 0 =
  neutralise only) and the ions.  Save writes `gromacs.gmxprep` through
  `md.gmxprep`. `GROMACS.edml` declares `gromacs.gmxprep` as a second
  primary input; the source structure is stored as `<name>.gmxpdb`.
* The recipe's task model is `GromacsPrepareModel` /
  `GromacsPrepareModelXMLizer` (`TaskJob::getSerializer`); `md.gmxprep`
  reads that XML or `KEY=value` lines.
* A finished Prepare stores `<sys>.gmxtop`, `<sys>_<calc>.gro`, `posre.itp`,
  any `topol_*.itp` and `chemsys.pdb`; the tasks after it need nothing
  attached (see `docs/claude/codereg/gromacs-prepare-outputs-come-back-*`).
  They run grompp with `-maxwarn 1` for a GROMOS topology.
* `scripts/parsers/md.gmxprep` writes the recipe `gromacs.gmxprep`
  (`KEY=value`: `SOURCE FF WATER HIS IGNH MERGE BOX DIST CONC PNAME NNAME`)
  from the task model XML or `KEY=value` lines on stdin and checks every
  value; `HIS` is `auto` only.
* `gensub`, for an input ending in `.gmxprep`, runs pdb2gmx (protein source,
  from a `*.gmxpdb` or `<system>.pdb`), editconf, solvate with the box that
  matches the water model, and grompp + genion (`CONC=0` neutralises only),
  announcing `ECCE-PREPARE step k/4` in the output file; a failing step puts
  gmx's output there and the job fails. It leaves `<system>_<calc>.gro`,
  `<system>.gmxtop`, `posre.itp` and `chemsys.pdb`.
* `gromacs.launchpp` runs pdb2gmx alone at launch and stops with its message.
* A failed gmx tool's `Fatal error:` text is the reason the Organizer shows
  (`JobFailureReason.H`).
* `tests/gromacs_md/run_tests.py` runs Trp-cage (PDB 1L2Y) through all of it
  and on into an Optimize task.

* Results (piece 4): the Organizer's Progress box shows a *Prepare* stage
  (steps pdb2gmx, box, solvate, ions) and, when complete, a summary (atoms,
  protein residues, waters, ions added, net charge before and after, box);
  the same numbers are the `Process` properties `NATOMS NRESIDUES NWATERS
  NIONSPOS NIONSNEG SYSCHARGE0 SYSCHARGE BOXA..BOXGAMMA` (Run Statistics in the
  Viewer). `gensub` takes them from gmx's own output; `gromacs.desc` reads them.

**MINFF source.** `SOURCE=minff` (editor: *Mineral (MINFF)*): the editor's
Build button runs `minff_topology.py` on the client and stores `conf.gmxmin`,
`topol.gmxmin` and the includes (`min.itp`, `min.ff__SLASH__...`) in the task;
`gensub` skips pdb2gmx, optionally lengthens the cell's c axis by `DIST` nm
(0 = keep the cell), solvates and neutralises with `PNAME` of charge `PQ`
(MINFF's ions.itp names). Details and traps:
`docs/claude/codereg/gromacs-prepare-minff-source-traps.md`. Tests:
`tests/minff/prepare_tests.py` (ctest `minff_prepare`) and the MINFF section of
`tests/launch/gromacs_prepare_test.py`.

Not done: a restrain-protein (POSRES) switch in the Equilibrate editor, histidine states other than pdb2gmx's own choice, ligands (acpype), and everything listed below that is not these scripts and the task.

Everything above takes a system as given. A Prepare task would build one
and, like NWChem's, be the first task of a study (`RootTask`) and the
provider of the topology and structure the tasks after it find through the
same search the Inputs tab uses today (`TOPOLOGY_OUTPUT`, `RESTART_OUTPUT`
on an earlier task). It needs:

* the Prepare editor (`src/apps/mdprepare` is 8400 lines
  around NWChem's segment model and is not the thing to extend: a small
  GROMACS-only editor over these steps is);
* `pdb2gmx` with a **force-field picker**: the installed force fields are
  the directories `share/gromacs/top/*.ff` (15 with 2025.2; `GMXLIB`
  adds more), each with a `forcefield.doc` title line, and a water model
  chosen from that force field's `watermodels.dat`;
* `editconf` (box type and distance), `solvate`, `genion` (a neutralising
  concentration, which runs `grompp` first and needs a replacement
  group), each as a step with its output shown, and a place to keep the
  intermediate `.gro`, `.top` and `.itp`;
* the topology's `#include`s of force-field files: those resolve against
  GROMACS's own `GMXLIB`, so only user-written `.itp` files are attached;
  a force field kept outside `GMXLIB` is a directory and needs the
  Inputs tab to take a folder;
* position restraints and index groups for fixed atoms and for
  temperature-coupling groups other than `System`, with the Constraints
  panel growing a selection that writes an index file;
* the trajectory: `traj.xtc` is written and left in the run directory.
  Showing it in the Builder means a GROMACS reader beside
  `TrajectoryReaderNWChem` and `TrajectoryReaderXyz` and a way for the
  panel to find the file; the multi-frame `.gro` that
  `gmx trjconv -o traj.gro` writes is the cheapest source (it is text,
  and `GromacsStructure` already reads a frame of it).
