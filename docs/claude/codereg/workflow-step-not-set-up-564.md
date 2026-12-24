---
type: pitfall
title: "A step made by hand is not ready before the editor's Save; readySteps still returns it unless asked (#564)"
area: codereg
paths: [src/apps/organizer/WorkflowSteps.C, src/apps/organizer/CalcMgr.C, src/apps/organizer/WorkflowPanel.C, tests/apps/workflow_test.py]
issues: [564, 1499, 926]
---
`WorkflowSteps::notSetUp`: state Created, no recipe or `ecce:workflow.auto`
mark, and still the code's first run type. Launch Ready Steps and auto-run pass
`unset` to `readySteps` and leave these out; the callers that only refresh a
step from its source pass nothing and still get them.

State alone is not enough: `prepareStep` takes a saved step back to Created
while its source runs. It marks such a step `ecce:workflow.setup`.
Test: `apps_workflow_autorun`, `apps_workflow`.
