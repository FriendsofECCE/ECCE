---
type: pitfall
title: "The cutoff in the head of a .UPF file is not the tested one (#349)"
area: codereg
paths: ["scripts/parsers/qe_sssp.py", "scripts/parsers/qe_check.py", "scripts/parsers/ai.qe", "scripts/parsers/pw_grid.py"]
issues: [349]
---
Of the 103 SSSP 1.3 files Debian packages, most name no cutoff, and the others are off both ways:
Si 44 Ry (tested 30), Mg 13 (30), Cu 45 (90), Fe 64 (90), H 46 (60). `suggestedCutoff()` therefore
looks in `qe_sssp.py` first, by file name; the checksums of all 103 files matched the published table.
A new SSSP version needs a new table.

Automatic is recognised by the numbers it replaces: the dialogs reset them to 4 4 4, no offset, 30 Ry,
and the generators take any other number as given by hand. Change a default in the dialog and in the
generator together. `OrbitalGuess.C` writes -1 for a recommended cutoff, as the stored 30 is a placeholder.

The 20 angstrom for insulators rests on one measured point (silicon, cube of 8, 4 x 4 x 4: 0.2 mRy per
atom from 8 x 8 x 8) and a tight-binding model scaled to it (2-atom cell: 7 x 7 x 7 about 0.4, 6 x 6 x 6
about 1). The 50 for metals is not measured here.
