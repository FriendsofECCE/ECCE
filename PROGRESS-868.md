# Progress — Issue #868 (Retired codes Perl-to-Python port)

Branch: `wip/agy-868-retired`

## Done
- Ported all 5 retired `.expt` output importers to Python 3 (stdlib only, Python 3.6 compatible):
  - `scripts/parsers/Gaussian-09.expt`
  - `scripts/parsers/Gaussian-03.expt`
  - `scripts/parsers/Gaussian-98.expt`
  - `scripts/parsers/Gaussian-94.expt`
  - `scripts/parsers/GAMESS-UK.expt`
  - Shared helper: `scripts/parsers/gaussian_retired_expt.py`
- Kept unmodified Perl originals under `tests/parsers/perl/` so live Perl-vs-Python parity tests run directly without polluting the installed `scripts/parsers/` directory.
- Added `tests/parsers/retired_expt_parity_test.py` (1,388 cases across all 5 scripts) with Perl-captured SHA-256 goldens in `tests/parsers/expected/retired-expt-bytes.json` (used when `perl` is unavailable) and registered `parsers_expt_{g09,g03,g98,g94,gamess-uk}_bytes` in `CMakeLists.txt`.
- Updated `tests/parsers/run_tests.py` `run_gaussian_name_table_checks` for Python AST checks on `Gaussian-09.expt` and `Gaussian-03.expt`.

## Remaining
- Port `scripts/parsers/ai.gauss09`, `scripts/parsers/ai.gauss03`, `scripts/parsers/ai.gauss98`
- Port `scripts/parsers/ai.gamess-uk`
- Update callers (`tests/symmetry/run_tests.py`, check `tools/verify/build_vocabulary.py`)
- Add parity tests + Perl originals + CMakeLists.txt registrations for all 4 `ai.*` generators
- Run full verification suites and create `.agy-done`

## Doubts / Notes
- None so far; all 1,388 retired `.expt` parity cases pass byte-for-byte against Perl.
