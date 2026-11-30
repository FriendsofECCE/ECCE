---
type: pitfall
title: "A test that looks for an in-tree build-cmake/ and skips never runs under ctest from another build directory"
area: codereg
section: "Pitfalls found more than once (check for siblings)"
paths: ["tests/testbuild.py", "tests/launch/harness.py", "CMakeLists.txt"]
issues: [1368]
---
Offload hosts and any out-of-tree build have no `build-cmake/`, so a
test that defaults to it and exits 0 (or 77) when the artefact is
missing is reported as not failed without ever running.

Rule: build directory = argument, else `ECCE_TEST_BUILD`, else
`build-cmake` (`tests/testbuild.py`, `resolve()`). Every `add_test` passes
`--build ${CMAKE_BINARY_DIR}` (or sets `ECCE_TEST_BUILD`, or passes a
`$<TARGET_FILE:...>`). When the directory was given and the artefact is
missing, the test fails (`testbuild.missing()`; in `tests/launch`,
`harness.unbuilt()`). Only the guessed `build-cmake` may skip. A new test
that needs a built artefact must do the same, and its `add_test` must
pass the build; a missing tool (Xvfb, an installed code) is still a skip.
