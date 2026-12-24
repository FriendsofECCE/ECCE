---
type: map
title: "Thermal conductivity: heat-flux fluctuations or a temperature gradient (#1484)"
area: codereg
paths: ["scripts/parsers/md_heat.py", "scripts/parsers/lammps_heat.py", "scripts/parsers/lammps.heat", "src/util/mdanalysis/MdViscosity.C", "tests/lammps/heat_test.py"]
issues: [1484]
---
- **One Green-Kubo integral** for viscosity and thermal conductivity (`greenKubo` in MdViscosity.C).
- **`compute centroid/stress/atom` takes no many-body potential and no kspace**, and `compute stress/atom` is wrong for angles and
  constraints: ai.lammps refuses those and names the gradient.
- **`fix thermal/conductivity` can be read only at its own steps**, so the rows come at a multiple of the exchange interval;
  `fix ave/chunk` must be defined before it. The first row after a start at an odd step has temperatures of 0.
- **MD Summary has the gradient's value only**: the fluxes are megabytes and their integral needs `mdanalysis`.
