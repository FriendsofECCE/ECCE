---
type: map
title: "Remote launch requests use an SSH control session; the worker owns compute SSH"
area: services
section: "The two background services (\"the server\")"
paths: ["siteconfig/DataServers", "src/dsm/edsiimpl/EDSIServerCentral.C", "src/comm/commxt/Launch.C", "src/comm/commxt/JobCatchUp.C", "src/apps/organizer/CalcMgr.C", "src/comm/rcommand/RCommand.C", "src/tdat/resources/AuthCache.C", "src/apps/jobstore/eccejobcontrol.C"]
issues: []
---
## Transport and identity

When the user selects Remote submission for a server in Preferences > Data,
the client opens an SSH control session to the host in the calculation URL
and invokes the fixed `eccejobcontrol` command. New per-user choices default
to Off. The data server separately requires its active `DataServers` entry to
set `RemoteSubmit` to `true`; this is the server-side capability check. sshd
supplies the local Unix identity; the request does not contain an owner or
UID. The command accepts framed protocol data, not a user-provided shell
command.

The server checks the same `RemoteSubmit` setting before launch. The SSH
control session stays open for the full server-side launch, including manual
scheduler-ID prompts and compute-host password or TOTP challenges. The server
confirms the scheduler ID only after it has persisted the request record and
detached the per-user monitor supervisor. The client can then disconnect.

## Version 1 frames

Frames are a four-byte big-endian length followed by UTF-8 JSON. Each frame is
limited to 2 MiB. The server first sends a `hello` frame with protocol version
1. The client then sends this request descriptor:

```json
{"version":1,"request_id":"<uuid>","calculation_url":"<ECCE URL>"}
```

The client follows with a separate credential frame containing only the
calculation URL's ECCE `AuthCache` entries. The server imports them as
transient in-memory credentials. SSH passwords, private keys, TOTP seeds, and
TOTP answers are not included in either frame.

Reconnect uses the same frames with an `action` field:

```json
{"version":1,"request_id":"<uuid>","calculation_url":"<ECCE URL>","action":"resume"}
```

The server looks up the existing per-user request by calculation URL and
resumes its saved monitor without submitting again. It opens a new compute
SSH connection while the client remains attached, relays any password or
TOTP prompt, and returns only after the worker is detached. If there is no
recoverable server record, the client uses ECCE's existing compute-host
reconnect path.

The calculation and its input files already reside on the data server. The
server loads the accessible `TaskJob` and runs ECCE's existing `Launch` flow
using that user's and site's registered machine, code, queue, and launch
settings. Version 1 therefore does not send a generated-artifact bundle or
accept launch paths and commands from the client.

Server events are `progress`, `prompt`, and `result`. A prompt carries a
one-use sequence number, kind, echo flag, and text; its answer must return on
the same SSH session. A successful result reports `scheduler-id-recorded`,
the scheduler ID, and the calculation state. The on-disk request record is
atomically updated under `~/.ECCE/remote-jobs/` with private permissions. It
contains a version, the authenticated owner UID, request ID, calculation URL,
phase, scheduler ID, monitor supervisor PID, and persistent job-store config
path. It never contains credentials or prompt answers.

## Submission and worker lifecycle

The command verifies that the URL uses HTTP(S), that `RemoteSubmit` is enabled,
and that ECCE can load the calculation as a `TaskJob` with the supplied
transient authorization. It validates the request UUID and rejects oversized
or malformed frames, including unknown or missing descriptor fields. ECCE's
normal launch validation runs against the server-side registrations. A per-user
lock serializes submission transactions
so concurrent control sessions cannot both pass the duplicate check; a
session that disconnects while waiting for the lock is dropped.

The client remains attached while the server reports progress and answers
interactive prompts. If the stream is already gone before a launch operation,
the server stops. Once submission begins, a lost response can leave the
request `uncertain`; the command will not blindly retry a request while a
prior submission phase remains uncertain. The scheduler ID is saved before
the client is told it may disconnect.

The server starts a detached supervisor under the SSH-authenticated UID. The
first job-store process reuses the authenticated compute SSH connection; the
supervisor restarts it after restartable exits, up to
`ECCE_JOB_MAXCONNECTS` (default 25). Config, monitor files, and bookmarks live
in the private per-request directory so the running supervisor does not rely
on `/tmp`. ECCE's existing job-store logic updates the calculation's state,
progress, outputs, and parsed results through the normal DAV authorization
checks.

This implementation survives client disconnects and job-store process
failures. After a data-server reboot, the user must reconnect from ECCE; the
client-authenticated resume operation restarts the monitor and can complete
fresh compute-host password or TOTP prompts. Automatic supervisor startup
after reboot is not implemented.
