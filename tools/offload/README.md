# Offloading long builds and test suites

Full builds and `tests/teaching` take long enough to overload the developer
machine. `run-offload.sh` runs them on NerdEgg, or on whichever of the user's two
desktops (niobium, beryllium) is not in use.

    tools/offload/run-offload.sh [--host nerdegg|niobium|beryllium|radium|raman|auto] <git ref> <command> [args]

`<git ref>` is a branch, `origin/<branch>` or a commit that is **already
pushed to GitHub**: the host fetches from GitHub, not from this machine.

| command | does |
| --- | --- |
| `build` | configure (first time only) and `ninja -k 0` |
| `ctest [-R re ...]` | build, then `ctest -j --no-tests=error --output-on-failure` (a `-R` that matches nothing fails) |
| `ctesti [-R re ...]` | as ctest, with this ref installed for the GUI tests (`apps_*` skip without an install). `smoke_windows` runs first and its result is printed at once; when a window does not open, the summary begins with `windows do not open: <names>` |
| `teaching [args]` | build, then `tests/teaching/run_tests.py --jobs 4 [args]` |
| `apps [args]` | build and install into the build dir, then `tests/apps/run_tests.py` |
| `apptest <script.py [args] ...>` | the same install, then each named GUI test script against it, with the arguments that follow it (e.g. `tests/apps/examples_preparsed_test.py genchem`); the job fails when any script fails or skips. Scripts with a `--build` option need `--build /home/andy/ecce-offload/build/<hash>/bi` (their default, `build-cmake`, does not exist there) |
| `clip [args]` | the same install, then `tests/apps/clip_test.py` |
| `run <cmd...>` | build and install (tree `$BLD/bi`, install prefix `$BLD/install`), then any command in the checkout (`$SRC`) with `pipefail`: a `bash -c '...'` you pass runs as `bash -o pipefail -c`, and nothing it starts inherits the option |
| `runraw <cmd...>` | configure only (`$BLD/b`, nothing built), then any command in the checkout, with `pipefail` |

For `run`, `$BLD/bi` is the build tree, not `$BLD/b` (that one is for `build`,
`ctest` and `teaching`). `pipefail` catches a failing step before a pipe, but
not a failing step followed by a `;` command that succeeds: use `&&` or
`set -e` in your own `bash -c`.

The full log stays on the host (`<host>:.../logs/<time>-<ref>-<pid>.log`);
only the last 25 lines and one `PASS:`/`FAIL:`/`SKIP:` line come back. The
exit status is the command's (77 is SKIP); `apptest` with no `*.py` named fails. Examples:

    tools/offload/run-offload.sh origin/main build
    tools/offload/run-offload.sh wip/foo ctest -R 'parsers|tls_'
    tools/offload/run-offload.sh --host beryllium origin/main ctesti -L long

## Hosts

- NerdEgg: Debian 13, 6 physical cores, shared; one job at a time, `ninja -j4`,
  3 tests at a time. `auto` tries it first.
- niobium and beryllium (20 cores, 30 GB) are the user's desktops; he uses one
  at a time. `~/.config/ecce-offload/desktop` on the machine running the
  script names the one in use (default niobium); `auto` skips it.
  beryllium is reached through a reverse SSH tunnel it keeps open to niobium
  (alias `beryllium` = 127.0.0.1:2244).
- Every host runs with `DISPLAY=:987` (no server): over ssh DISPLAY is unset
  and the wrappers would fall back to `:0`, the user's screen.

The `Containerfile` image (`MODE=container`) remains for a host whose system
is older than the CI's Debian.

Each host keeps its `KEEP` most recent build trees (`conf` in `run-offload.sh`: 3 on NerdEgg, niobium and raman, 4 radium, 12 beryllium; 8-16 GB each) and removes older
ones before a job; a job refuses to start with less than 30 GB free. The CPU
temperatures (`sensors`, package lm-sensors) are logged at the start and end
of each job. A host that does not answer within 5 s is skipped; if none is
reachable the script exits 3 and says so; run the command locally then.
Slots are `flock` files in `<work root>/locks`, so waiting jobs queue
instead of failing. One job per ref at a time (the build dir is per ref).

Stopping the wrapper (Ctrl-C, TaskStop, a closed terminal: INT/TERM/HUP) kills
that job on the host, and only that job: the work runs in its own process
group, recorded in `locks/slotN.pgid`, and the wrapper asks the host to
`kill -TERM` that group (`-KILL` after 10 s). The job is named by a `JOBID` the
wrapper passes; never `pkill ctest` by hand, it would kill other people's
runs. If the connection is lost without a signal (the wrapper is `kill -9`ed,
the network drops), a watchdog on the host notices its ssh parent is gone.
It does not cancel at once: the wrapper reconnects (`--follow <job>`, which
streams the log it missed and ends with the job's exit status), and the
watchdog gives up only when nothing has touched `locks/alive-<job>` for
`RECONNECT_WINDOW` seconds (900). A blink after six hours of tests therefore
costs a reconnect, not the run. `locks/slotN.holder` records who holds a slot (pid,
job, ref, command, start time, client `host:pid`); a waiting job prints it, and
a slot whose holder pid no longer exists is reclaimed (its leftover process
group is killed) with a line saying so. Test: ctest `tools_offload_orphans`.

Wait for a job by running `run-offload.sh` itself as the background command:
its exit is the job's. Do not poll with `pgrep -f "run-offload.sh ..."` — the
polling shell's own command line contains that pattern, so `pgrep` matches
itself and the wait never ends.

Packages for a native (non-container) host: the list in `Containerfile`, plus `gromacs
python3-numpy python3-tqdm python3-gemmi quantum-espresso
quantum-espresso-data-sssp libeigen3-dev libxc-dev lm-sensors smartmontools`.

## Layout on a host

`<root>/src` is a shallow clone (`--depth 50`, fetching only `main` and the
requested branch); `wt/<ref>` a detached worktree per ref; `build/<ref>` the
persistent build tree (`b` for `build`/`ctest`/`teaching`/`runraw`, `bi` + `install` for `ctesti`/`apps`/`apptest`/`clip`/`run`), so a second
run of a ref is incremental; `home/<ref>` is `$HOME` for the job (native
hosts also set `XDG_CACHE_HOME`, `TMPDIR` under the root); `logs/`.

## Rebuilding the container image

Only when the CI package list changes: copy `Containerfile` to
`~/ecce-offload/image` on the host and `podman build -t ecce-trixie-build .`
there (about 10 min, ~700 MB of downloads, so not casually).
Inside the container `$USER` is set explicitly; without it the data server
creates no account and every teaching case fails with "no such parent".
