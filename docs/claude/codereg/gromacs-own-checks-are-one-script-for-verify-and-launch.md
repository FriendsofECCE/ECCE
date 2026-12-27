---
type: map
title: "GROMACS checks that need no GROMACS: gmx_check.py, called only by gromacs.launchpp, for Launch (-p) and Verify (-c)"
area: codereg
paths: [scripts/parsers/gmx_check.py, scripts/parsers/gromacs.launchpp, scripts/parsers/gmx_beads.py, scripts/parsers/gromacs.mkndx, src/wxgui/mdtools/MDEdBase.C, src/apps/gmxprepare/GmxPrepare.C, data/client/cap/GROMACS.edml, tests/gromacs_md/input_check_test.py]
issues: [371, 1488]
---
- `<InputChecker>` in the code's .edml names the script; `MDEdBase::checkText`
  runs it with `-c <input file>` in a temporary folder staged as Launch does
  (`GromacsInputsPanel::stage`). `-c` runs the script again with `-p`, so
  Verify cannot say anything else than Launch.
- A finding is (sentence, seen). `seen` means grompp reports it itself: left
  out when grompp ran on this computer.
- Force fields of GROMACS itself are not on a student's computer. Then atom
  counts and charges are not known: count residues, or say nothing. A
  topology of a mineral has no Si-O bonds, so "endless" is unknown for it.
- `gromacs.mkndx` needs molecule sizes for `mol:` groups; without GROMACS's
  files it takes the size of water and ions from the residues of the .gro.
  Before, every pull with a `mol:` group failed to launch from such a computer.
- A test on a computer with GROMACS must hide `/usr/share/gromacs/top` as well
  as `gmx`; `input_check_test.py` does so in a copy of the scripts. Since #1550
  it must also hide ECCE's own copy (`md_forcefield.shipped_library()`,
  `third_party/gromacs-top`), which every client now has.
