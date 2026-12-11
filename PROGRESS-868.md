# Progress on #868 (small Perl helpers)

## Done
- **scripts/parsers/pertab.pl**: audited callers — 10 active Perl scripts still `require "pertab.pl"` (`GAMESS-UK.expt`, `Gaussian-{03,09,94,98}.expt`, `ai.gamess-uk`, `ai.gauss{03,09,98}`, `ai.vina`). `pertab.py` is already in place and verified identical to `pertab.pl` by `parsers_pertab_twin` (`tests/parsers/g16_trace_port_test.py`). Keeping `pertab.pl`.
- **scripts/parsers/GmxIons.pm & GromppWarn.pm**: no production callers remain (`gromacs.launchpp`, `gromacs.mkndx`, and `scripts/gensub` are all Python 3). Added `awk_program()` to `gmx_ions.py` and `grompp_warn.py`, delegated `gensub.ionAwk()` / `gensub.warnAwk()` to them, moved the Perl originals to `tests/gromacs_md/perl/` for `launchpp_python_test.py` (which now also asserts byte-for-byte `awk_program()` parity), and switched `gmx_ions_test.py` and `grompp_warn_test.py` to test the Python modules.
- **scripts/CshToSh.pm**: no production callers remain (`ecce-csh2sh` and `gensub` are both Python 3 and use `ecce_cshtosh.py`). Removed `install(FILES ... CshToSh.pm)` from `CMakeLists.txt` and moved `CshToSh.pm` to `tests/csh2sh/CshToSh.pm` so `tests/csh2sh/run_tests.py` keeps comparing `ecce_cshtosh.py` against it.

## Remaining
- Retire `scripts/parsers/cpfrag.pl`, `rdGaussianGBS.pm`, `rdStandardGBS.pm`, `wrNWChemGBS.pm`, `wrORCAGBS.pm`; switch `tools/verify/build_vocabulary.py` and `tests/basisload/named_basis_check.py` to `.py` and keep parity tests green.
- Replace the `perl -e` stat one-liner in `src/comm/commtools/RunMgmt.C` with a portable POSIX shell / `python3` equivalent and add a parity test in `CMakeLists.txt`.
- Leave `packaging/windows/perl-core-only.pl` untouched.
