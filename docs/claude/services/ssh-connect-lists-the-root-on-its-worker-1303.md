---
type: map
title: "Making an SSH root in the tree reads its metadata: the connect's worker lists the folder first (#1303)"
area: services
paths: ["src/apps/organizer/CalcMgr.C", "src/dsm/edsiimpl/SftpEDSI.C", "src/wxgui/wxtools/WxResourceTreeCtrl.C", "tests/apps/ssh_connect_async_test.py"]
issues: [1303, 1220, 1272]
---
A connect was a probe on a worker (#1272) and then one more remote script on
the GUI thread:

`CalcMgr::connectSsh` or the start-up timer -> `applySshProbe` ->
`syncServerRoots` -> `WxResourceTreeCtrl::addSshRoot` ->
`EDSIFactory::getResource` -> `SftpEDSI::getMetaData` -> `mirrorForMeta` ->
`SftpOp::mirror` -> `runRemote`.

- `probeAndList` now runs the probe and `SftpEDSI::fillListing(..., calcs =
  false)` on the worker; `applySshProbe` opens a `Batch`, seeds that text and
  makes the root from memory. Later `syncServerRoots` calls find the root's
  Resource in the pool and read nothing.
- `seedListing` refuses a text older than the last change (`generation()`).
  The root is then listed once more on the worker, not on the GUI thread; a
  second miss is applied and reads the host, as #1220 does.
- `calcs = false`: the root needs only its own metadata. The full fill reads
  every calculation in the folder and can run into the 60 s limit, which would
  turn a good login into "not connected".
- `SftpEDSI::disconnect` waits for the login lock, which a connecting worker
  holds for as long as the login and its scripts take. Removing a folder that
  is still connecting therefore leaves the login to the worker's result, which
  ends it on a thread of its own (`disconnectSsh`).
- A user's connect handles events while it waits (`ReconnectSelected::
  runRemote`): the window can be destroyed and the folder removed meanwhile.
  `connectSsh` checks a `wxWeakRef` and `rememberedServer()` afterwards.

- After Cancel in the connect dialog the worker runs on, up to its time limits,
  and holds the login lock although nothing says "connecting" any more. Ask
  `SftpEDSI::loginBusy()`, not `p_sshConnecting`, before taking that lock on the
  GUI thread.

Test: `apps_ssh_connect_async` (fake ssh, 5 s per remote command).
