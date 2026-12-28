---
type: pitfall
title: "GROMACS Run control page (#1483): a view of the task model through md.gmxtask, not a second store; only changed keys go back"
area: codereg
paths: [scripts/codereg/gromacsruntype.dlg, scripts/codereg/md_runcontrol.dlgi, scripts/parsers/md.gmxtask, src/wxgui/mdtools/GromacsRunControl.C, src/wxgui/mdtools/MDEdBase.C, src/apps/mddynamics/MDDynamics.C, src/apps/mdoptimize/MDOptimize.C, tests/gromacs_md/runcontrol_identity_test.py, tests/dialogs/gromacsruntype_test.py]
issues: [1483]
---
The shared run-control dialog shows fs and bar; the GROMACS model keeps ps
and Pa in its Dynamics/Optimize/Files sections. Those fields stay the only
store, because C++ reads them directly: `UmbrellaWindows::windowModel`
(steps, Resume), `GromacsRunSettings::take` (the force field's own settings
deserialized into the model, #1507), `addMemberAsTarget` (Resume after a
Dynamics), and Launch's enable (DataSteps > 0). A `name=value` field of its
own would go stale under every one of them.

- `md.gmxtask --runcontrol-values MODEL.xml` gives the dialog's keys;
  `--apply MODEL.xml VALUES OUT.xml` writes the given keys back. Both before
  the stdin `.mdp` path, which is untouched. Units by `Decimal`, so 2 fs is
  0.002 ps and an untouched number returns as the same text.
- `GromacsRunControl::apply` sends only the keys whose shown value changed
  since the page was filled. Applying all keys would move an annealing end
  that is not on a step or lies past the run (shown as HoldSteps 0).
- The ramp end is derived: `FinalAnnealTime = (Steps - HoldSteps) * dt`,
  recomputed when Steps, TimeStep, HoldSteps or TemperatureRamp change.
- After `--apply` the editor resets the model, deserializes the result and
  restores the URL (as `GromacsRunSettings::take` does), then `refreshGUI`,
  which refills the page.
- The old Optimize/Dynamics/Files pages are built and hidden for GROMACS,
  so their hooks (`ensemble-set`, `set-steps`) still change the model.
- A key added to `gromacsruntype.dlg` needs the same key in md.gmxtask's
  tables: `dialogs_native_gromacsruntype` fails when the two differ.
