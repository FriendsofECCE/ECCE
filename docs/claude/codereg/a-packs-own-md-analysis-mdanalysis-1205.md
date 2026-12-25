---
type: map
title: "An analysis of GROMACS runs from a pack: parsers/<name>.mdanalysis and its module (#1205, #1208)"
area: codereg
paths: ["packs/MARTINI/parsers/martini.mdanalysis", "packs/MARTINI/parsers/martini_membrane.py", "scripts/ecce_gmxanalysis.py", "src/apps/mdanalysis/mdanalysis.C", "src/apps/builder/GmxAnalysisPanel.C", "tests/martini/analysis_test.py"]
issues: [1205, 1208]
---
- `key`, `label`, `module`; the module has `chosen`, `offered`, `result`
  (format: `docs/adding-a-code.md`). No C++ names the analysis: `groups` returns `offers`,
  and `GmxAnalysisPanel::addOffers` appends them to the list.
- **It can be missing without a message.** `offers()` swallows errors, so that a run keeps
  ECCE's own analyses; a key that ECCE has already, or a file without all three lines, is
  skipped. Run `ecce-gmxanalysis CALC <key>` to see the reason.
- An installed ECCE has `ecce_codefiles.py` in `scripts/`, not beside `bin/ecce-gmxanalysis`:
  `pack_parsers` adds that folder. Without it no pack is found, only in an install.
- Coordinates come from `mdanalysis --heights`: z of the chosen atoms only, frame by frame.
  Atom names come from `ecce_pp.top`; gmx is started only if that file is missing.
- `--begin` is ps, the panel's field for these analyses is ns. The start the module chose is
  shown in the field but not sent back.
- `result` returns all frames; `do_pack` makes the averages from `begin` on.
- A sterol counts as a lipid in the area per lipid; papers use both ways of counting.
