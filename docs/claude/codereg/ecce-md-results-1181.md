---
type: map
title: "ECCE-MD results: sites back to atoms by comments in the input, columns told by decimals, a stopped run (#1181)"
area: codereg
paths: ["scripts/parsers/eccemd.desc", "scripts/parsers/eccemd.thermo", "scripts/parsers/eccemd.geomtrace", "scripts/parsers/eccemd.end", "scripts/parsers/eccemd_job.py", "scripts/parsers/ai.eccemd", "src/md/main.cpp", "src/md/output.cpp", "tests/md/ecce_results_test.py"]
issues: [1181]
---
- **Keys and units are those of `gromacs.energy`.** Volume and density are
  stored for constant pressure only.
- **A table row does not name its columns.** `eccemd.thermo` knows the pressure
  by its four decimals (the conserved quantity has six): a change of the formats
  in `output.cpp` must be made there too.
- **Sites are not atoms.** `ai.eccemd` writes `# ecce-atom` and `# ecce-copies`
  comments, the job script puts the input before the frames, and
  `eccemd.geomtrace` returns the atoms in the structure's order, copy after copy
  in a filled box. An input without those lines gives no frames.
- **Hydrogens on united-atom carbons are placed, not simulated**, with the
  structure's shape. No analysis may use them (RDF, speeds, diffusion).
- **Stopped inside a frame**: that frame is left out. The job script must reach
  its end to thin the frames, so a job whose script is killed has energies only.
- **Continued run**: steps and times go on; "last step" in the output gives the
  Progress box its end.
- The Viewer does not draw the box of a filled run: its structure has no
  lattice and `GTStepCmd` makes none, though LATTICEVEC is stored.
