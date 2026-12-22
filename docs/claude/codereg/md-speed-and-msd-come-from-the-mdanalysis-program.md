---
type: map
title: "Speed Distribution and Displacement panels read MDSPEED/MDMSD, written by the mdanalysis program into ecce-parse-md.txt, in the job script and on import"
area: codereg
paths: [scripts/gensub, tests/launch/gromacs_md_analysis_test.py, include/util/MdAnalysis.H, include/util/MdTrajectory.H, include/util/MdTopology.H, include/util/MdRmsf.H, include/util/MdHbond.H, tests/mdanalysis/hbond_oracle.py, scripts/ecce_gmxanalysis.py, src/apps/builder/GmxAnalysisPanel.C, tests/mdanalysis/rmsf_oracle.py, src/util/mdanalysis, src/apps/mdanalysis/mdanalysis.C, src/apps/builder/MdAnalysisPanels.C, scripts/parsers/gromacs.md, scripts/parsers/gromacs.desc, src/apps/organizer/GromacsImport.C, tests/mdanalysis, tests/apps/md_analysis_panels_test.py, data/client/examples/genchem]
issues: [877, 822, 1485]
---
- ECCE had no trajectory reader (GEOMTRACE is a text file of <= 100 frames
  that gensub cuts with gmx). `MdTrajectoryReader` reads .trr (float or
  double) and .xtc (the compressed coder, ported to C++) natively; the
  result was checked frame by frame through D against `gmx msd`
  (`tests/mdanalysis/gmx_oracle.py`, set `ECCE_MD_RESULTS`).
- The analysis is not done in the panel: `ecce-mdanalysis` (bin/) writes
  `ecce-parse-md.txt` (`ECCE-MDSPEED`/`ECCE-MDMSD` records without blanks);
  `gromacs.md` turns them into the PropVecString keys MDSPEED and MDMSD
  (`gromacs.desc`, File= parse like the pull and trajectory files);
  `GromacsImport.C` stages the file by name.
- Every dynamics job runs it after mdrun (gensub `gromacsMdAnalysis`):
  `$ECCE_HOME/bin/mdanalysis` (client's path, so only where ECCE is
  installed at that path; else `ECCE_MDANALYSIS`, `ecce-mdanalysis` on PATH,
  else a log line). The topology is grompp's `-pp ecce_pp.top`: the reader
  follows only relative `#include`s and ignores `#ifdef`, so a raw
  `topol.top` with `oplsaa.ff/...` has no atoms. No velocities (`nstvout`
  0) gives the MDSPEED record `none`: decodeSpeed fails on it and the Speed
  panel shows its "No velocities were saved" text instead of not appearing.
  An import without the file runs the same (`analyseTask`, grompp -pp when
  gmx is found and the task has a start .gro).
- Speeds need velocities (`nstvout`), the MSD positions; the MSD unwraps
  molecule centres by the nearest-image step between frames, so frames
  must be closer than half a box over the fastest speed (He at 1 ps in a
  12.7 nm box is fine, 4 ps would not be).
- **Folded paths (#1485)**: a type is `folded` when over 0.5 % of its nearest-image
  steps exceed 0.4 of the box edge along an axis (0.1 % if rms speed x interval also
  exceeds half the edge). Speed alone is no sign: in a liquid it covers the box in
  10 ps and the molecules stay. Only then the MDMSD record has a 5th field
  (share, interval, edge, flight), which an older ECCE refuses. ecce-md writes three
  integers after the velocities, the box lengths crossed by the molecule; readers by
  column ignore them, `displacement()` uses their change between frames, as the sum
  times a fluctuating box would add noise in NPT.
- Atoms of equal mass form one speed curve, labelled by element
  (`elementForMass`), else by atom type. The topology reader skips
  `#include` files it cannot find; only an atom with no mass on its
  [ atoms ] line then fails.
- MDMSD/GEOMTRACE of a long run arrive minutes after the energies: file-parse-properties-are-stored-last.md.
- The General Chemistry example set ships 26 trajectory frames per run plus
  the precomputed `ecce-parse-md.txt`, not the .xtc/.trr (up to 122 MB).
- RMSF (#822) is `mdanalysis --rmsf`, called by `ecce-gmxanalysis rmsf`: gmx
  only makes the molecules whole (`trjconv -pbc whole`, all frames, whatever
  `--begin` is, because a molecule is followed across the box edge from the
  starting structure). gmx rmsf does not follow molecules, so compare with it
  on a group within one molecule only; it also fits on the reference as it
  stands in the .tpr, so a molecule cut there gives wrong values. `trjconv`
  crashes without a message on a .g96 (2025.2); `convert-trj` reads it. Its -res value is the mass-weighted
  root mean square, not the mean of the atoms' RMSF.
- Hydrogen bonds (#822) are `mdanalysis --hbonds`, called by
  `ecce-gmxanalysis hbond`; gmx only dumps the topology, whose bonds,
  constraints and SETTLEs tell which hydrogens a donor has. A liquid has
  millions of different pairs: over `maxPairs` the trajectory is read again for
  the remaining hydrogens (the table stays exact), over `maxSamples` C(t) is
  taken over every 2nd, 4th... hydrogen. The lifetime is intermittent and the
  1/e time; not the number `gmx hbond-legacy` fits. The oracle needs the
  `gmx hbond` of GROMACS 2024 or later (`-hbr`, `-pf`).
- `GmxAnalysisPanel` is a `VizPropertyPanel` for the RMSF colours only:
  `drawsInViewer()` is false, so it takes viewer focus when its box is ticked
  and not when it is opened or clicked.
