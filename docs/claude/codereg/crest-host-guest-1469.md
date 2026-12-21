---
type: pitfall
title: "CREST host and guest (#1469): the split is ecce-docksplit's, the parts are relaxed in gensub, and CREST 3.0.2 cannot hold the host"
area: codereg
section: "Getting a calculation set up (the \"code registration\" system)"
paths: ["scripts/parsers/ai.crest", "scripts/parsers/ai_common.py", "scripts/parsers/crest.conformers", "scripts/gensub", "scripts/codereg/crestruntype.dlg", "scripts/codereg/crestruntype.py", "src/apps/builder/EnsemblePropertyPanel.C", "src/dsm/edsiimpl/ScanPoint.C", "data/client/config/properties"]
issues: [1469]
---
- The guest is chosen as for xtb docking: `Generator.dockSplit` (moved
  from ai.xtb to ai_common) runs `ecce-docksplit --no-residues`, so an
  empty Guest atoms field means the smallest separate molecule. Its note
  still speaks of "the molecule to dock".
- The deck can now have blocks between line 1 and the xyz: `$solvent`
  (QCG) and `$hostguest`. gensub's awk, `verifyinput` and `crest.expt`
  skip every one of them; a new block must be added to all three.
- `crest.conformers` sees one frame at a time, so gensub relaxes the parts
  BEFORE it appends the frames and stamps every frame with a
  `hostguest:` line (parts and energies). HGEINT/HGDEPTH must stay one
  per GEOMTRACE frame; `ScanPoint::ensembleValue` maps a rank to its frame
  through the same energy order as CONFREL.
- The parts are relaxed from the best conformer's geometry, so E int is
  against a host near its bound shape, not the global minimum of the
  free host.
- HGDEPTH samples 400 directions: the sign is reliable, the value is only
  good to ~0.3 Å (a cube 3 Å out gives 3.09 and -2.77).
- CREST 3.0.2 `--cinp`: `atoms: 1-3` aborts ("Error allocating ..." in
  parse_xtbinput.f90), a `force constant=` line segfaults, and
  `atoms: 1,2,3` becomes pairwise distance constraints. So there is no
  "hold the host fixed" option yet.
