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
