---
type: rule
title: "Packs to download: build/packs/downloads is the release's assets, ecce-pack's default index points there (#475)"
area: codereg
section: "Code packs"
paths: ["tools/packs/build_pack.py", "scripts/ecce-pack", "tests/packs/downloads_test.py", ".github/workflows/build.yml", "packs/preinstalled.txt"]
issues: [475]
---
A pack not in `packs/preinstalled.txt` (Psi4, OpenMolcas, GPAW) is in no
package. Target `code_packs` copies its zip and `.sha256` into
`<build>/packs/downloads/` with a `packs-index.json` listing only those
(CI artifact `ecce-pack-downloads`). **The whole folder must be uploaded as
assets of each release by hand**: no workflow uploads release assets, and
with `ECCE_PACK_INDEX` unset `ecce-pack` reads
`releases/download/v<Version>/packs-index.json` (a `-dev` Version: the
latest release's). A release without those assets makes `ecce-pack install
Psi4` fail with "cannot download". The index's `url`s are bare file names,
so they resolve beside the index on GitHub too.

**Trap:** an index given as `file://...` used to resolve relative zip names
against `<cwd>/file:/...`; `from_index` turns it into a path first.
Test: `packs_downloads`.
