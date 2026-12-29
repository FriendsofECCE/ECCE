---
type: map
title: "ECCE-SE ring conformers: which rings are puckered, how substituents follow, and how the starts are shared"
area: codereg
section: "New-code checklist (gotchas found integrating ORCA, issue #38)"
paths: ["src/xtb/conformers.cpp", "tests/xtb/ring_conformer_test.py"]
issues: [1587, 1535]
---
`findRings` takes the shortest cycle through each bond (5 to 12 atoms) and drops a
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
* **Rings of 8 to 12 atoms** (stage 2): one lifted atom does not reach the
  cyclooctane minima. `ringPatterns` lists the up/down patterns (one per class
  under rotation, reflection and up/down swap, at most 16) and `pucker` redraws
  the ring as a polygon with those heights; each substituent is rotated with the
  local frame (outward, ring normal, third) of its ring atom, so cis/trans
  survive. Test: cyclooctane's lowest is boat-chair (torsion spread > 30 degrees),
  the crown has all torsions alike. Fused and bridged rings (decalin) are still
  skipped by `findRings`; the test checks the ring fusion stays cis or trans.
* **Sharing the budget:** with ring shapes the torsion starts get
  `starts / (shapes + 1)` and every shape is applied to them and to the given
  structure (a molecule with no rotor, methylcyclohexane, has only the latter).
  No ring: the old code path, unchanged.
* The bond graph is by atom index, so a flip does not count as bonds changed;
  duplicates are found by `matchRmsd` over like atoms as before.
* Not done: fused and bridged rings (cis-decalin), complexes, host-guest (#1587 later stages).
