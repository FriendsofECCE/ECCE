# Verification evidence for #1394

Commands run from the worktree root. Build and test computation runs through
Slurm with at most three CPUs per allocation. The final test run explicitly
places its ECCE home, caches and temporary files under build-cmake. No RPM was built.

## Build and installation

```sh
srun -c 3 nice ninja -j3 -C build-cmake install
```

Run again after the final compatibility change and CMake test registration.
Both invocations completed with tool `exit_code: 0`. The final install ended with:

```text
-- Installing: /home/andy/ecce-ds5/.inst/bin/ecce-qm
-- Installing: /home/andy/ecce-ds5/.inst/bin/ecce-results
-- Installing: /home/andy/ecce-ds5/.inst/bin/ecce-fragorb
-- Installing: /home/andy/ecce-ds5/.inst/bin/ecce-npa
```

## Requested test selection and additional checks

```sh
export ECCE_TEST_HOME="$PWD/.inst/ecce"
export ECCE_TEST_WRAPPERS="$PWD/.inst/bin"
export XDG_CACHE_HOME="$PWD/build-cmake/1394-test-cache"
export PYTHONPYCACHEPREFIX="$PWD/build-cmake/1394-pycache"
export ECCE_REALUSERHOME="$PWD/build-cmake/1394-verification-home"
mkdir -p "$ECCE_REALUSERHOME"
export TMPDIR="$PWD/build-cmake/1394-temp"
mkdir -p "$TMPDIR"
srun -c 3 nice bash /tmp/1394-verify.sh
```

The requested selection was started in that Slurm allocation. It was stopped
after the inherited dialog blocker described below; the additional non-GUI
commands were then run in a separate allocation with `set -eu`:

```sh
ctest --test-dir build-cmake --no-tests=error -V -R 'json_configuration_profile|serverlist|prefs_data|apps_prefs|dialogs|dataserver|tls'
ctest --test-dir build-cmake --no-tests=error -V -R '^server_list$'
python3 -m py_compile packaging/dataserver/tui/ecce_server_tui/*.py packaging/dataserver/ecce-server-tui
python3 tests/dataserver/adduser.py
```

`ctest -N` initially listed 20 tests for the requested expression; the added
interoperability test brings that to 21. The existing server-list test is
named `server_list`, so it needs the separate expression above. There is no
CTest named `dataserver`; its existing standalone test is run explicitly.
`--no-tests=error` prevents a vacuous successful selection.

The interoperability check uses the real TUI writer, C++ loader/writer and
TUI reader in sequence; compares all profile values; checks literal version-2
input, version-1 overrides, public certificate strings, usernames, code setup,
command and environment fields, descriptor normalization; and exercises store
accounts/groups/catalog resolution. Invalid credentials, malformed blocks,
malformed environment entries, missing v3 usernames and invalid account names
must fail in both implementations. The expected failing loader command prints
`FAIL profile rewrite` and returns 1; the test asserts both.

## Aborted initial CTest invocation

An initial CTest invocation was stopped (Slurm job 2924, tool exit 143) after
noticing that the older Python dialog harness did not set ECCE_REALUSERHOME.
Although caches and temporary files were isolated, its font-preference reader
could fall back to the real home. I did not inspect any real ECCE files to
investigate whether a font-preference read occurred. The rerun explicitly sets
ECCE_REALUSERHOME to a temporary worktree directory before every CTest process.
The interrupted run is not counted as a passing suite. Its logs are retained
under build-cmake/1394-evidence/ctest-aborted.log and verify-aborted.log.

## Standalone Python/C++ interoperability result

```sh
PYTHONPYCACHEPREFIX=$PWD/build-cmake/1394-pycache srun -c 2 nice python3 tests/util/profile_interop_test.py build-cmake/json_configuration_profile_test
```

Tool `exit_code: 0`. Literal output (the final FAIL is the deliberately invalid
account input; the test requires exit 1 and this diagnostic):

```text
srun: job 2922 queued and waiting for resources
srun: job 2922 has been allocated resources
PASS C++ profile rewrite
PASS C++ profile rewrite
PASS C++ profile rewrite
PASS C++ profile rewrite
PASS C++ profile rewrite
PASS TUI -> C++ -> TUI version 2: username, TLS, code fields, Unspecified
PASS TUI -> C++ -> TUI version 3: username, TLS, code fields, Unspecified
PASS TUI loads and saves version 1
PASS TUI loads and saves version 2
PASS TUI loads and saves version 3
PASS store accounts, groups, profiles, catalog resolution, combination, path rejection
PASS negative controls: Python and C++ reject credentials, malformed blocks/environment, missing v3 username, invalid account name
FAIL profile rewrite: A data server username may contain only letters and numbers.
```

