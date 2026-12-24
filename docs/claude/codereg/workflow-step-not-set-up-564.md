---
type: pitfall
title: "Whether a hand-made workflow step was set up cannot be told from what it stores: warn, don't leave it out (#564)"
area: codereg
paths: [src/apps/organizer/WorkflowSteps.C, src/apps/organizer/LaunchSelected.C, src/apps/organizer/CalcMgr.C, tests/apps/workflow_test.py]
issues: [564, 1499, 926]
---
A step from New step is complete the moment it is made: structure from its
source, scan point or cut cluster, method from its source, run type the code's
first one. An Energy step after an optimisation is a normal thing to want, and
stores the same as one its user forgot to open. So `readySteps` returns both.

`WorkflowSteps::untouchedRunType` gives the run type of a step that is Created,
has no recipe or `ecce:workflow.auto` mark and still the code's first run type.
Only the question before a launch, auto-run's message and the play button's tip
use it. State alone is not enough: `prepareStep` takes a saved step back to
Created while its source runs, and marks it `ecce:workflow.setup`.
Test: `apps_workflow_autorun` (the question), `apps_workflow` (each way of making).
