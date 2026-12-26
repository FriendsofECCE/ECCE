---
type: pitfall
title: "CP2K hybrid: the user's CP2K command runs twice, first in cp2k-pbe/ on a copy of the input (#589)"
area: codereg
paths: ["scripts/parsers/ai.cp2k", "scripts/gensub", "scripts/codereg/cp2ktheory.dlg"]
issues: [589]
---
`ai.cp2k` writes one input with `@SET ECCE_PBE_START 0`; `gensub` runs the CP2K command first in
the folder `cp2k-pbe` on a copy with 1 there, then moves `cp2k-PBE.wfn` up. One CP2K run cannot do both.
- Do not rewrite the user's command to name another input: it can name its files in any way. A folder of its
  own lets the same text run twice, and keeps the PBE output out of the file eccejobmonitor reads.
- The subshell sets its own trap. A subshell drops the job script's trap and would die on TERM before
  its program (#855); status 130 or 143 ends the job, or Terminate would start the hybrid run.
- With `SCF_GUESS RESTART` and no file CP2K starts from atoms by itself, so a failed PBE run does not end the job.
- Files the input names relative to the run directory are not in `cp2k-pbe`; the libraries are absolute paths or
  CP2K's own data directory.
- ADMM is written with `ADMM_PURIFICATION_METHOD NONE` for OT too: `MO_DIAG` exists for OT only and its energy for a
  water molecule was 0.022 hartree away from the one of diagonalisation.
