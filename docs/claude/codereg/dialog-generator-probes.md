---
type: pitfall
title: "Dialog mappings need behavioral probes and active panel contexts"
area: codereg
paths: ["tests/dialogs", "scripts/parsers/ai.*", "scripts/parsers/pw.metadyn", "scripts/codereg"]
issues: [868]
---
`tests/dialogs/probe.py` compares each offered choice with a nonsense sentinel
by running the generator's shebang command in fresh directories. Identical
deck and stderr bytes mean UNMAPPED. Source extraction misses literal maps,
regexes and dictionary aliases in both Perl and Python. Do not restore it.

A control behind a switch looks ignored until its owning panel is activated.
`activate()` records those dependent settings in every result. QE Hubbard
orbitals need the newer HUBBARD-card syntax; the older syntax intentionally
ignores the orbital. Pseudopotential preference needs competing files. QST
and NEB need endpoint fixtures. Keep these contexts identical between the
current generator and the pre-port Perl proof (`probe.py --proof --output`).

Two keys cannot be reached even with MetaDyn's SCF toggle on:
`ES.Theory.SCF.LinearAlgorithm` and `ES.Theory.SCF.MixingAlgorithm`. Both
implementations read `LinearAgorithm` / `MixingAgorithm` (missing `l`).
NWChem's dialog also offers `Mod. Perdew-Wang 1991 (Gradient Corr.)` while
both generators match `Modified Perdew-Wang 1991 (Gradient Corr.)`.
The xTB dialog's `verytight` likewise falls back to `normal`; both generators
accept the alias `vtight` instead. These existing ignored settings are
recorded in `KNOWN_UNMAPPED`; changing
any generator remains separate work. Other exceptions normally represent
fallbacks/defaults whose output equals the nonsense fallback.

The `dialogs` suite runs integrity controls too: a real keyword/default/typo,
a stale exception, stderr-only behavior, fresh directories, fatal generators
and empty selections. The generator proof is a verdict comparison, not a
chemistry validation or a byte-deck comparison between languages.
