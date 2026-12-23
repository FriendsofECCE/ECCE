---
type: pitfall
title: "QE band structure: two pw.x inputs in one file, and the qe.desc blocks must not overlap"
area: codereg
paths: ["scripts/parsers/ai.qe", "scripts/parsers/qe.desc", "scripts/parsers/qe.bands", "scripts/gensub", "scripts/codereg/qeruntype.py", "scripts/codereg/qeruntype.dlg"]
issues: [153]
---
`ai.qe` writes the SCF input and, for `ES.Runtype.PW.Bands`, a second `calculation = 'bands'` input
into the same file, after a line `! ecce-bands <label> <index> ...`. The job script of `gensub` cuts the file at
that line, runs pw.x twice with the same `outdir`, appends the second output to the first and writes the
line as `ECCE band structure:` in front of it, which is where the `BANDPATH`/`BANDS` block of `qe.desc` begins.
- `qe.desc` opens one block at a time: the `KPOINTS` and `KEIGEN` blocks must end at "Band Structure
  Calculation" or "End of self-consistent calculation", or the second run is read as the first. `^!`
  serves as an End only when no Fermi energy is printed.
- `CPUSEC`/`ETIME` are summed over both runs.
- The user's `QuantumESPRESSOCommand` must contain `$inFile` and `$outFile`; gensub fails with a sentence if not.
- An SCF that stops early with status 0 must fail the job, or the second run reads a missing density.
- Not tried without a real pw.x: tetrahedra occupations, a Gamma-only SCF followed by bands, other pw.x versions.
- Tests: `tests/parsers/ai_qe_test.py` (input), `tests/parsers/qe_bands_test.py`, `tests/launch/qe_bands_gensub_test.py`.
