---
type: checklist
title: "Keep `len(TEVEC) <= len(GEOMTRACE)`"
area: codereg
section: "Added from integrating MOPAC (issue #86) — the second code through"
paths: ["scripts/parsers/orca.energy", "src/apps/builder/GeomTracePropertyPanel.C", "src/tdat/properties/PropTSVecTable.C"]
issues: [86, 471]
---
**Keep `len(TEVEC) <= len(GEOMTRACE)`.** `GeomTracePropertyPanel`
plots any `PropTSVector<Geometry Step>` alongside GEOMTRACE, and
`OnPointClick` passes the curve index straight to `GTStepCmd` — an
index past the last GEOMTRACE frame used to trip `PropTSVecTable::value()`'s
bounds check and collapse the atoms to the origin. `frameOfPlotPoint`,
`processStep` and `GTStepCmd` (`nearestTable`) now all stop at the last
frame, but a longer TEVEC still pairs energies with the wrong structures. If a code prints a
per-cycle energy trace but not per-cycle geometries, don't map it to
TEVEC.

ORCA: an energy belongs to the structure printed before it. The TS
optimisation of an NEB-TS run prints no coordinates in its first cycle nor in
the final evaluation, so `orca.geomtrace` leaves `orcaTraceStep` in the run
directory and `orca.energy` sends TEVEC only when it finds (and removes) it; TE
is always sent. The parser tests therefore replay ORCA blocks in file order.
