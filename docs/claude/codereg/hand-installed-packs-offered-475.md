---
type: pitfall
title: "Hand-installed packs are offered at once, shipped ones wait for a tick; a system pack must be readable by every account (#475)"
area: codereg
section: "Code packs"
paths: ["src/dsm/xml/CodeChoice.C", "src/util/genutil/Ecce.C", "scripts/ecce-pack", "tests/apps/packs_handinstalled_test.py", "tests/containers/central_server_test.py", "tests/machregister/gui_test.py"]
issues: [475]
---
"Hand-installed" means the pack in use comes from the user or system layer
(`Ecce::handInstalledCodes`), not from `data/client/packs`. A same-version copy
in the user layer does not count: `packRoots` uses the shipped one. Whether a
code has a `<CodeEntry>` says nothing about who installed it; until 12-31 the
code used it as the test, so a MOPAC update installed by hand stayed hidden.

With a saved choice, `Codes.HandInstalled` (marker `packs`) records the
hand-installed codes at each save; `shownCodes` ticks a pack installed since
and unticks one removed since. No marker = a choice older than the record: its
ticks are kept as they are.

ctest runs with `ECCE_PACK_DIRS=<build>/test-packs`, a single entry, so that
folder is the user layer and EVERY built pack in it counts as hand-installed,
the shipped ones (GROMACS, MOPAC, ...) included: all are offered unasked in
every test. A test of what a shipped code does unticked must lay the packs out
in three entries, `packs/preinstalled.txt` ones last (shipped layer), as
`tests/machregister/gui_test.py` `Env.packLayers` does.

`ecce-pack install` unpacks into a `tempfile.mkdtemp` folder and renames it into
place. mkdtemp makes it 0700, so a `--system` pack was unreadable by every
account but root's, and those accounts silently fell back to the shipped copy
(`ecce-pack paths` layer `ecce`). The folder is now chmod 0755 before the files
go in. `central_server_test.py` catches it: root resolves `system`, alice and
bob did not.
