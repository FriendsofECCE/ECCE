---
type: map
title: "Remote jobs use a detached per-user worker under the owning UID"
area: services
section: "The two background services (\"the server\")"
paths: ["packaging/dataserver/", "src/apps/jobstore/eccejobmaster.C", "src/comm/commxt/JobStore.C", "src/tdat/resources/AuthCache.C"]
issues: []
---
## Worker identity and a future service manager

In central-server mode Apache runs as its service account, while a job worker
must own the compute SSH connection as the authenticated user. When users
have SSH logins on the data-server host, the client's fixed SSH control
command runs as the target user from its start. This removes the need for an
HTTP handler to switch UIDs or invoke a privileged per-request dispatcher.
The command must accept only the structured request protocol; it must not
expose a general remote shell operation.

For automatic restart after a data-server reboot, a future deployment could
use a systemd user service, for example
`ecce-job-worker.service`, with `Restart=on-failure`. Enable user lingering
for participating accounts so the user manager and worker survive logout and
start after reboot. The control command starts or wakes that fixed user unit
and hands it the validated request in the user's private spool. The client
control SSH process remains attached to the request until submission and
durable scheduler-ID recording finish; the monitoring worker then outlives
that SSH session.

The worker's durable state lives under that user's private ECCE state
directory, with restrictive permissions. Store one versioned record per
request/calculation, including the owner UID, request ID and digest, phase,
calculation URL, machine snapshot, remote directory, scheduler ID, monitor
bookmark, and recovery status. Write updates atomically. Submission phases
must distinguish queued, connecting, submitting, scheduler-ID-recorded, and
monitoring. If a crash occurs during submission, reconcile with the scheduler
before any retry.

## Connected submission, detached monitoring

The client maintains the authenticated SSH control session from acceptance
through submission completion. The worker may ask for SSH password or TOTP
input at any submission stage; the challenge and response are one-use,
expiring, and scoped to the authenticated user and request. A client drop
before durable scheduler-ID recording moves the request to
`waiting-for-client` at a safe point. The worker does not continue past a
prompt it cannot answer. Once the scheduler ID is durable, the client may
disconnect and the worker continues monitoring on its own.

The client sends only the calculation server's ECCE `AuthCache` entries using
`AuthCache::pipeDataFor` in a separate, encrypted control frame. Import them
with `AuthCache::pipeInData`, which uses
transient cache insertion and does not save them to the session file, then pass them to
`eccejobmaster` / `eccejobstore` through ECCE's one-shot pipe or socket handoff;
never persist them with the durable job record. TOTP answers are delivered
only to the active SSH authentication challenge and wiped after use.
`RCommand::authPromptHook` carries password and keyboard-interactive prompts
from libssh to the control session; it can run on the SSH thread and must not
call wx. Installing the hook selects libssh, including on a host configured
to use a shared OpenSSH ControlMaster. `Launch::inputPrompt` routes manual
scheduler-ID prompts (for machines configured for user submission) over the
same attached client session. The client-to-data-server control `RCommand` must use
`cachePassword=false`, which prevents that connection from reading or writing
the shared client-side SSH password cache. If the worker restarts and loses its cache, it reconciles the
scheduler ID and waits for the client to reconnect and authenticate; it never
resubmits.

## Data-server access after disconnect

The user’s Unix account alone does not grant POSIX write access to central
WebDAV data. `ecce-dataserver-adduser` creates the user's collection and
`.htaccess` under the data-server account; the central Apache process applies
the WebDAV ACL. Therefore the worker uses ECCE's data interfaces with the
user's in-memory `AuthCache` credentials. This reuses the existing account
and authorization checks without storing the user's reusable password in the
job record or requiring a new server-wide capability service.

The credentials travel only over the authenticated SSH control session and
are held only in memory while the worker runs. After a worker or data-server
restart, the user must reconnect and reauthenticate before the monitor can
resume writes. The durable job record still prevents duplicate submission.

## Current implementation boundary

The initial implementation starts a detached per-user supervisor after the
server-side launch has stored the scheduler ID. The supervisor owns the
already authenticated compute SSH connection for the first monitor run and
restarts the job-store process after restartable exits, up to
`ECCE_JOB_MAXCONNECTS` (default 25). It redirects its standard streams away
from the client control session before acknowledging worker startup. Existing
job-store exit statuses determine whether a run is retried or parked waiting
for login. The monitor configuration and bookmark directory live at
`~/.ECCE/remote-jobs/<request-id>/`, and the request record stores the
scheduler ID, supervisor PID, and config path.

The per-user request spool records request and scheduler-ID phases using
atomic, private files. This first worker is a detached process supervisor,
not yet a systemd user unit: it survives client disconnects and restarts the
job-store process, but it does not restart automatically after a data-server
reboot. ECCE's Reconnect operation can now resume a saved monitor after a
restart. It holds a new SSH control session open while the worker reauthenticates
to the compute host, including password or TOTP prompts, and does not resubmit
the job. Automatic startup after a reboot remains follow-up work.
