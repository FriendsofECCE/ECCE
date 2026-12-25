---
type: map
title: "GROMACS Prepare on a computer without gmx: what runs where, and how good the size estimate of Verify is"
area: codereg
paths: ["scripts/parsers/gromacs.launchpp", "scripts/parsers/gmx_check.py", "scripts/parsers/gromacs.remotecheck", "src/dsm/chemistry/GromacsIncludes.C", "src/apps/organizer/GromacsImport.C"]
issues: [1146]
---
- No window calls gmx for a Prepare. Only `gromacs.launchpp` (else the check on the machine), the import of a run
  (`grompp -pp`, else `ecce_pp.top` or the plain topology) and MD Analysis (charge density, old runs) look for it.
- `gmx_check.prepare_size` against gmx (Trp-cage, 196 and 306 residues, four box types): edge within 0.1 nm, waters
  within 2 %, charge exact when histidines are neutral. `editconf -d` takes the longest distance between two
  atoms for every box but the triclinic one, hydrogens included.
- `GromacsIncludes` names the force fields GROMACS brings. Without the list, attaching a protein topology on such a
  computer said "Not found" for files the compute machine has. `gmx_check.OWN_FF` is the same list for the checks.
