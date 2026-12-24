---
type: pitfall
title: "Remote work given to a RemoteFn outlives a Cancel: it may hold only copies"
area: services
section: "Pitfalls"
paths: ["src/comm/commxt/JobCatchUp.C", "src/comm/commtools/RunMgmt.C", "src/apps/organizer/ReconnectSelected.C", "tests/launch/launchjob.C"]
issues: [1002]
---
`ReconnectSelected::runRemote` returns false on Cancel while its detached
thread still waits for the machine. The work therefore captures by value plus
one `shared_ptr` state (connection, results), and the caller reads that state
only when the RemoteFn returned true. A `[&]` lambda writes into a stack frame
that is gone. `launchjob cancelremote MACHINE` checks it (test `ecce_remote`).
