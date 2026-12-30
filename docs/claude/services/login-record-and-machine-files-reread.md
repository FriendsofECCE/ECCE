---
type: map
title: Where logins are recorded, and when machine and queue files are read again
area: services
paths: [src/util/genutil/LoginRecord.C, src/comm/rcommand/RCommand.C, src/tdat/resources/QueueMgr.C, src/tdat/resources/RefMachine.C, src/apps/machbrowser/MachineBrowser.C]
issues: [1491, 1492, 131, 1577]
---
- The constructor of `RCommand` records every ssh login (password, key, open
  connection) in `~/.ECCE/logins/<user>@<host>`. A cancelled login and one that
  was not allowed to ask are not recorded. `started` marks that the record
  exists; machines set up before it get the state "earlier".
- `RefMachine` and `QueueManager` compare time and size of their files at each
  lookup and read them again after a change. Managers and queues read before
  are kept, because the Launcher's queue menu holds raw `Queue` pointers.
- On such a reload a half-written file keeps the last good reading. On the
  first reading a broken machine entry (no `queueMgrName`, an unregistered
  manager, a missing `.Q` file) leaves that machine without a QueueManager and
  `QueueManager::problem()` says why; the Launch panel shows it (#1577). Only a
  missing `Queues` file altogether still ends the program.
