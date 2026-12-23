---
type: pitfall
title: "SARC exponents of 1e7 and more fuse with ORCA's primitive index"
area: codereg
paths: ["scripts/parsers/wrORCAGBS.py"]
issues: [820]
---
The explicit `%basis` writer prints the index and the exponent in fixed
fields. SARC-ZORA/DKH sets have exponents up to 1.5e8, which fill the
17-character field, so `1` and `46719469.98` read as `146719469.98` and ORCA
stops with "Index number of primitive expected in AddNewGTOs". The writer now
inserts a space from 1e7 on; `tests/orca_epr` checks it. The same sets were
run through ORCA 6.1.1 by name and as explicit blocks and agree to 1e-7 Eh.
