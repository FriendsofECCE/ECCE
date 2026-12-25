---
type: pitfall
title: "The final frame of an ensemble is its lowest member, not the last frame: use ScanPoint::finalFrame"
area: codereg
paths: [src/dsm/edsiimpl/ScanPoint.C, src/dsm/edsiimpl/PropertyTask.C, src/apps/organizer/CalcMgr.C, src/apps/organizer/SiExport.C, src/apps/builder/Builder.C, src/apps/builder/GeomTracePropertyPanel.C, scripts/ecce_si_export.py]
issues: [682]
---
CREST, docking and site-screening frames are stored lowest first, one
GEOMTRACE frame per CONFREL, POSESCORE or SITEDE value. Code that takes
`tables() - 1` as "the final geometry" gets the highest member, without any
message. `ScanPoint::finalFrame(calc, trace)` gives the last frame of an
optimisation or trajectory and the lowest member of an ensemble;
`getFragmentStep(frag, -1)` and `loadStep` use it. `ecce_si_export.py` has the
same rule in `_final_index`.

`WorkflowSteps::finalGeometry` and "From the best conformers" rank by energy
themselves and were never affected.
