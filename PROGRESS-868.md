# Progress on #868 (small Perl helpers)

## Done
- **scripts/parsers/pertab.pl**: audited callers — 10 active Perl scripts still `require "pertab.pl"` (`GAMESS-UK.expt`, `Gaussian-{03,09,94,98}.expt`, `ai.gamess-uk`, `ai.gauss{03,09,98}`, `ai.vina`). `pertab.py` is already in place and verified identical to `pertab.pl` by `parsers_pertab_twin` (`tests/parsers/g16_trace_port_test.py`). Keeping `pertab.pl`.
- **scripts/parsers/GmxIons.pm & GromppWarn.pm**: no production callers remain (`gromacs.launchpp`, `gromacs.mkndx`, and `scripts/gensub` are all Python 3). Added `awk_program()` to `gmx_ions.py` and `grompp_warn.py`, delegated `gensub.ionAwk()` / `gensub.warnAwk()` to them, moved the Perl originals to `tests/gromacs_md/perl/` for `launchpp_python_test.py` (which now also asserts byte-for-byte `awk_program()` parity), and switched `gmx_ions_test.py` and `grompp_warn_test.py` to test the Python modules directly.
- **scripts/CshToSh.pm**: no production callers remain (`ecce-csh2sh` and `gensub` are both Python 3 and use `ecce_cshtosh.py`). Removed `install(FILES ... CshToSh.pm)` from `CMakeLists.txt` and moved `CshToSh.pm` to `tests/csh2sh/CshToSh.pm` so `tests/csh2sh/run_tests.py` and `gensub_parity_test.py --capture` keep checking parity against it.
- **scripts/parsers/cpfrag.pl, rdGaussianGBS.pm, rdStandardGBS.pm, wrNWChemGBS.pm, wrORCAGBS.pm**: no production callers remain (`ai.orca`, `ai.ecceqm`, `ai.gauss16`, `gaussian-942std`, `ORCA.expt`, all `std2*`, and all `wr*GBS.py` are Python 3). Deleted `cpfrag.pl`, `rdGaussianGBS.pm`, and `wrNWChemGBS.pm` from `scripts/parsers/` (covered by frozen Perl goldens in `parsers_ai_cpfrag` and `parsers_gaussian_expt_basis`). Moved `rdStandardGBS.pm` and `wrORCAGBS.pm` to `tests/basis/perl/` for `tests/basis/python_port_test.py` (registered in `CMakeLists.txt` as `basis_core_port`). Switched `tools/verify/build_vocabulary.py` and `tests/basisload/named_basis_check.py` to `wrORCAGBS.py` / `wrNWChemGBS.py` and refreshed `data/client/config/verify/{ORCA,NWChem}.words`.
- **src/comm/commtools/RunMgmt.C**: replaced the `perl -e` output-file stat one-liner in `RunMgmt::checkOnMachine()` with a POSIX shell snippet (GNU `stat -L -c '%Y %s'`, BSD/macOS `stat -L -f '%m %z'`, or `python3` fallback, guarded against unexpected output). Added parity test `tests/launch/runmgmt_stat_test.py` (registered in `CMakeLists.txt` as `runmgmt_stat`).
- **packaging/windows/perl-core-only.pl**: left untouched as instructed.

## Remaining
- None for this slice. C++ compilation of `RunMgmt.C` and full CTest run happen on the build host after hand-over.
# Progress on #868 — Port `scripts/eccejobmonitor` to Python 3

## Done
- Moved the original Perl monitor to `tests/parsers/eccejobmonitor.original.pl` (retained in-tree for parity tests).
- Wrote the Python 3.6 stdlib-only port at `scripts/eccejobmonitor` (`#!/usr/bin/env python3`), preserving the command-line interface, configuration file parser, stdio/socket packet framing (`\001<seq><4d><payload>` with `\n` -> `\002`), `eccejobmonitor.propbuf` / `-bookmark` restart support, `Begin`/`Skip`/`Lines`/`End`/`Frequency`/`File`/`Follow` parsing, `[PROGRESS]` snapshots (including Perl `\G` continuation patterns in `gaussian-16.desc`, `mopac.desc`, and `nwchem.desc`), scheduler checks (`shell`, `slurm`, `pbs`, `lsf`, `moab`, `sge`, `htcondor`, `loadleveler`, `maui`, `easy`, `nqe`, `nqs`), `SchedulerErrSend`, `SchedulerEndOutputSettle`, `fileSizeLimit`, and Windows guards.
- Enforced deterministic descriptor-file ordering across `PDMatchListCreate`, `MsgSendBlockFlush`, `MsgSendBlockEnd` (`propbuf`), `FollowRead`, `JobFilesGet` (`File=` entries), and `PDTableSprint`.
- Switched all callers from `perl` to `python3` / `sys.executable`:
  - `src/comm/commxt/JobStore.C` (`python3 eccejobmonitor ...`)
  - `src/apps/organizer/CalcMgr.C` (`python3 "<monitor>" ...`)
  - `CMakeLists.txt` (updated comments; existing `install(PROGRAMS scripts/eccejobmonitor ...)` rule installs the Python port unchanged; registered `parsers_eccejobmonitor_parity` test)
  - `tests/e2e/pipeline.py`, `tests/e2e/README.md`, `tests/launch/{failed_output,filewait,jobwait,progress_final_chunk,run_tests,scheduler_stderr,slurm_cancel,slurm_pending}_test.py`, `tests/parsers/{import_sibling,monitor_follow}_test.py`, `tests/progress/{codes,gromacs,monitor}_test.py`
