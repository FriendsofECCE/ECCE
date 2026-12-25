---
type: map
title: "What the Progress box shows per code and run type, and which run types still show nothing (#970)"
area: codereg
section: "Getting a calculation set up (the \"code registration\" system)"
paths: ["scripts/parsers/mlp.desc", "scripts/parsers/orca.desc", "scripts/parsers/gaussian-16.desc", "scripts/parsers/xtb.desc", "scripts/parsers/cp2k.desc", "scripts/ecce-confsearch", "scripts/ecce-mlp", "src/mlp/main.cpp", "src/util/genutil/JobProgress.C", "tests/progress/codes_test.py"]
issues: [970, 284]
---
"Time left" needs `point=k/n` (the monitor's clock); an optimisation has no
total, so it never has one. The registry test only counts entries per code,
not per run type, so a run type without any is not caught by it.

| Code | Energy | Optimisation, TS | Frequencies | IRC, scan, path | MD |
|---|---|---|---|---|---|
| ECCE-QM | SCF cycle | step, forces | yes | point k of n | - |
| ORCA | SCF cycle | step, forces; NEB iteration | perturbation or point k of n | IRC point of the limit per direction, time left, forces; scan point | - |
| Gaussian 16 | SCF cycle | step, forces | CPHF iteration, no total | IRC point of the limit per direction, time left; scan point | - |
| NWChem | SCF cycle | step, forces | analytic: iteration; numerical: nothing | - | Car-Parrinello: nothing |
| xTB | SCF cycle | step, gradient | "numerical Hessian" and xTB's own estimate; modes at the end | simple conformer search: sample k of n | the first line and the end only |
| CREST | stages, MTD k of n | - | - | - | - |
| MOPAC | converged | step, gradient | step k of n | - | - |
| CP2K | SCF cycle | step, forces; NEB step and band energy | - | - | - |
| Quantum ESPRESSO | SCF cycle | step, forces | - | bands: k-point | step k of n |
| ECCE-PW | SCF cycle | step, forces | - | - | - |
| GROMACS | - | step, force | - | umbrella windows done of n | step k of n, time left |
| LAMMPS | - | step k of n | - | - | step k of n, time left |
| ECCE-MD | - | step, force | - | - | step k of n, time left |
| MLP | running, energy | step, force | displacement k of n, time left | - | step k of n, time left |
| Vina | bar of the search | - | - | - | - |

Nothing at all: xTB docking (aISS), NWChem MD, NWChem Car-Parrinello.

- **MLP** loads its model for up to minutes before the first output line, so
  the driver prints "Loading the model" first; the `load` stage is drawn only
  while it lasts.
- **IRC** limits are per direction. The count is set to 0 at the start of a
  direction, which also restarts the monitor's clock; else the time left of the
  second direction would include the first.
- **ORCA** repeats the IRC rows in the path summary, so `{irc}` is switched off
  there.
- **CP2K**'s band energy is a sum over the images, sent as `eband`, not `energy`.
