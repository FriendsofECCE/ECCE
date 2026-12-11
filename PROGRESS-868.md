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
- Ported 3 of 4 retired `ai.*` input generators to Python 3 (stdlib only, Python 3.6 compatible):
  - `scripts/parsers/ai.gauss09`
  - `scripts/parsers/ai.gauss03`
  - `scripts/parsers/ai.gauss98`
- Preserved unmodified Perl originals under `tests/parsers/perl/`.
- Added parity tests and Perl-captured SHA-256 goldens:
  - `tests/parsers/retired_expt_parity_test.py` + `tests/parsers/expected/retired-expt-bytes.json` (1,388 cases, CTest `parsers_expt_{g09,g03,g98,g94,gamess-uk}_bytes`)
  - `tests/parsers/retired_ai_parity_test.py` + `tests/parsers/expected/retired-ai-bytes.json` (345 cases so far, CTest `parsers_ai_{gauss09,gauss03,gauss98}`)
- Updated callers and checks:
  - `tests/parsers/run_tests.py` (`run_gaussian_name_table_checks`)
  - `tests/symmetry/run_tests.py` (`ai.gauss09` runs under `python3`)
  - `data/client/config/verify/Gaussian-09.words` refreshed via `tools/verify/build_vocabulary.py`

## Remaining
- Port `scripts/parsers/ai.gamess-uk`
- Add `gamess-uk` cases to `tests/parsers/retired_ai_parity_test.py`, re-capture goldens, and register `parsers_ai_gamess_uk` in `CMakeLists.txt`
- Run full verification suites and create `.agy-done`

## Doubts / Notes
- `tests/dialogs/probe.py`'s `PORTS` dict tracks pre-port Perl commit hashes for `--proof`; will check whether updating it is needed once all 4 `ai.*` scripts are committed (note: `probe.py` only uses `PORTS` under `--proof`, normal `dialogs` probe runs current shebang).
