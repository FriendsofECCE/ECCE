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
