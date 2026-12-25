---
type: map
title: "One treatment of low frequencies (Display/GibbsTreatment) for every Gibbs energy a window shows (#1512)"
area: wx-viewer
paths: ["include/wxgui/GibbsTreatmentPref.H", "include/util/ThermoRun.H", "src/apps/organizer/CompareEnergiesGather.C", "src/apps/organizer/KeyData.C", "src/apps/organizer/WorkflowPanel.C", "src/apps/builder/ReactionPanel.C", "src/apps/builder/ThermoPanel.C"]
issues: [1512, 520]
---
Built as the energy unit is (#520): `fill`, `follow`, and a handler that only
calls `set()`. The default `THERMO_DEFAULT_TREATMENT` is also that of ecce-thermo,
ecce-rate and ecce-ensemble. A new window that shows a G or a delta G takes
`GibbsTreatmentPref::get()` and says beside the value how it was treated and what
the program's own value is; "the program's own" is no choice, since the other
windows could not follow it.
`thermoGibbs` recomputes all calculations of a difference or none: a difference
of two treatments is meaningless. The workflow canvas caches it (`keyGibbs`),
because a layout runs often and each value starts ecce-thermo.
Script commands take the treatment as a word and do not read the setting; a
window opened by one does.
