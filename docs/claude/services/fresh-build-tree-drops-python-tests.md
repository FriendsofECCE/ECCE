---
type: pitfall
title: "A guard read before its find_program silently drops tests from a fresh build tree"
area: services
section: "Pitfalls"
paths: ["CMakeLists.txt"]
issues: []
---
**In `CMakeLists.txt`, a variable set by `find_program` must be found before
the first `if(<var>)` that reads it.** `PYTHON3_EXECUTABLE` was looked for at
line 1755 but guarded four tests at lines 1494-1519. A tree configured twice
had them, because the first configure put the value in the cache; a *fresh*
tree did not, and CMake says nothing either way.

The tests lost were `tools_check_props`, `tools_offload_ctest_empty`,
`tools_offload_orphans` and `tools_gbsdav_converter` — every test of the
offload scripts. Every offload job on a new ref builds a fresh tree, so every
such gate ran without them, including the gate of a change to those very
scripts: on 2026-12-09 a gate of `wip/offload-reconnect` came back
`No tests were found!!!` for `-R tools_offload`, which is the only reason this
was noticed at all.

Check an A/B on one machine, not a tree that has been configured before:
configure a detached worktree of the commit into an empty directory and grep
`CTestTestfile.cmake` for the test names (0 before the fix, 4 after).
