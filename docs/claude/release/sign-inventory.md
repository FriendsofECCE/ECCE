---
type: map
title: "Signature inventory: which binaries in a package are ours and which are signed (#1170)"
area: release
paths: ["tools/release/sign_inventory.py", "tests/release/sign_inventory_test.py", ".github/workflows/build.yml", "packaging/macos/make-app.sh", "packaging/windows/bundle-runtime.sh", "packaging/windows/bundle-tools.ps1"]
issues: [1162, 1170, 933, 1028]
---
`tools/release/sign_inventory.py TREE [--manifest install_manifest.txt]`
lists every PE, Mach-O and ELF file under an unpacked package (found by
magic bytes), whether it is ours, and its signature. The Windows and
macOS jobs of build.yml run it on the staged tree / `dist/ECCE.app` and
upload `sign-inventory-*`; it always exits 0 (report, not a gate yet).

Why "ours" matters: SignPath signs only binaries built from our own
source (#933); a third-party file can only stop being unsigned by being
linked in, built by us, or replaced by a signed upstream. So the count to
drive to zero is "unsigned or ad hoc, third-party".

- "Ours" = basename in CMake's `install_manifest.txt` (CMake installs no
  third-party binary; `bundle-runtime.sh`, `bundle-shell.sh` and
  `bundle-tools.ps1` copy those afterwards). Without a manifest (an
  installed MSI, a downloaded .dmg) the file's stem is matched against
  CMake target names and `OUTPUT_NAME`s in the source tree; a program
  whose installed name differs from its target shows as third-party.
- macOS: `make-app.sh` signs every Mach-O ad hoc (`codesign -s -`), so
  every file has LC_CODE_SIGNATURE. The tool reports "adhoc" when the
  signature has no CMS blob; that is unsigned for any trust decision.
- PE "signed" means the Security directory is non-empty; the
  certificate is not verified (use `Get-AuthenticodeSignature` for that).
