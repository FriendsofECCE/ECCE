---
type: rule
title: "A pack that grows: new LAMMPS theories live in the LAMMPS pack; potential files are named in the manifest, never carried (#475, #1177)"
area: codereg
section: "Code packs"
paths: ["packs/LAMMPS/pack.txt", "packs/LAMMPS/examples", "src/apps/organizer/CalcMgr.C", "tools/packs/build_pack.py", "scripts/parsers/lammps_potentials.json", "scripts/parsers/lammps_job.py"]
issues: [475, 1177, 1481]
---
**Decision: one LAMMPS pack; no extension packs.** A reactive, metal or
machine-learned potential is a theory of the same code: one generator, job step,
log parser and dialog pair. An extension pack would have to patch those files,
or need a hook in each, plus a rule for which versions fit together, for a pack
of a few hundred lines. The large, separately licensed part is the data, so
the data is what stays outside.

**Data files are referred to, not shipped.** Two sources only:
- *LAMMPS's own*: `parsers/lammps_potentials.json` lists each file with its
  elements, use, source (the paper), licence, origin and LAMMPS package. The
  dialog offers the list and the generator checks the elements from it, so both
  work on a machine without LAMMPS. The deck names the file; `lammps_job.py`
  finds it on the compute host (`LAMMPS_POTENTIALS`, `../share/lammps/potentials`
  beside `lmp`, `/usr/share`, `/usr/local/share`) and copies it to the run directory.
- *The user's file*: read and checked on the user's machine and put into the
  deck between `# ecce-file begin NAME` and `# ecce-file end`. Nothing has to be
  copied to the host by hand, and the calculation keeps what it was run with.
  A machine-learned model of many MB does not fit this; it needs a staged file.

**Metals (#1481).** `lammps_metals.py` reads the files; `tools/packs/lammps_potentials.py
--write` makes the list and the choices of both dialogs from LAMMPS's folder, so
do not edit those by hand. Traps: eam/alloy and eam/fs differ only in the count
of numbers; `library_2nn.meam` gives every element atomic number 1; the first of
two library entries counts; a deck can name several files, which the job step
tells from element names by the dot; the dialogs do not know the structure's
elements, so the choice is checked when the input is written.

**Manifest.** Done: `potentials <file>` in `pack.txt` names that list;
`build_pack.py` puts it into `manifest.json` as `potentials` and refuses an entry
without file, elements, source, licence, origin or package. `ecce-pack` ignores
keys it does not know, so older ones still install the pack.

Not done:
- `examples <folder>`, below.
- `requires <pack> <version>`: only if a second code needs LAMMPS's files.
  `ecce-pack install` would then refuse with 7 and name the missing pack.

**Examples: in the source only, a user cannot open them from ECCE.**
`packs/LAMMPS/examples/hydrogen-burning` has the input, the text and `results/`,
which `make_example.py --store OUTDIR` thins from a finished run; copper-expansion
has no results stored. The zip and the preinstalled layer leave `examples/` out:
files there would not be found by File > Open Example Calculations. What it takes:
1. *A stored calculation.* `collectExamples()` in `CalcMgr.C` takes a folder with an
   output it can import (`.qmout`, `.eprint`, `.pwout`, `.out`) or a `gromacs-*` run.
   There is no `lammps.expt`, so `stored/` must be a copy of a run launched from ECCE,
   as for Docking (`tools/examples/redo_docking.py`), and `.lmpout` joins the list.
   `results/` here is not such a copy. This is the larger part: a build and a run.
2. *Sets in packs.* `exampleSets()`, `openExampleSet()` and `unpackedExample()` build
   every path from the one folder `examplesDir()`. `ExampleSet` needs its own folder,
   and the scan a new `Ecce::CodeExamples` part (`Ecce.H`, `ecce_codefiles.py`,
   `ecce-pack`, `package_check.py`). Smallest form: the pack brings a whole set with
   its own `set.txt`; topics added to an existing set would need a merge.
3. *The pack.* `examples` in `pack.txt` as an own part of `build_pack.py`, with
   subfolders (the parts so far are flat), and `tests/packs/expected/LAMMPS.files`.
   A set must disappear from the dialog when the pack is removed; calculations
   already copied into the user's Examples project stay.

**A LAMMPS package** (REAXFF, MANYBODY, MEAM) belongs to the program on the
compute host, not to the pack, so installing cannot check it. LAMMPS stops at the
style with "is part of the X package which is not enabled"; the job step takes X
from that line and adds what to do. This works for every package without a list.
Debian's `lmp` (4 Feb 2025) has MANYBODY and MEAM but not REAXFF.

**When to look at this again**: a potential that needs a program of its own
(MACE through ML-IAP needs Python and PyTorch), or a theory kept by somebody
else on another schedule. Then an extension pack with `extends LAMMPS`.