- Added `tests/parsers/eccejobmonitor_parity_test.py` (registered in `CMakeLists.txt` as `parsers_eccejobmonitor_parity`) comparing `tests/parsers/eccejobmonitor.original.pl` vs `scripts/eccejobmonitor` across CLI/error cases, synthetic edge cases, socket mode, `propbuf`/bookmark restart, `fileSizeLimit`, deterministic `File=` ordering, Python 3.6 syntax/stdlib audit, and 21 real chemistry fixtures across 11 codes.
- Fixed all 6 review findings on `scripts/eccejobmonitor` with failing-first parity/regression tests in `tests/parsers/eccejobmonitor_parity_test.py`:
  - **[P1] Python 3.6 atomic/possessive regex translation**: added `_translate_re_py36`, `_compile_pat`, and escape-aware `_replace_unescaped_G` so `(?>...)` and possessive quantifiers (`*+`, `++`, `?+`, `{m,n}+`) in `.desc` files (notably `gaussian-09.desc` and `gaussian-16.desc`) are translated at load time into Python 3.6-compatible lookahead+backreference expressions while preserving original capture group numbering and backreferences. Added `check_py36_regex_compatibility` verifying all 20 shipped `.desc` files + synthetic atomic/possessive descriptors load cleanly under a `re.compile` checker that rejects Python 3.11+ `ATOMIC_GROUP`/`POSSESSIVE_REPEAT` ops.
  - **[P2] Filesystem path decoding & byte-framed metadata**: decoded config files (`ConfigRead`), submit scripts (`SchedulerErrSend`), and `File=`/`Stream=` names with `os.fsdecode` (`_decode_fs`), kept raw scientific output text byte-preserving (`latin-1`/`bytes`), and updated `MsgSend` and all `MsgSend*`/`FollowRead`/`LogPrint`/`fileSizeLimit` callers to frame and measure lengths on encoded `bytes` (using `os.fsencode` for paths/metadata and raw bytes for output blocks). Added `check_non_ascii_paths_and_metadata` covering UTF-8 config paths (`Åsa Öberg`, `Łódź`), CLI paths, `os.listdir` `.rst`/`.itp` files, missing-file errors, and stray non-UTF-8 output bytes in the same run.
  - **[P2] Linear-time property block accumulation**: replaced repeated string concatenation in `MsgSendBlockLine` with chunk list accumulation (`list` of `bytes`) joined once in `MsgSendBlockEnd` (and stored as raw `bytes` in `gMsgBlockBuf`/`JobBufferedPropertiesGet`). Added `check_large_block_linear_accumulation` (two 1.5 MB buffered/unbuffered blocks dropped from ~6.1s to ~0.2–0.3s, byte-identical to Perl).
  - **[P2] Current handle after internal `FileReopen`**: updated `FileReopen`, `JobOutputGet`, `JobFilesGet`, and hop-file reading to always read from and close the current handle in `gFileReadBuf`, fixing the `ValueError: readline of closed file` crash on live batch/PMF MD rollover after an internal partial-line reopen. Added `check_md_rollover_after_reopen`.
  - **[P2] Literal-pattern (`-regExp 0`) initialization order**: added `rebuild=False` to `PDTableDeleteType` during `PDTypesInit` so deleting a `Frequency=none` entry no longer compiles later unescaped `Begin=` literals (e.g. `E[1`) before `re.escape()` runs. Added `check_regexp0_freq_none_init`.

## Verified (no C++ build)
- `tests/parsers/eccejobmonitor_parity_test.py`: PASSED (92/92 checks; every new regression test verified to fail before its fix and pass after)
- `tests/parsers/partial_replay.py`: PASSED (75,152 checks)
- `tests/parsers/monitor_follow_test.py`: ok
- `tests/parsers/import_sibling_test.py`: PASS
- `tests/progress/monitor_test.py`: PASSED
- `tests/progress/codes_test.py`: PASSED
- `tests/progress/gromacs_test.py`: PASSED
- `tests/launch/failed_output_test.py`: PASSED
- `tests/launch/scheduler_stderr_test.py`: PASSED
- `tests/launch/slurm_pending_test.py`: PASSED
- `tests/launch/jobwait_test.py`: PASSED
- `tests/launch/filewait_test.py`: PASSED
- `tests/launch/progress_final_chunk_test.py`: PASSED
- `tests/launch/slurm_cancel_test.py`: PASSED

