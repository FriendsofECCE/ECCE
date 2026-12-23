---
type: pitfall
title: "A File= entry naming the code's standard output reads the imported output; other File= names are only looked for beside it"
area: codereg
paths: [scripts/eccejobmonitor, scripts/eccejobmonitor.pl, src/comm/commxt/Launch.C, scripts/parsers/orca.desc, scripts/parsers/gaussian-16.desc, scripts/parsers/cp2k.desc, scripts/parsers/nwchem.desc]
issues: [576, 549]
---
- An imported output has its own name (`na_4_2_orca.out`), so `File=orca.orcaout`
  found nothing and the results were left out without a message in the program.
- For an import `Launch.C` writes `standardOutputNames` (every
  `<Output type="primary">` name of the code's `.edml`) to the monitor's
  configuration; `ImportedOutput` in both monitors then sends `jobOutputFile2`
  (NWChem's stdout beside the `ecce_print` trace) or `jobOutputFile`.
- So a `File=` name for the standard output must be the `.edml`'s primary name,
  or imports silently miss its results.
- Other names (a cube, `mopac.mgf`, an IRC trajectory) still go through
  `ImportSibling`.
- `tests/parsers/import_sibling_test.py` checks both monitors.
