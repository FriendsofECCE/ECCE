---
type: pitfall
title: "Windows: the GCC runtime DLLs stay while wx, Coin and Xerces import them; static libstdc++ in our programs alone would make two"
area: services
paths: ["packaging/windows/bundle-runtime.sh", "CMakeLists.txt", ".github/workflows/build.yml"]
issues: [1164, 1165, 1028]
---
`-static-libgcc -static-libstdc++` plus static winpthread on our programs
removes none of the three unsignable DLLs (libgcc_s_seh-1, libstdc++-6,
libwinpthread-1): in the 9.8.0-beta.1 install, all six wx DLLs, libCoin-80,
libxerces-c-3-3, libgraphite2 and libLerc import libstdc++-6 and
libgcc_s_seh-1; libgfortran, libgomp, libhdf5, libssh, libmosquitto and
others import libwinpthread-1. `bundle-runtime.sh` copies whatever `ldd`
finds, so the DLLs ship as long as one of these does, and it prints the
importers at the end of its log.

Linking the runtime into our programs before that would load a second
libstdc++ next to the DLL one. Exceptions do cross the line: Xerces throws
(XMLException, DOMException; 8 source files catch them) and wx's event
dispatch catches and rethrows ours; wxString sits on std::wstring (wxbase
imports its symbols). It mostly works on SEH with the same GCC and one UCRT
heap, but each copy keeps its own exception globals, terminate handler and
locale, which is a class of bug not worth the zero gain. Our own libraries
are static (no ecce DLLs), so there is no ours-to-ours boundary.

Make the switch together with #1165, once wx, Coin and Xerces are static:
then the flags go on every program in one go and the log line above is
empty.
