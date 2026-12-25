---
type: pitfall
title: "macOS: ECCE.app carries its own Python (no wxPython since #1157); every python3 ECCE runs must find it first (#133)"
area: services
paths: [src/dsm/xml/JCode.C, src/apps/calced/CalcEd.C, packaging/macos/bundle-python.sh, packaging/macos/ecce.sh, packaging/ecce-home.sh.in, tests/macos/python-check.sh, help/src/running-codes-on-macos.md]
issues: [133, 1157]
---
On a bare Mac `/usr/bin/python3` is the Xcode shim, so every script ECCE runs failed.
`make-app.sh` now puts python-build-standalone CPython 3.13
(`install_only_stripped`, sha256-checked) with numpy in
`Contents/Resources/python` (`bundle-python.sh`). The launcher puts `Resources/python/bin` first on PATH and sets
`ECCE_PYTHON`; `ecce-home.sh.in` does the same for the wrappers when
`$ECCE_HOME/../python/bin/python3` exists. User Pythons come after.
Keep it that way: a new place that runs `python3` must get PATH from one of
these, not from the caller's. `tests/macos/python-check.sh` (CI) runs the
first-start window (a C++ program) and a Theory dialog through `ECCE_APP_RUN=1 ecce CMD...`
(ecce.sh), the app's own environment. ECCE-QM has no Runtype dialog, so
scripts must not wait for `ready` on it.

**No wxPython in the Windows and macOS packages (#1157):** its files are unsigned. The
Details windows are `.dlg` files; a Python one started without wxPython goes through
`scripts/codereg/nowx.py`, which runs its `.dlg` form, or says what is missing (the
run without a window answers `#INITIALIZED`, else the editor waits). `templates.py`
must therefore import `globals` before `wx`. `package_check.py` fails when wxPython is in a
package again. The Windows start-up card (`ecce-splash`) draws with GDI through
ctypes: a program of our own would be held by an antivirus, Python is not.
