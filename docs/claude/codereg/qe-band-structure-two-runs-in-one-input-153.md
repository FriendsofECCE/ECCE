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
- `ES.Runtype.PW.Dos` adds a third part, `! ecce-dos n1 n2 n3 width` (`calculation = 'nscf'`), after the bands. `qe.bands`
  makes the curve itself (no `dos.x`). Tetrahedra need the whole grid: it is unfolded with the `cryst. s( n)` matrices that
  `verbosity = 'high'` prints (rows times k), where a second bracket on a row is a fractional translation. If the weights
  do not agree with the unfolding there is no curve, only a line on stderr.
- The user's `QuantumESPRESSOCommand` must contain `$inFile` and `$outFile`; gensub fails with a sentence if not.
- An SCF that stops early with status 0 must fail the job, or the second run reads a missing density.
- Not tried without a real pw.x: tetrahedra occupations, a Gamma-only SCF followed by bands, other pw.x versions.
- The band and DOS blocks end at the line pw.x writes when it saves its data: "Writing output data file" in 6.x, "Writing all to output data dir" in 7.x. A block that never sees its End is dropped at the end of the file, so a new wording loses every band property silently.
- Tests: `tests/parsers/ai_qe_test.py` (input), `tests/parsers/qe_bands_test.py`, `tests/launch/qe_bands_gensub_test.py`,
  `tests/parsers/qe_dos_test.py` (also against dos.x 6.7).
- `dos.x` with tetrahedra cuts the cells along another diagonal than ECCE (the shortest), so the curves differ on a coarse grid.
- Spin: spin up keeps the plain `BANDS`/`BANDFILL`, spin down is `BANDSBETA`/`BANDFILLBETA`; `DOS` is the sum, `DOSALPHA`/`DOSBETA`
  the parts. pw.x prints no moment for fixed occupations, so `ai.qe` appends ` moment N` to the `! ecce-` line (`qe.bands` reads it,
  and `path()` must cut it off before reading the corners). Test: `tests/parsers/qe_spin_test.py` (bcc Fe from pw.x 6.7, against dos.x).
