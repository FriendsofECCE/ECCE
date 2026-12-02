# Retired parser byte fixtures

These are crafted Gaussian 94 orientation rows, from the original
`gaussian-94.geomtrace` grammar (centre, atomic number, x, y, z).
`decoy.out` adds a row starting with U+00A0 and containing a stray 0xff.
Perl rejects that row because its leading whitespace match is ASCII.
Both fixtures must produce the clean values verbatim.

`tests/parsers/retired_bytes_test.py --capture TREE` captures the expected
hashes using the original Perl from TREE. The same test also replays real
Gaussian 16 output through the Gaussian 98 descriptor, and constructs
GAMESS-UK feeds from the original parsers' headers and print statements.
No real GAMESS-UK output is available in this tree.
