---
type: pitfall
title: "macOS: Apple's compiler has no OpenMP runtime, and the build does not say so (#1200)"
area: services
paths: [src/qm/CMakeLists.txt, packaging/macos/build-deps.sh, tests/qm/package_check.py, .github/workflows/build.yml]
issues: [1200]
---
Without a runtime every `#pragma omp` is ignored without an error: `ecce-qm`
gave the right numbers on one core for months. `packaging/macos/build-deps.sh`
builds LLVM's `libomp.a` for the deployment target, `src/qm/CMakeLists.txt`
links it into `ecce-qm`, and three things stop it from getting lost again:
`-DECCE_QM_REQUIRE_OPENMP=ON` in the macOS CI configure, the `threads N` line in
the output, and `package_check.py --all-cores` (CPU time above wall time, same
gradient as on one thread) on the packaged app.

* Static, not a dylib: nothing to rewrite (`bundle_libs.py`) or sign, no second
  OpenMP runtime in a process (`ecce-qm` is its own program). Do not link the
  same archive into another library of the app that `ecce-qm` would load.
* The runtime must be at least as new as the LLVM the compiler comes from:
  Xcode 16.4 (LLVM 19) calls `__kmpc_dispatch_deinit`, which libomp 18 lacks, so
  the link fails. Older compilers work with a newer runtime (checked with Apple
  clang 14 and libomp 21).
* The thread count is the Launcher's: `gensub` writes `OMP_NUM_THREADS`, which
  libomp honours as libgomp does. Run by hand without it, all cores are used.
* `minos.py` reads linked programs only; `build-deps.sh` itself checks that
  `libomp.a` was built for the deployment target.
* `find_package(OpenMP)` on a Mac with Homebrew finds Homebrew's dylib, whose
  minimum macOS is the build machine's; the static library is looked for first.
* A workflow step that pipes a check into `tee` needs `set -o pipefail`: the
  "ecce-qm in the app" step could not fail before.
