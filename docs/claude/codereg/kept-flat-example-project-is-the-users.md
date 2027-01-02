---
type: pitfall
title: "A flat example project kept at the layout change is the user's: removeOldExamples sweeps only marks 8 or earlier"
area: codereg
paths: ["src/apps/organizer/CalcMgr.C", "tests/apps/examples_upgrade_test.py", "tests/apps/examples_upgrade_kept_test.py"]
issues: []
---
`CalcMgr::removeOldExamples` empties the pre-layout flat projects (Examples,
Examples_Organic, ...) of shipped examples by NAME, but keeps a calculation
that is no longer as imported (`ranOrChanged`: state not imported, or a job id
or launch user: the user's own or re-run "water" stays); there is no fuller
untouched check. A project with the user's own calculations left in it is kept and
marked with the current `kExampleSetVersion`. The test for "old" must
therefore be "numeric mark below 9" (the layout change), not "mark differs
from the current version": otherwise every later bump sweeps the kept
project again, deleting any calculation of the user's named like a shipped
example (water, benzene, ...) and re-importing that set even when the user
had deleted it. Test: `apps_examples_upgrade_kept`.
