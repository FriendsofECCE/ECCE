---
type: map
title: "Elastic constants: strained cells in the LAMMPS deck, one analysis in md_elastic.py (#1484)"
area: codereg
paths: ["scripts/parsers/md_elastic.py", "scripts/parsers/lammps_elastic.py", "scripts/parsers/lammps.elastic", "scripts/parsers/ai.lammps", "scripts/ecce_gmxanalysis.py", "tests/lammps/elastic_test.py"]
issues: [1484]
---
- **Debian's lmp has no `compute born/matrix`** (EXTRA-COMPUTE is not built in), so stress against strain is used at 0 K and in NVT.
- **The rows are in the output** (`ecce-elastic STATE vol pe pxx pyy pzz pyz pxz pxy`, Voigt order, not LAMMPS'), so a stored
  calculation can be analysed again. The job script greps them to `ecce-parse-elastic.txt`.
- **Each cell is set from the first one**, not from the one before: errors do not add up.
- **The cell must be made triclinic before the dump**, and the dump is closed before the strained minimisations: they are not part of the
  trajectory. Their table has 5 columns, which lammps.desc leaves out of the properties.
- **The strained minimisations use energy tolerance 0 and a force tolerance of 1e-6**: with the usual 1e-8 on the energy the C44 of
  silicon (atoms move inside the cell) came out 3 % too low and not symmetric.
- **box/relax stops short of its minimum**: it is run three times.
- `Si.tersoff` is Si(B) of PRB 37, 6991 with C44 = 10.3 GPa, not Si(C) with 69.
