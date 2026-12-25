---
type: rule
title: "A -remote client's cache of the server's machine list: what a server may decide"
area: services
section: "Pitfalls"
paths: ["src/dsm/edsiimpl/SiteCache.C", "src/dsm/edsiimpl/SiteCacheStore.C", "src/util/genutil/Ecce.C", "src/tdat/resources/RefMachine.C", "src/tdat/resources/QueueMgr.C", "src/tdat/resources/RefQueueMgr.C", "src/dsm/dav/EcceDAVClient.C", "tests/dsm/site_cache_http_test.py", "tests/dsm/site_cache_test.py", "tests/queues/layers_test.py"]
issues: [192]
---
The gateway calls `SiteCache::refresh()` after the login; it fetches the
server's `INDEX` and what changed into `~/.ECCE/server/<host>_<port>/site/`.
These files decide which commands run on compute machines. Keep these limits:

- **Only for machines the server lists.** `Ecce::serverSiteApplies(machine)`:
  the server's `Machines` has it, and a registration of the user's own with that
  name has the same address. Pass the machine to `siteConfigLayers()` whenever
  there is one; without it the server's layer is always in the list.
- **Never this computer.** `RefMachine::parseFile(file, true)` skips loopback
  addresses, this host's name and anything that is no host name.
- **`QueueManagers` only adds.** The installation's commands stay.
- **A login goes to its own server only.** `AuthCache::sessionCredential(url)`,
  not `brokerCredential()` (any server's). `EcceDAVClient` keeps its last
  login in a static: it is sent only to the server it was given for, and
  dropped after a 401. The client follows no redirect to another host.
- **The folder is the user's own**, 0700, and no link (the clean-up deletes).

**Traps.** `StringTokenizer` uses strtok: a second one inside a loop over the
first breaks the first. `ECCE_SESSION_ID` must be 16 hex digits; with any other
value no session login is stored, silently, and a test sees a 401 given up.
