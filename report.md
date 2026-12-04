# Resolution of #1394 onto main + #1387

Base: d37daae13 (the lead's real merge, with conflict markers committed).
No merge, git index changes, commit or push was performed. Contributor ancestry
remains intact. This working-tree resolution is for the runner to commit.

## Decisions where the branches differ

| Area | #1387 | #1394 | Resolution and reason |
| --- | --- | --- | --- |
| Profile format/default writer version | Version 3, readers 1/2/3 | Version 2, C++ readers 1/2, TUI accepts only 2 | Full profiles use 3; both readers accept 1/2/3. Retain the later schema extension without dropping the TUI workflows. Version-1 overrides retain version 1 when rewritten: they lack full registrations, so changing their version would create an invalid or misleading profile. |
| Data-server username presence | Required string in v3, absent in older profiles | Optional string, also in v2 | Required in v3, optional in v1/v2; preserve an older profile's explicit username too. Both writers include it. |
| Username validation | Reject tabs/newlines | Letters and digits only | Keep the newer #1394 rule in both C++ profile and AddedServers validation, matching server account creation and Python validation. Empty hints remain valid. |
| Username versus credentials | Username expressly allowed; passwords/compute credentials excluded | Header says no username fields, implementation includes a hint | Keep #1387's accurate header and preview text: data-server usernames are included, passwords and compute credentials are excluded. |
| Code fields | Name/program/modules | Adds setup/command/environment | Keep all fields, JSON parsing/writing and preferences import/export. Keep #1394's safeCodeText, validCodeBlock and validEnvironment checks. |
| Machine descriptors | Empty fields rejected on save; load normalizes blanks to Unspecified | Allows blanks; UI import substitutes Unspecified | Keep permissive save plus loader normalization and defensive UI substitution. Python also normalizes the descriptors. This preserves the Unspecified fix and accepts TUI-created definitions. |
| AddedServers representation | Optional fifth username column | Always writes fifth column | Keep optional fifth column; both forms load. This preserves the existing four-column file contract and server_list test. Keep separate username errors and reject a separate username on SSH entries, whose address already contains the login. |
| Organizer login | Finds display name and configured username; marks server added | Uses usernameFor helper | Keep #1387 loop/marking and display-name diagnostics; the helper remains available. Both use the same configured hint when no session login exists. |
| Preferences export username | Current server row | Looks up persisted entry by origin | Keep current row, so the exported hint corresponds to that row even if several entries share an origin. |
| Preferences import empty hint | Replaces it with empty | Preserves existing hint | Keep newer #1394 behavior; importing an older profile does not erase the user's known account. |
| Per-server certificate method declaration | Declares loadServerCertificate | Omits it | Keep #1387 declaration and the merged certificate dialog/hook implementation. |
| Header member order / JSON key order / equivalent assignments | Username before PEM | PEM before username | Keep #1387 order; names and values are unchanged. |
| Machine import version comment | Explains versions 2 and 3 | Explains only version 2 | Keep version-3 explanation and current preview disclosure. |

Version-1 profiles retain their code-override semantics in the TUI. Combining
legacy compute overrides with full machine definitions is explicitly refused
rather than silently treating overrides as registrations. This compatibility
boundary is documented in help and docs/AGENTS.md.

## Changes

- Resolve seven conflicted C++ headers/sources while keeping both feature sets.
- Extend TUI profile compatibility to versions 1–3 and normalize blank descriptors.
- Extend the C++ test with a real loader/writer bridge and legacy coverage;
  register a Python/C++ interoperability and TUI-store regression test.
- Document profiles, server administration and its new commands/options in
  docs/AGENTS.md, help/src/organizer-menubar.md and help/src/server-administration.md.
- CMake changes add a test only. No library dependency/link order was changed.
  The existing contributor package split and tui component are retained.

## Files in this resolution

- CMakeLists.txt
- docs/AGENTS.md
- help/src/organizer-menubar.md
- help/src/server-administration.md (new)
- include/util/JsonConfigurationProfile.H
- include/util/ServerList.H
- include/wxgui/GlobalPrefs.H
- packaging/dataserver/tui/ecce_server_tui/profiles.py
- src/apps/organizer/CalcMgr.C
- src/util/genutil/JsonConfigurationProfile.C
- src/util/genutil/ServerList.C
- src/wxgui/wxdialogs/GlobalPrefs.C
- tests/util/json_configuration_profile_test.C
- tests/util/profile_interop_test.py (new)
- report.md (new)
- evidence.md (new)

## Verification

- PASS: `srun -c 3 nice ninja -j3 -C build-cmake install` (final build/install exit 0).
- PASS: CTest `tls_client`, `tls_first_connect`, `json_configuration_profile`,
  `json_configuration_profile_interop`, `tls_server`.
- PASS: separate `ctest -V -R '^server_list$'` (1/1 passed).
- PASS: Python compilation of every TUI module and launcher.
- PASS: standalone TUI/C++ round trips, versions 1–3, store/catalog/group metadata,
  and negative validation controls.
- PASS: standalone `tests/dataserver/adduser.py` (`all tests passed`).
- PASS: split-package configure with ECCE_SPLIT_PACKAGES=ON and tui-only component
  installation into a temporary worktree prefix; no rpmbuild invocation.
- INCOMPLETE: the requested 21-test CTest selection. The Python `dialogs` test
  was interrupted after 415.11 seconds in a restore subprocess; the first native
  dialog test did not complete, and the other 13 native dialog checks plus
  `apps_prefs_data` were not reached. No completed tests returned SKIP.
- PRE-EXISTING BLOCKER: an archived origin/main `restore/mopac-no-solvent` case
  also timed out in a bounded 20-second subprocess check, both with the ambient
  GTK settings and with the wrapper's simple input method setting. The relevant
  Python dialog and harness files are unchanged from main. The GUI-harness
  repair is outside this ticket; the remaining GUI checks must be rerun.
- FAIL exploratory configuration: ECCE_BUILD_QM=OFF exposes the existing
  `resultsh5_trace` reference to the absent ecce-qm target. The test file is
  identical on origin/main. The required split install check passed with the
  configured worktree's normal ECCE_BUILD_QM=ON setting.
- PASS: final conflict-marker grep found no matches; `git diff --check` was clean.

Commands and literal output are in evidence.md; complete logs are under
build-cmake/1394-evidence/. An earlier CTest launch was aborted to correct a
missing global ECCE_REALUSERHOME setting: the older Python font reader could
have consulted real font preferences. I did not inspect real ECCE files to
check whether a read occurred. The final run and baseline comparisons explicitly
used temporary ECCE homes.

The uncompleted GUI checks are: `dialogs_native`, `dialogs_native_orcatheory`, `dialogs_native_orcaruntype`, `dialogs_native_ged16theory`, `dialogs_native_ged16runtype`, `dialogs_native_ecceqmruntype`, `dialogs_native_xtbtheory`, `dialogs_native_xtbruntype`, `dialogs_native_mopactheory`, `dialogs_native_mopacruntype`, `dialogs_native_vinatheory`, `dialogs_native_vinaruntype`, `dialogs_native_crestruntype`, `dialogs_native_mlpruntype`, `apps_prefs_data`.

## Manual checks / limits

GUI verification is incomplete as listed above. No chemistry or units change. Review the merged Preferences certificate/username
controls visually and the interactive Textual user/group/profile workflows.
Automated interoperability exercises the actual client loader/writer and the
TUI's profile/store functions; it does not send mail or administer live users.
No RPM build, Windows/macOS build, git commit or push is performed here.
