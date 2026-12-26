---
type: pitfall
title: "A .desc section's first name picks the script: two scripts under one first name, and the earlier one never runs"
area: codereg
paths: ["scripts/parsers/*.desc", "src/dsm/xml/JCode.C", "src/comm/commxt/JobParser.C", "tests/parsers/desc_first_name_test.py"]
issues: [1533, 471, 297]
---
The monitor sends the whole header (`GEOMTRACE][CONFREL][TE`), but the client
(`JobParser::storeProperty`, live run and import alike) looks the script up by
the first name only, and `JCode::parseEntry` keeps the last section of the file.
A second section `[GEOMTRACE]...` with its own `Script=` therefore takes over
the blocks of the first, prints nothing for them, and nothing is logged.

- Give each script a first name of its own: `[CONFREL][GEOMTRACE][TE]` for
  GOAT, `[IRCENERGY][IRCCOORD]` and `[NEBGEOM][IRCGEOM]` for NEB. The order of
  the names has no other meaning; the script prints its own keys.
- `Batch` and `Replace` are looked up by the first name as well.
- A lost ORCA GEOMTRACE takes TEVEC with it: `orca.energy` prints it only after
  `orca.geomtrace` has left its marker file.
- `desc_first_name_test.py` refuses such a pair, and `eccejobmonitor_sim.py`
  runs the script the client would.
