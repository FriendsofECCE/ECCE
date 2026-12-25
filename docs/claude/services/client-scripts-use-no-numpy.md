---
type: rule
title: Client scripts use no numpy; their numerics are in ecce-numerics
area: services
paths: [src/util/numerics, src/apps/numerics/ecce-numerics.C, scripts/ecce_umbrella.py, scripts/ecce_xrd.py, scripts/ecce_qsar_chemo.py, packaging/windows/bundle-tools.ps1, packaging/macos/bundle-python.sh]
issues: [1167, 1028]
---
numpy's compiled files cannot be signed as ours, so no script that runs on the
client may need it. Numbers beyond the standard library go into
`src/util/numerics` (wx-free) and one program, `ecce-numerics <analysis>`: text
in and out; files, words and options stay in the Python script.

- The scripts look for it beside themselves, in `$ECCE_HOME/bin`, then on PATH;
  a script run from the source tree needs `ECCE_NUMERICS` (ctest sets it for
  every test at the end of `CMakeLists.txt`).
- Random numbers: `std::mt19937_64` itself is fixed by the standard,
  `std::uniform_*`, `normal_*`, `poisson_*` are not. Derive the draw from the
  raw number, or the systems give different results for one seed.
- Tables go in as counted bytes, so stdin is binary on Windows; nan is printed
  without a sign.
- WHAM's Newton matrix is singular where windows share no data; those
  directions must stay at 0 (smallest-norm solution), as `lstsq` gave.
- `ecce-xrd` sends and reads binary blocks (`numerics()` in the script: a line
  NAME COUNT in, NAME KIND COUNT out, then the numbers), one process for each sum. A loop that calls
  it per reflection or per pixel is slow; give it the whole list.
- `ecce-qsar` uses the same blocks (`_numerics()` in `ecce_qsar_chemo.py`). Threads:
  `include/util/ParallelFor.H`.
- `minff_topology.py` types minerals with `ecce_minerals.py`, plain Python (see
  codereg/ecce-minerals-replaces-atomipy-1167.md). `ecce-mlp` uses
  numpy on the compute machine only.
- A panel that starts such a script needs no change: the script finds the program
  beside itself. It must end the script with `wxKILL_CHILDREN`, as the Diffraction
  panel does, or the calculation goes on after a cancel.

On Windows numpy had also brought `libgomp` into the build (through
openblas). Without it CMake does not find OpenMP and says so in one line only,
and ecce-qm, ecce-md and ecce-pw are built for one core. `build.yml` therefore
names `mingw-w64-ucrt-x86_64-libgomp`; `tests/qm/package_check.py --all-cores`
is what notices.
