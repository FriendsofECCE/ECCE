---
type: pitfall
title: "Launch copies the stored deck to its cache line by line and stores that copy back; a 255-byte line buffer cut decks at the first long line"
area: services
paths: ["src/comm/commxt/Launch.C", "include/comm/DeckCopy.H", "tests/launch/long_lines_test.py", "tests/long_lines", "src/dsm/edsiimpl/SegFactory.C", "src/wxviz/viztools/TrajectoryReaderNWChem.C", "src/tdat/properties"]
issues: [455, 957, 1026]
---
`Launch::validateCalculation` copies the primary input (and, for every code
but GROMACS, the auxiliary inputs and the MD Prepare PDB) from the data
server into the local launch cache with `copyStoredFile`, one line at a
time. `Launch::postProcessInput` then runs the code's launch preprocessor
and stores the cache copy back over the calculation's deck, but only when the
preprocessor changed it. A copy that failed midway (full disk) stops the
launch, and a deck the preprocessor left empty or removed never replaces the
stored one (`include/comm/DeckCopy.H`, ctest `long_lines_deck`).

Until 2026-11 the copy was `char buf[256]; while (is->getline(buf, 255))`.
`istream::getline` with a full buffer sets failbit, so the loop did not break
the long line: it **stopped there**, dropping that line and everything after
it, and the write-back made the cut permanent. Nothing reported it. A Vina
deck for 1IEP (2267 atoms) went from 257 kB to 431 bytes, ending just before
its 10055-character `#| RECEPTOR_ATOMS=` line; a 51-atom deck, whose lines
are all short, was unaffected. Any deck with a line of 254 characters or more
was exposed. The copy now reads into a `std::string`; `launch_long_lines`
(tests/launch/long_lines_test.py) launches decks with 300- and
5000-character lines and compares both copies byte for byte.

The line copy still ends the file with a newline and turns CR LF into LF
when read in text mode; a file that must arrive byte for byte goes `whole`
(GROMACS does).

The same `char buf[N]; getline(buf, N-1)` shape stops silently wherever it
is used on a file the user wrote, and in a `while (!eof()) { if
(!getline(...)) continue; }` loop it spins forever instead, since failbit
never becomes eof. Read user files into a `std::string`.

The follow-up (#1026) uses string line reads in `ICalcUtils` (including
failed-read termination of the basis/ECP skip loops), `TrajectoryReaderXyz`
and `TrajectoryReaderNWChem`, and the XYZ header helper `Fragment::restoreXYZ`.
The five `PropTable`/`PropVector`/`PropTSTable`/`PropTSVecTable`/`PropVecTable`
size/value readers, their `update()` row readers (and those of `PropVecString`
and `PropTSVecVector`, which had a 100-byte buffer), `EDSIGaussianBasisSetLibrary`,
`DavCalculation`, `SegFactory`, `TGBSConfig::alwaysUseExp`, `TResTab`,
`ewxImageList`, `PovrayCmd::addHeaderComments` and `Launch::generateDescriptorFile`
(ECCE_JOB_PARSE_IGNORE) also read complete lines. Mutable string data keeps the
existing strtok and fixed-field parsing; the fixed-column readers (`SegFactory`,
`TrajectoryReaderNWChem`) pad a short line with NULs to 256 bytes first, because
they step to field offsets past the end of a short line. The old char buffer kept
the previous line's bytes there, so a missing field now reads as empty instead of
as the previous line's value. `long_lines_basis`,
`long_lines_properties`, and `long_lines_trajectory` are C++ ctest regressions;
the test wrapper isolates state and times out a stuck reader after 20 seconds.
