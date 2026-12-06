---
type: pitfall
title: "An offload ref must be a full 40-character sha, not a short one"
area: services
section: "Pitfalls"
paths: ["tools/offload/run-offload.sh", "tools/offload/remote-run.sh"]
issues: []
---
**Pass `run-offload.sh` a branch name or a full 40-character sha. A short sha
fails.** The host fetches the ref by name from GitHub, and GitHub will not
resolve an abbreviated sha in a fetch request: the run dies immediately with

    fatal: couldn't find remote ref <shortsha>

The failure is easy to misread. The wrapper has already printed
`waiting: all N slots busy` while it queued, the host log is a few bytes long,
and nothing says the fetch is what failed, so it looks like a busy host or a
hung job — on 2026-12-06 two sessions each spent an evening "waiting for a
slot" that was free, and killed healthy wrappers to free it.

Check the host log named in the wrapper's output before concluding a host is
busy: `ssh <host> 'tail ~/ecce-offload/logs/<newest>'`. A log of under ~200
bytes means the run never started, not that it is still queued.
