---
type: pitfall
title: "A test given a build tree must fail, not skip, when a build product is missing"
area: services
section: "Pitfalls"
paths: ["tests/buildtree.py", "tests/launch/harness.py", "CMakeLists.txt"]
issues: [1368]
---
**A test that looks for `<repo>/build-cmake` and skips without it never runs
on the offload hosts**, whose build trees are `~/ecce-offload/build/<sha>/b`
or `bi`, and ctest counts the skip (or an exit 0) as not failed.

Use `tests/buildtree.py`: `find(args.build)` takes `--build`, else
`ECCE_TEST_BUILD`, else `build-cmake`; `missing(what)` then FAILS when the
tree was given and SKIPs only on the `build-cmake` fallback, i.e. a run by
hand on an unbuilt tree. Register the test with `--build ${CMAKE_BINARY_DIR}`
(or `ECCE_TEST_BUILD`, or `$<TARGET_FILE:...>`). Skips stay for things the
machine lacks (Xvfb, xtb, gmx), never for things the build should have made.

A test that needs an optional product (ecce-qm) is registered only inside
`if(ECCE_BUILD_QM)`, so a missing one is a failure where it is expected.
