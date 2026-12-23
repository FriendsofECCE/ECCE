---
type: checklist
title: "No `CMakeLists.txt install()` changes needed"
area: codereg
section: "New-code checklist (gotchas found integrating ORCA, issue #38)"
paths: ["data/", "scripts/*", "scripts/codereg"]
issues: [38]
---
**No `CMakeLists.txt install()` changes needed.** A new code's files lie in its
pack's folder (`docs/adding-a-code.md`); `CMakeLists.txt` finds every
`packs/*/pack.txt`. `build_pack.py` looks for a file in the pack's own
`<part>/` first, then in the built-in tree, where the older packs' files are.
