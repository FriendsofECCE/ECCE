---
type: pitfall
title: "GROMACS energy files (.edr) are read by mdanalysis --edr: precision is not stored, averages come from sums, blocks must be passed over"
area: codereg
paths: [src/util/mdanalysis/MdEnergy.C, include/util/MdEnergy.H, src/apps/mdanalysis/mdanalysis.C, scripts/ecce_gmxanalysis.py, tests/mdanalysis/energy_test.py]
issues: [1146]
---
- The file does not say its precision. Only the first frame does: its size field
  is 4 x terms x 4 or 8, and the leading -2e10 is a float or a double. Time and
  time step are doubles in both.
- `gmx energy` averages over every step whose energy was summed between the
  frames, not over the frames. The mean of the plotted points is another number.
  If one frame has no sums, all averages are over the frames. The first frame
  used always counts as one point.
- Version 1 keeps sums over the whole run; they are turned into sums per frame.
- Free energy, AWH and restraint data follow the energies as typed blocks; a char
  takes four bytes, a string has its length twice. gmx 2025 crashes on string blocks.
- Before version 4 blocks have no type: gmx reads them in the precision it was
  built with, so use `gmx_d` to check an old double precision file.
- A frame without blocks ends with its last energy: check for the end of the file
  after the energies too, or a cut frame passes with zeros.
- At constant volume the file has no Volume; the viscosity takes the box from
  `traj.xtc`.
