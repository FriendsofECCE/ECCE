---
type: pitfall
title: "A parser byte test that globs fixtures/<code>/*.out changes when anyone adds a fixture"
area: codereg
section: "Pitfalls found more than once (check for siblings)"
paths: ["tests/parsers", "tests/parsers/expected", "tests/parsers/fixtures"]
issues: [868]
---
**The #868 Perl-to-Python byte tests replay every `*.out` in their
fixture directory** (`tests/parsers/mopac_a_bytes_test.py` globs
`fixtures/mopac/*.out`) and compare against answers captured once from
the original Perl in `tests/parsers/expected/*-bytes.json`. A fixture
added for a *different* parser group of the same code becomes new cases
in this test too, and the test fails on the case count, not on any
parser. Seen when MOPAC part B's `ch4_force_bytes.out` met part A's test.

When adding a fixture to a code's directory, rerun every
`*_bytes_test.py` for that code. If one fails on the count, capture the
missing answers from the Perl script as it was before the port
(`git archive <port commit>^ scripts/parsers`, run with `perl`) and add
them to the golden. Never regenerate a golden from the Python port:
then it checks nothing.
