---
type: map
title: "Windows: wxWidgets inside our own eccewx.dll (ECCE_WIN_OWN_RUNTIME, trial); what the other DLLs need (#933)"
area: services
paths: ["CMakeLists.txt", "packaging/windows/eccewx.rc.in", "packaging/windows/bundle-runtime.sh", ".github/workflows/build.yml"]
issues: [933]
---
Smart App Control blocks unsigned DLLs. `-DECCE_WIN_OWN_RUNTIME=ON` (off by
default; workflow input `own_runtime`) links MSYS2's static wxWidgets archives
whole into `eccewx.dll`, and every program links that in place of wx's DLLs.

- **MSYS2 has the static wx build**: archives in `wxwidgets3.2-common`, found
  with `wx-config-static --static=yes`. It repeats libraries as `-lwx_...`,
  which ld resolves to the DLLs' import libraries; those items are dropped.
- **Export limit 65535 per DLL.** wx has about 31000 global symbols, so Coin
  and the others need a second library or an export list.
- **The image archives must not be exported** (`--exclude-libs`): wx's libjpeg
  has unprefixed `jpeg_*` names, and the viewer links another libjpeg.
- No `WXUSINGDLL`: data such as `wxFrame::ms_classInfo` arrives through the
  linker's auto-import, so `eccewx.dll` and the programs come from one compiler.
- wx's resources and the manifest stay in each program (`ecce.rc`); the DLL
  has only version data.

The other DLLs (MSYS2, 2026-12):
- No static archive: Coin (BSD-3), which would be built from source.
- libcurl, ssh2, nghttp2/3, ngtcp2, idn2, unistring, psl and part of brotli
  come with MSYS2's Xerces (network accessor on). A Xerces built with
  `-Dnetwork=OFF`, as on macOS, removes the need for them.
- glib, intl, iconv, harfbuzz and graphite2 come with MSYS2's FreeType; a
  FreeType without HarfBuzz removes them there, but tre also uses intl.
- LGPL and therefore relinkable if linked in: libssh, glib, intl, iconv,
  libquadmath. GCC's other libraries have the run-time exception, wxWidgets
  its own exception for binaries.
- `libstdc++` linked statically into several DLLs gives each its own copy:
  test exceptions and locales across the boundary before doing it.