## Split package component

```sh
srun -c 3 nice bash /tmp/1394-package.sh
```

The script configures a separate build tree and installs only the tui
component into a temporary prefix inside build-cmake:

```sh
cmake -G Ninja -S . -B "$PWD/build-cmake/1394-package-check" \
  -DECCE_SPLIT_PACKAGES=ON -DECCE_BUILD_QM=ON \
  -DCMAKE_INSTALL_PREFIX="$PWD/build-cmake/1394-package-prefix/ecce" \
  -DECCE_WRAPPER_DESTINATION="$PWD/build-cmake/1394-package-prefix/bin"
cmake --install build-cmake/1394-package-check --component tui \
  --prefix "$PWD/build-cmake/1394-package-prefix/ecce"
```

Assertions require the wrapper, launcher and all five Python modules, the
client/server/tui CPack component list, and absence of the server executable
from that tui-only install. `rpmbuild` is unavailable and was not invoked.

Literal successful component-install output (tool `exit_code: 0`):

```text
-- Configuring done (12.5s)
-- Generating done (0.7s)
-- Build files have been written to: /home/andy/ecce-ds5/build-cmake/1394-package-check
-- Install configuration: "RelWithDebInfo"
-- Installing: /home/andy/ecce-ds5/build-cmake/1394-package-prefix/ecce/bin/ecce-server-tui
-- Installing: /home/andy/ecce-ds5/build-cmake/1394-package-prefix/ecce/lib/ecce_server_tui
-- Installing: /home/andy/ecce-ds5/build-cmake/1394-package-prefix/ecce/lib/ecce_server_tui/store.py
-- Installing: /home/andy/ecce-ds5/build-cmake/1394-package-prefix/ecce/lib/ecce_server_tui/profiles.py
-- Installing: /home/andy/ecce-ds5/build-cmake/1394-package-prefix/ecce/lib/ecce_server_tui/__init__.py
-- Installing: /home/andy/ecce-ds5/build-cmake/1394-package-prefix/ecce/lib/ecce_server_tui/textual_app.py
-- Installing: /home/andy/ecce-ds5/build-cmake/1394-package-prefix/ecce/lib/ecce_server_tui/app.py
-- Installing: /home/andy/ecce-ds5/build-cmake/1394-package-prefix/bin/ecce-server-tui
PASS split configure and tui-only component install: launcher, wrapper, all five modules; no server payload
```

The first configure-only attempt used `-DECCE_BUILD_QM=OFF` and failed:

```text
CMake Error at tests/resultsh5/tests.cmake:21 (add_test):
  Error evaluating generator expression:
    $<TARGET_FILE:ecce-qm>
  No target "ecce-qm"
```

This is outside the merge: `git diff origin/main -- tests/resultsh5/tests.cmake`
returned 0 with no output. `git show origin/main:tests/resultsh5/tests.cmake`
contains the same unconditional target reference, and
`git show origin/main:CMakeLists.txt | rg -n 'resultsh5/tests'` prints:

```text
6460:  include(${CMAKE_SOURCE_DIR}/tests/resultsh5/tests.cmake OPTIONAL)
```

The successful check keeps ECCE-QM enabled, as in the configured worktree.
No code was changed to fix this unrelated disabled-QM configuration problem.

## Conflict and whitespace checks

```sh
git grep -n '^<<<<<<<'
git grep -n '^<<<<<<<\|^>>>>>>>\|^=======$'
git diff --check
```

Both greps returned 1 with no output (no remaining conflict markers).
Whitespace check returned 0 with no output. Decorative separators in legacy
source comments are not conflict markers.

## Final recorded results

PASS build/install, standalone interoperability, and split tui-only install
are supported by the literal output above. The final CTest invocation is
**incomplete**, not PASS. It was interrupted after the inherited GUI blocker;
Slurm returned 143. Completed test lines:

```text
 1/21 Test #172: tls_client ...........................   Passed    0.50 sec
 2/21 Test #173: tls_first_connect ....................   Passed    3.18 sec
 3/21 Test #176: json_configuration_profile ...........   Passed    0.00 sec
 4/21 Test #177: json_configuration_profile_interop ...   Passed    1.54 sec
 5/21 Test #178: tls_server ...........................   Passed   11.33 sec
 6/21 Test #236: dialogs ..............................***Exception: Interrupt415.11 sec
```

