---
type: pitfall
title: "The checker's vocabulary needs the words a generator passes through, not only its literals"
area: codereg
section: "The input checker (`scripts/parsers/verifyinput`, #148)"
paths: ["tools/verify/build_vocabulary.py", "data/client/config/verify/Gaussian-16.words", "tests/verify"]
issues: [148]
---
`build_vocabulary.py` harvests quoted literals from `ai.<code>`, the
`.tpl` and the basis writer. Words that reach a deck from elsewhere
were missing, and an unedited ECCE deck then got "ECCE would not have
written ..." (UNSURE): a point group in the two-digit spelling
ai.gauss16 writes (`PG=D02H`), the solvent model and solvent
(`SCRF=(SMD,Solvent=Acetonitrile)`), and theory names written as the
.edml names them (`RPM6`, `RMP4SDQ`, `RCCSD`). `PASSED_THROUGH` in the
script names those sources per code; a new dialog combo whose choice
goes into the deck unchanged belongs there too. The completeness test
in `tests/verify` covers only the fixtures it lists by prefix.