## Not verified here (requires C++ build / remote hosts / Windows)
- Compiling `JobStore.C` and `CalcMgr.C` and running full C++/GUI launch & backfill tests (`tests/launch/run_tests.py`, `tests/apps/progress_backfill_test.py`, `tests/windows/launch_local.py`).
- Running on an actual Python 3.6 interpreter (verified on Python 3.13.5 with AST/stdlib audit and a `re._parser` checker rejecting Python 3.11+ `ATOMIC_GROUP`/`POSSESSIVE_REPEAT` opcodes across all 20 shipped `.desc` files).
- Non-Slurm/non-Shell queue managers (`pbs`, `lsf`, `moab`, `sge`, `htcondor`, `loadleveler`, `nqe`/`nqs`) live against real schedulers.

## Notes / Doubts
- In `tests/parsers/eccejobmonitor.original.pl`, `JobFilesGet`'s `fileSizeLimit` handler reused the bareword `OUT` filehandle to append a note to `jobOutputFile2` and closed it, which broke `stdio` mode in Perl whenever a file exceeded `fileSizeLimit`; Perl's `LogPrint` also chomped the trailing `\n` off `$msg` in place. The Python port uses a local file handle (fixing the `stdio` clobber) and keeps the trailing `\n` in the appended note.
- `JobFilesGet` in Perl iterates `keys %gPdTableFiles` in randomized hash order; Python iterates in descriptor file order for deterministic output.
# Progress — Issue #868 (Retired codes Perl-to-Python port)

Branch: `wip/agy-868-retired`

## Status: Complete

All 9 retired-code Perl scripts have been ported to Python 3 (stdlib only, Python 3.6 compatible) and verified byte-for-byte against their unmodified Perl originals.

## Done
- Ported all 5 retired `.expt` output importers to Python 3:
  - `scripts/parsers/GAMESS-UK.expt`
  - `scripts/parsers/Gaussian-94.expt`
  - `scripts/parsers/Gaussian-98.expt`
  - `scripts/parsers/Gaussian-03.expt`
  - `scripts/parsers/Gaussian-09.expt`
  - Shared helper: `scripts/parsers/gaussian_retired_expt.py`
- Ported all 4 retired `ai.*` input generators to Python 3:
  - `scripts/parsers/ai.gamess-uk`
  - `scripts/parsers/ai.gauss98`
  - `scripts/parsers/ai.gauss03`
  - `scripts/parsers/ai.gauss09`
- Preserved all 9 unmodified Perl originals under `tests/parsers/perl/` so parity tests compare Perl and Python live without installing Perl copies into `scripts/parsers/`.
- Added parity test suites with live Perl-vs-Python comparison (plus Perl-captured SHA-256 golden fallback when `perl` is unavailable) and `--self-test` mutation checks:
  - `tests/parsers/retired_expt_parity_test.py` + `tests/parsers/expected/retired-expt-bytes.json` (1,388 cases; registered in `CMakeLists.txt` as `parsers_expt_{g09,g03,g98,g94,gamess-uk}_bytes`)
  - `tests/parsers/retired_ai_parity_test.py` + `tests/parsers/expected/retired-ai-bytes.json` (431 cases; registered in `CMakeLists.txt` as `parsers_ai_{gauss09,gauss03,gauss98,gamess-uk}`)
- Updated callers and supporting files:
  - `tests/parsers/run_tests.py` (`run_gaussian_name_table_checks` uses Python AST check for `Gaussian-09.expt` and `Gaussian-03.expt`)
  - `tests/symmetry/run_tests.py` (invokes `ai.gauss09` via `python3`)
  - `tests/dialogs/probe.py` (recorded pre-port commit refs in `PORTS` for `--proof`)
  - `data/client/config/verify/Gaussian-09.words` refreshed via `tools/verify/build_vocabulary.py`

## Verification
- `python3 tests/parsers/retired_expt_parity_test.py`: 1,388/1,388 cases PASS (live Perl vs Python)
- `python3 tests/parsers/retired_ai_parity_test.py`: 431/431 cases PASS (live Perl vs Python)
- Golden-fallback mode (without `perl` on `PATH`): PASS, and `--self-test` fails as expected
- `python3 tests/parsers/run_tests.py`: 2,339 checks PASS
- `python3 tests/parsers/ai_common_test.py`: 4 tests PASS
- `python3 tools/verify/build_vocabulary.py --check`: PASS
- `tests/symmetry/run_tests.py` (`checkLinearGeneratorGroups`, `checkUseSymmetryRule`): PASS
- Python 3.6 AST check across all 10 new/ported Python files under `scripts/parsers/`: PASS

## Notes
- CMake/CTest build-dependent suites (C++ tests, full `tests/dialogs/probe.py` GUI harness, `tests/verify/run_tests.py` C++ dialog smoke) were not run here because building ECCE is out of scope for this worktree session.
- If commits on this branch are squashed or rebased before merge, `PORTS` commit hashes in `tests/dialogs/probe.py` for `gauss09`, `gauss03`, `gauss98`, `gamess-uk` should be updated to the final merge/port commit hash(es) if `--proof` is run later.
