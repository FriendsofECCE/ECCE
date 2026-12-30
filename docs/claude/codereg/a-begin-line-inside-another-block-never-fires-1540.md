---
type: pitfall
title: "A Begin line that lies inside another entry's block never starts a block; replay the .desc to see it"
area: codereg
paths: [".desc", "scripts/eccejobmonitor", "tests/parsers/eccejobmonitor_sim.py", "packs/OpenMolcas/parsers/openmolcas.desc"]
issues: [1540]
---
While a block is open (between its Begin and its End or Lines), `eccejobmonitor`
feeds every line to that block and tries no other entry's Begin on it. Only
[PROGRESS] entries see every line. In OpenMolcas the `::  RASSCF root number 1`
and `::  CASPT2 Root 1` lines sit under "Final state energy(ies):" and "Total
CASPT2 energies:", so ECAS/ECASPT2 entries of their own never fired, and TE stayed
the SCF energy of every CASSCF run. Store such a value from the enclosing block
(openmolcas.results emits ECAS and TE from the MCSTATES block).

A pack test that runs each entry on the output by itself does not see this, nor
the first-Begin-wins rule (`a-desc-parse-types-begin-value-is.md`). Replay the
output with `tests/parsers/eccejobmonitor_sim.py` (`replay`, `run_parser`): held
back blocks (Frequency=last) reach the parser at the end of the run, in .desc
order (`MsgSendBlockFlush`), after every Frequency=all block.
