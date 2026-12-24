---
type: pitfall
title: "macOS: std::filesystem does not compile for the 10.13 package"
area: services
paths: [include/util/Filesystem.H, src/pw/input.cpp, src/md/main.cpp, src/qm, .github/workflows/build.yml]
issues: [923, 1185]
---
Apple's libc++ marks `std::filesystem` unavailable when the deployment target is
below 10.15, and CI builds one Intel package for 10.13. Linux, Windows and the
other macOS packages compile the same code without a word. Inside ECCE include
`util/Filesystem.H` and use `ecce::fs`; the built-in codes (`src/qm`, `src/pw`,
`src/md`), which also build alone, do without: `folderOf()` in `src/pw/input.cpp`,
`std::rename` for a rename.
`tests/tools/std_filesystem_test.py` finds it on Linux.
