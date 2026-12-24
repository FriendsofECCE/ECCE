---
type: map
title: "ORCA NEB-TS prints partial charges and the parser reads the last block (the TS)"
area: codereg
section: "How a property gets from disk into the Properties menu"
paths: ["scripts/parsers/ai.orca", "scripts/parsers/orca.desc", "scripts/codereg/orcaruntype.dlg", "scripts/codereg/orcaruntype.py"]
issues: [465]
---
`ChelpgToken` puts CHELPG/Hirshfeld/MBIS/NBO on the `!` line for every run
type, NEB-TS included. Checked with ORCA 6.1.1 (HCN, HF/3-21G, 4 images,
`! ... NEB-TS CHELPG Hirshfeld`): the main output holds Hirshfeld after the
NEB converged and at the end, and a CHELPG block after the NEB and after every
TS-optimisation cycle. The last block is the final TS structure, which is what
`orca.desc` keeps. So the options stay in NEB-TS, as decided on #465; the
cost is the same as for a geometry optimisation (CHELPG at each cycle; the run
took 1m53 against 1m22 without charges on 3 atoms).
