---
type: pitfall
title: "getFW() in a panel's constructor or Create() ends the program at its start; smoke_windows and a text check guard it"
area: wx-viewer
paths: [src/wxviz/viztools/WxVizTool.C, src/apps/builder/LatticePlaneBox.C, src/apps/builder/PBC.C, src/apps/builder/Builder.C, tests/apps/smoke_windows_test.py, tests/tools/getfw_in_constructor_test.py, tools/offload/remote-run.sh]
issues: [992]
---
- A tool panel gets its scene from `connectToolKitFW()`, which the Builder
  calls after the constructor. `getFW()` before that throws "Viz framework not
  set" and the Builder aborts. A callback counts too: `PBC::Create` hands
  `LatticePlaneBox` a lambda with `getFW()`, harmless until its constructor
  calls it. Fill such a panel when it is shown.
- Property panels are the exception: empty constructor, connected, then
  `Create(calculation, ...)`, where `getFW()` is safe.
- `tools_getfw_in_constructor` finds both forms from the text, no build; the
  safe cases are in its `ALLOWED` with a reason. It does not follow calls
  through another object.
- `smoke_windows` starts every program and every Organizer tool once (under a
  minute). Read its result first: such a fault otherwise shows up as many
  unrelated GUI failures. A new Organizer tool goes into `organizerSteps()`.
- In-process tools report "up" through the broker, so with `ECCE_NO_MESSAGING`
  set (even empty) every start in the Organizer times out.
