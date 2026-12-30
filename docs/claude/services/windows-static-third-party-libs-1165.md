---
type: map
title: "Windows: which bundled DLLs a static link removes, and what MSYS2 ships as .a (#1165)"
area: services
paths: [CMakeLists.txt, packaging/windows/bundle-runtime.sh, .github/workflows/build.yml]
issues: [1165, 1164, 933]
---
`bundle-runtime.sh` copies every UCRT64 DLL reachable from our programs, so a
third-party DLL leaves the package only when no bundled importer is left
(objdump -p over the 9.8.0-beta.1 tree: 58 DLLs).

* wx: MSYS2 ships the static MSW build (`wx-config --static`, chosen by
  `wxWidgets_USE_STATIC`). It uses wx's own png/jpeg/tiff/zlib/regex and
  WinINet, so the curl and tiff chains (24 DLLs with wx's six) go with it.
  Its config names `liblzma.dll.a` by full path, so liblzma-5.dll stays.
* HDF5: `HDF5_USE_STATIC_LIBRARIES` makes MSYS2's hdf5-config load
  `static/` (libaec, zlib-ng static); H5pubconf.h does not hard-code
  `H5_BUILT_AS_DYNAMIC_LIB`.
* No static archive in MSYS2: Coin (libCoin.dll.a only), libmosquitto_common.
  libgcc_s/libstdc++/winpthread have static forms in gcc/winpthreads, but they
  are only worth it once no C++ DLL (wx, Coin, xerces) is bundled (#1164).
* LGPL in the chains: libssh, libquadmath (ecce-qm calls erfq/erfcq/expq/
  fabsq/sqrtq), libintl/libiconv (via libtre), glib/graphite2 (via
  freetype's harfbuzz). Static linking those carries relinking obligations.
