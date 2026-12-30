---
type: map
title: "ECCE-SE host and guest: guest_atoms, E int and depth per conformer, as CREST's"
area: codereg
section: "New-code checklist (gotchas found integrating ORCA, issue #38)"
paths: ["src/xtb/conformers.cpp", "src/xtb/input.cpp", "scripts/parsers/ai.eccese", "scripts/parsers/ecceqm.parse", "scripts/codereg/ecceseruntype.dlg", "tests/xtb/host_guest_test.py"]
issues: [1587, 1469]
---
Input words `guest_atoms` (1-based ranges, `7-9` or `1-5,9`) and `guest_charge`
(default 0) of `ecce-se`, valid with `runtype conformers` only. The dialog box
Host and Guest has the same three controls and keys as the CREST one
(`ES.Runtype.HostGuest.Analyse`, `ES.Runtype.Docking.LigandAtoms`,
`ES.Runtype.Docking.LigandCharge`); `ai.eccese` splits with `ecce-docksplit`
(`dockSplit`) and writes the words; `ranges()` in `ai_common.py` is shared with
`ai.crest`.

* **Where**: `searchConformers` (`conformers.cpp`) checks the electron counts
  before the search (guest closed shell, host parity against the multiplicity),
  relaxes host and guest of conformer 1 through the same `Optimiser` as the
  search, and `writeConformers` writes the `host_guest` block after
  `conformer_table` and `eint_kcal`/`depth_angstrom` in each conformer header.
* **A one-atom part gets its energy only**: `relax()` in `run.cpp` returns the
  single-point energy for a lone atom.
* **Depth is the formula of `depth()` in `scripts/parsers/crest.conformers`**:
  400 Fibonacci directions, the least over them of the host's reach minus the
  guest centre's (plain mean of its atoms), negative outside, good to ~0.3 A.
  Change both together.
* **The parser** (`ecceqm.parse`, conformer branch) gives `HGEINT` (kcal/mol) and
  `HGDEPTH` (Angstrom) per conformer, the keys the Conformers panel reads for
  CREST; `eccese.desc` needs no extra key because the monitor stores what the
  script prints, as for `crest.desc`.
* **Without the words the output is byte-identical** to before; the byte tests
  (`ECCE-SE.expt`, ecceqm) rely on it.
