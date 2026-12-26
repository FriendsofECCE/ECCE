---
type: map
title: "What the Calculation Editor does until its window shows"
area: services
paths: [src/apps/calced/CalcEdApp.C, src/apps/calced/CalcEdWindow.C, src/apps/calced/CalcEd.C, tests/apps/calced_start_test.py]
issues: [628]
---
- `calced -pipe ...` was started by the gateway, and the calculation follows in
  an `ecce_invoke`; the window stays hidden until then, at most 5 s. Without
  `-pipe` nobody sends one: the window shows at once. A measurement of
  `ecce-calced` without a calculation used to show those 5 s, not work.
- Opened from the Organizer (one process, the default) the editor is made in
  the Organizer: no program starts and the codes are not read again. The time
  is spread over making the controls, laying them out and drawing; no single
  part is above a quarter.
- The settings dialogs (`ecce-dialog`) run beside the editor after the window
  is there, once for theory and once for run type, and only for a calculation
  without stored settings.
- With `ECCE_DIAG` set the editor prints `CALCED: shown at start`,
  `CALCED: shown without an invoke` and `CALCED: theory dialog started for its
  defaults`. `apps_calced_start` counts them.