`dialogs` was interrupted after 415.11 seconds, while waiting inside
`restore.roundTrip` / `harness.runDialog` / `subprocess.communicate`.
`dialogs_native` started but had no result before the job was stopped.
The other 13 `dialogs_native_*` checks and `apps_prefs_data` were not reached.
There were no completed CTest SKIP results. These GUI checks remain required;
they have not been treated as passing or silently skipped.

### Comparison with origin/main

```sh
mkdir -p build-cmake/1394-main-baseline
git archive origin/main tests/dialogs scripts/codereg | tar -x -C build-cmake/1394-main-baseline
git diff --stat origin/main -- tests/dialogs scripts/codereg/mopactheory.py scripts/codereg/templates.py scripts/codereg/globals.py
ECCE_REALUSERHOME=$PWD/build-cmake/1394-baseline-home TMPDIR=$PWD/build-cmake/1394-temp PYTHONPYCACHEPREFIX=$PWD/build-cmake/1394-pycache srun -c 2 nice python3 /tmp/1394-baseline-dialog.py
```

The diff printed nothing. The bounded baseline driver imports the archived
`harness`, `restore` and `cases`, selects `cases.RESTORE_CASES[0]`, and runs:

```python
with harness.Display() as display:
    restore.roundTrip(display, case['script'], case['changes'],
                      timeout=20, **overrides)
```

`overrides` contains that case's documented ARGV_FIELDS. This is a bounded
comparison, not the full baseline suite. Literal result (exit 1):

```text
Baseline display: broadwayd :31
FAIL origin/main restore/mopac-no-solvent: mopactheory.py did not exit within 20s -- a dialog that blocks here is a real bug (Finalize() is already neutered by the shim)
srun: error: nerdegg: task 0: Exited with exit code 1

```

Repeating only that diagnostic with
`GTK_IM_MODULE=gtk-im-context-simple` and `srun -c 1` gave the same result:

```text
Baseline display: broadwayd :31
FAIL origin/main restore/mopac-no-solvent: mopactheory.py did not exit within 20s -- a dialog that blocks here is a real bug (Finalize() is already neutered by the shim)
srun: error: nerdegg: task 0: Exited with exit code 1

```

The observed `restore/mopac-no-solvent` timeout therefore also occurs with
archived origin/main sources. Its underlying GUI-harness cause was not
investigated or changed further. No claim is made that native dialog tests
fail on main: they did not complete here.

### Independent non-GUI checks

```sh
srun -c 2 nice bash /tmp/1394-nongui.sh
```

This script exports the isolated test environment shown above, uses `set -eu`,
and runs the separate server_list CTest, py_compile of all five TUI modules
and its launcher, and tests/dataserver/adduser.py. Tool exit_code: 0.
Literal output:

```text
srun: job 2929 queued and waiting for resources
srun: job 2929 has been allocated resources
PASS server_list
PASS py_compile all TUI modules and launcher
PASS dataserver adduser

```

Server-list summary:

```text

The following tests passed:
	server_list

100% tests passed, 0 tests failed out of 1

Total Test time (real) =   0.84 sec
```

Account-test output (tail):

```text
ok - --from: .passwords file created with mode 0600
ok - --from: generated password for erin recorded in .passwords
ok - --from: erin's generated password verifies
ok - --from: admin-supplied password (dave) never written to .passwords
ok - no password appeared in any htpasswd invocation's argv
ok - --from: refuses to run again while .passwords already exists
ok - --from: re-run skips an existing user
ok - --from: existing user's password unchanged by re-run
ok - --from -: reads from stdin and creates the account
ok - --from -: writes ./ecce-accounts.passwords

all tests passed
```

Full logs are retained under build-cmake/1394-evidence/. They are build
artifacts, not files to commit.

## Cleanup

The tests used XDG_CACHE_HOME inside the worktree. After all Slurm jobs had
ended, the existing tests/apps/isolate.py reaper was run against that cache,
and only this run's worktree scratch directory was removed. No real-home
cache directory was targeted. Literal output:

```text
Remaining test cache directories: 0
PASS worktree test-cache and scratch cleanup
```

All verification Slurm jobs have ended. Final `git diff --check` printed
nothing; final conflict-marker grep returned 1 and printed nothing.
