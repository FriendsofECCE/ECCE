---
type: pitfall
title: "A GEOMTRACE block whose size lacks the leading frame count (\"N 3\" instead of \"1 N 3\") is refused without a word (Psi4, #1052)"
area: codereg
paths: ["src/dsm/edsiimpl/PropertyInterpreter.C", "packs/Psi4/parsers/psi4.results", "tests/packs/psi4_pack_test.py", "data/client/config/properties", "tests/parsers/propsize_test.py", "scripts/parsers/nwchem.egradvec"]
issues: [1052]
---
`PropertyInterpreter::processSize()` refuses an entry whose `size:` line has
fewer numbers than its class in `data/client/config/properties` has
dimensions: 3 for `PropTSVecTable` (GEOMTRACE, LATTICEVEC), `PropTSTable` and
`PropVecTable` (VIB); 2 for `PropTable` (EGRADVEC); 1 for the vectors. Nothing
is logged and the job ends normally; the calculation simply has no such
property. Psi4's `psi4.results` wrote GEOMTRACE like EGRADVEC (`size: 3 3`), so
a launched optimisation stored TEVEC and EGRADVEC but no GEOMTRACE.

A parser test that only reads the numbers between `values:` and `units:` does
not see this. `tests/packs/psi4_pack_test.py` now checks every block's size
against the class's dimension count; a new pack's parse test should do the
same. Write a trace frame as `size: 1 <atoms> 3` with element symbols as row
labels, as `cp2k.geomtrace` does.

`tests/parsers/propsize_test.py` (ctest `parsers_propsize`) does this for every
shipped fixture and every .desc, the packs' included; it also found NWChem's
TGRADCPVEC (same shape, since the Perl original).
