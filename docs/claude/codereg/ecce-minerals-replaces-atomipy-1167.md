---
type: pitfall
title: "Minerals are typed by scripts/ecce_minerals.py, not atomipy: where the two differ on purpose, and what must not be 'cleaned up'"
area: codereg
paths: [scripts/ecce_minerals.py, scripts/minff_topology.py, tests/minff/minerals_test.py, tests/minff/topology_test.py, tests/minff/atomipy_backend.py, third_party/python/atomipy]
issues: [1167, 363]
---
`ecce_minerals.py` is the part of atomipy 1.1 that `minff_topology.py` uses,
without numpy. atomipy stays in `third_party/python` for the tests and is not
installed; its MIT notice is in the header of `ecce_minerals.py` and must stay.

Repaired, so different from atomipy:
- **Numbers from 1, always.** atomipy adds 1 only if atom 0 is the first atom of
  some bond (or angle). With an unbonded first atom (interlayer K) every bond and
  angle was one atom off and an O-H bond was lost; types and charges were right,
  so nothing warned, except at times a false "bonded to its own periodic image".
- **Images in oblique cells** are counted from the reciprocal vectors. atomipy
  takes the columns instead of the rows of the inverse matrix (brucite with
  gamma 150, periclase with c - 2a: bonds missing).
- **An atom several cells away** in a rectangular box is folded back as often as
  needed; atomipy does it once.

Kept as atomipy has it; `minerals_test.py` fails if it is "corrected":
- single precision (`_f32`) in distances and angles, and the order in which
  neighbours are found: sums over neighbours decide the last digit of a charge;
- scandium is read as silicon.

Two tests, two purposes. `minerals_test.py` compares with atomipy; the cases of
`ONE_OFF` must differ, by exactly the one-off numbers. `topology_test.py` knows
nothing of atomipy: it searches all periodic images itself. A new kind of
structure belongs in the second one. Bit equality with atomipy is impossible:
its own angles change by 0.01 degrees with the processor.

In a cell only one unit wide an atom can be bonded to two images of one
neighbour; bonds and angles are then listed more than once, which is right for
the count but no topology to run: repeat the cell.

**Equilibrium angles are per angle, from the structure, on purpose (#363).** The
MINFF authors' README says so, and their own `min27.itp` agrees with ours within
0.01 degrees for all 11232 angles. Do not average them per type: cis and trans
O-M-O share a type. Reading the same cell from a .gro (0.001 nm) instead of the
PDB (0.001 A) already moves single angles by up to 0.4 degrees.
