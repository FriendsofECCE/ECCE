---
type: pitfall
title: "Never run cpack on an offload build tree"
area: services
section: "Pitfalls"
paths: ["tools/offload/remote-run.sh", "tools/offload/run-offload.sh", "CMakeLists.txt"]
issues: []
---
**Package from a plain build, never from `~/ecce-offload/build/<sha>/bi`.**
The offload script configures its install-mode tree with

    -DCMAKE_INSTALL_PREFIX=$BLD/install -DECCE_WRAPPER_DESTINATION=$BLD/install-bin

so CPack reads those absolute paths as the install destinations and packages
the files *at* them: a deb built there carries ~99 wrapper binaries under
`/home/andy/ecce-offload/build/<sha>/install-bin/`, and installing it creates
that path on the target machine. Two debs built this way on 2026-12-06 were
deleted rather than shipped.

The offload `build` mode's own `$BLD/b` tree is safe — it keeps the defaults
(`/usr/local`, wrappers in `/usr/bin`) — as is any native build.

**Check every deb before handing it over**, because nothing else will:

    dpkg-deb -c <deb> | awk '{print $6}' | grep -E '^\./(home|tmp|root)'

That must print nothing. Re-run it after copying the file, not only where it
was built. Confirming the tree first is quicker than rebuilding:

    grep -E 'CMAKE_INSTALL_PREFIX|ECCE_WRAPPER_DESTINATION' <tree>/CMakeCache.txt
