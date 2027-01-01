---
type: pitfall
title: "eccejobmaster waits 10 s for its credentials from the moment it starts: do nothing slow between Spawn and pipeOutData"
area: services
paths: ["src/comm/commxt/Launch.C", "src/apps/jobstore/eccejobmaster.C", "src/tdat/resources/AuthCache.C"]
issues: []
---
`Launch::startJobStore` starts `eccejobmaster -pipe AuthPipe.*`, and the
master's first act is `AuthCache::pipeIn`, which waits at most 10 s for the
FIFO to appear and be written. The FIFO is made by `pipeOutData` in the
launching process. Anything placed between the spawn and `pipeOutData`
eats into those 10 s: the state writes of `updateState()` (several data
server requests and a broker publish) and the GUI's `authPipeData`, which
fetches the credentials on the main thread, used to sit there.

When they took longer, the master went on with no credentials, its
eccejobstore failed at once with "Fatal DAV Server:
EDSIFactory::getResource(<calc>) failed" (exit 3, not restarted), the
launch still returned success 10 s later (the writer's own timeout) and
the calculation stayed "submitted". Only with a data server: local mode
has no credentials, and a session credential store can mask it.

So the state is set and the credentials are gathered before the spawn; on
a failed spawn the state is put back. The state must still be written
before the store can run, or the launch's "submitted" can land on top of
the store's first states.
