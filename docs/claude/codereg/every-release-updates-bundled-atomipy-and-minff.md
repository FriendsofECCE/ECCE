---
type: checklist
title: "Every release updates the bundled atomipy and min.ff to their newest versions, if tests/minff passes"
area: codereg
paths: [scripts/minff_topology.py, scripts/ecce_minerals.py, tests/minff/run_tests.py, docs/GROMACS.md]
issues: [241]
---
ECCE ships min.ff (bundled with its authors' permission, October 2026) and its
own typing derived from atomipy (`scripts/ecce_minerals.py`, #1167; atomipy
itself stays in `third_party` as the reference of the tests) so that the MINFF route of GROMACS Prepare needs nothing
installed and nothing downloaded. Bundled copies go stale, so before every
release tag:

1. Fetch the newest atomipy release from PyPI and the newest min.ff commit,
   and record both versions (MINFF_COMMIT in the script, the atomipy version
   in `third_party/README.md`). The bundle is `third_party/python/atomipy`
   (the unused `structures/` libraries are left out) and
   `third_party/minff/min.ff`, with their licences.
   A new atomipy changes nothing for users by itself: run
   `tests/minff/minerals_test.py`, carry over to `ecce_minerals.py` what differs
   and is right, then store the new reference with `--make`.
2. Run `tests/minff/run_tests.py` and `topology_test.py` against them (types, charges, grompp, a
   steepest-descent minimisation).
3. Passed: ship them and name both versions in the release notes. Failed:
   keep the previous versions and open an issue with what broke.

Downloading on first use was rejected: student laptops and cluster nodes are
often offline or behind proxies, a project should keep the versions it was
tested with, and pip is where Windows and macOS installs fail.
