---
type: pitfall
title: "An importer's setting reaches the calculation only through the fixed key list in DavCalculation"
area: codereg
paths: ["scripts/parsers/ECCE-QM.expt", "src/dsm/edsiimpl/DavCalculation.C", "tests/importcode/import_setup_test.py"]
issues: [1110, 1374]
---
`ECCE-QM.expt` wrote `ES.Theory.ECCEQM.Unrestricted` and
`DavCalculation::processImportParameters` dropped it without a message,
because the key was not in its list: a copy of an imported UKS run asked for
ROKS. A new `.param` key needs an entry there, with the editor's widget type.

The ECCE-QM output echoes method, dispersion, solvent, charge schemes, Raman
and IVO. The `irc_*`, `ts_*`, `point_orbitals` and `localise` choices are only
in the deck, read from `<root>.qmin` beside the output when its run type agrees.
Not restored: scan and constraint blocks, and the start structure (the output's
`atoms` block is the last geometry, so for an IRC the end of the path, not the
transition state; a copy needs the TS structure put back before it runs).

`import_setup` compares the deck `ecce-series` makes from an imported run with
the deck of the original run; add a case there for each new setting.
