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
- **A filled box is stored at launch** through `ecce-structure.mvm`
  (`eccemd.launchpp`, `md_structure.py`, shared with LAMMPS), in the frames'
  order. Only the lattice is like ecce-md's: it draws places and orientations
  itself. The calculation then has a cell, so `Copies` no longer counts when
  its input is generated again.
- **No bonds means no `bond_list:`** in that file: `Fragment::restoreMVM` took an
  empty list for a damaged file, so a box of argon was refused at Launch
  ("could not be stored"). It now reads one after `num_bonds: 0`.
- **Hydrogens on united-atom carbons are placed, not simulated**, with the
  structure's shape. No analysis may use them (RDF, speeds, diffusion).
- **Stopped inside a frame**: that frame is left out. The job script must reach
  its end to thin the frames, so a job whose script is killed has energies only.
- **Continued run**: steps and times go on; "last step" in the output gives the
  Progress box its end.
- The box of a filled run is `SGContainer::setFrameBox`, not a lattice: see
  `wx-viewer/md-box-is-not-a-lattice-1181.md`.
- **Import** (`ECCE-MD.expt`): `eccemd.mdout` has no coordinates and not the whole
  setup, so the input and the frames must be in its folder. ECCE runs an importer
  in a temporary folder with a link to the output only: the importer follows it
  and links `ecce-parse-traj.txt` and `ecce-parse-md.txt` there for the parser. An
  `sftp://` file is staged alone and is refused with a message.
