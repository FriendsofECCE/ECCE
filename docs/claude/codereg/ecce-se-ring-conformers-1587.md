---
type: map
title: "ECCE-SE ring conformers: which rings are puckered, how substituents follow, and how the starts are shared"
area: codereg
section: "New-code checklist (gotchas found integrating ORCA, issue #38)"
paths: ["src/xtb/conformers.cpp", "tests/xtb/ring_conformer_test.py"]
issues: [1587, 1535]
---
`findRings` takes the shortest cycle through each bond (5 to 8 atoms) and drops a
ring with a linear or high-valent atom, two adjacent sp2 atoms (aromatic, C=C), or
a substituent that leads back into the ring (fused, bridged). `ringVariants` and
`pucker` then make the extra starts.

* **Inversion is not a mirror image.** Ring atoms go to -z about the mean plane,
  and each substituent is turned about its ring atom by up to 70.5 degrees
  (scaled by the atom's height), which takes axial to equatorial and keeps the
  face (cis/trans) of every substituent. Reflecting the substituents too would
  invert the stereocentres.
* **Other shapes** lift one atom, a neighbouring pair oppositely (twist) or two
  opposite atoms (boat) by 0.4-0.6 angstrom, the substituents carried along.
* **Sharing the budget:** with ring shapes the torsion starts get
  `starts / (shapes + 1)` and every shape is applied to them and to the given
  structure (a molecule with no rotor, methylcyclohexane, has only the latter).
  No ring: the old code path, unchanged.
* The bond graph is by atom index, so a flip does not count as bonds changed;
  duplicates are found by `matchRmsd` over like atoms as before.
* Not done: fused and bridged rings (cis-decalin), complexes, host-guest (#1587 later stages).
