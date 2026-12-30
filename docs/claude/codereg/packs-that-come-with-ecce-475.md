---
type: rule
title: "Packs that come with ECCE: one list, a read-only layer in the install, only a newer copy replaces one (#475)"
area: codereg
section: "Code packs"
paths: ["packs/preinstalled.txt", "tools/packs/build_pack.py", "tools/packs/package_check.py", "scripts/ecce_codefiles.py", "scripts/ecce-pack", "src/util/genutil/Ecce.C", "tests/packs/preinstalled_test.py", "tests/packs/pack_dirs.C", "tests/fragorb/run_tests.py"]
issues: [475, 1602]
---
**To add one**: its name on a line of `packs/preinstalled.txt`. The build
(`build_pack.py OUTDIR --preinstalled`, target `code_packs`) unpacks the listed
packs, `install` puts them into `$ECCE_HOME/data/client/packs` on every
platform, and `package_check.py` in the build workflow reads the same list for
each deb, rpm, dmg and zip.

**Bump `version` in `pack.txt` when a pack's files change.** Of a pack in this
layer only one copy is used: the user's or the system's when it is newer, else
ECCE's, also when the versions are equal. Whole copies, never file by file: a
file dropped from a newer pack must not come back from the old one, and an old
download must not outlive an update of ECCE. The rule is written twice,
`packRoots` in `Ecce.C` and `pack_roots` in `ecce_codefiles.py`;
`packs_preinstalled` compares them.

**A retired code comes too** (G09, G03): `retired yes` in `pack.txt` leaves the
"New ..." `<MenuItem>` out of its types. Its stored calculations open, re-parse and
have their icon, its outputs import; New, the editor's code bar and Register
Machines (`CodeFactory::isRegistered`) leave it out. Give no such type a
`<CodeEntry>`: that is a row in Preferences > Codes.

**`remove` is refused**, not turned into a hidden mark: a mark would be a user
file both lookups must read, and it would make a calculation read-only on one
account of a central installation for a reason nobody sees.

**Traps.** The folder is not `$ECCE_HOME/packs`: with `ECCE_HOME` the source
tree, as in most tests, that is the folder of the `pack.txt` files. A test of a
missing pack on an installed tree needs a third, empty entry in
`ECCE_PACK_DIRS`; two entries leave this layer in place. `Ecce.C` uses
`ecce::fs`, since `std::filesystem` does not compile for macOS 10.13.
With packs on, every `ctest -R` also runs the fixture `packs_install_built`.
A test script run by hand (offload `apptest`) gets no `ECCE_PACK_DIRS`, so a
stored ORCA/G16/... calculation reads as "not a calculation"; the script must
set it to `<build>/test-packs` itself, as `tests/launch/site_screen_test.py`
and `tests/fragorb/run_tests.py` do (#1602).
