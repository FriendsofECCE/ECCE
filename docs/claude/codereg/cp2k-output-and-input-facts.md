---
type: pitfall
title: "CP2K 2025.1: a trajectory to the output is FILENAME __STD_OUT__ (not =__STD_OUT__), an unconverged SCF aborts the run, OT line-search rows have no energy change, and three more"
area: codereg
section: "Pitfalls found more than once (check for siblings)"
paths: ["scripts/parsers/ai.cp2k", "scripts/parsers/cp2k.desc", "scripts/parsers/cp2k.geomtrace", "scripts/parsers/verifyinput"]
issues: [329]
---
Found by running CP2K 2025.1 (Debian `cp2k` 2025.1-1.1), not from the manual:

- **`FILENAME __STD_OUT__` writes the frames into the output; `FILENAME =__STD_OUT__` makes a file
  named `__STD_OUT__`** (a leading `=` means "this exact name, no project prefix"). The
  frames then arrive as an atom count, ` i = N, E = <energy>`, the atom rows and a blank line,
  so one `.desc` entry (`[GEOMTRACE][TEVEC]`, End = blank line) reads geometry and energy
  together and the two vectors have the same length. The starting geometry is not a frame
  (`cp2k.startgeom` keeps it from the table of atoms; its section has a first name
  of its own, see `desc-first-name-picks-the-script.md`. Up to 2023.1 the energy line
  says `(a.u.):` or `[a.u.]:` for `[hartree]`; and it is stored before frame 1):
  the first is printed after the first move (the same offset as in `-pos-1.xyz`). The
  energy on a frame line is that of the frame's own geometry.
- **An SCF that does not converge in `MAX_SCF` stops the whole run** (`[ABORT] SCF run NOT
  converged`, then `MPI_ABORT`), unless `IGNORE_CONVERGENCE_FAILURE` is set. FM NiO and MnO with
  U, UKS and an atomic guess did not converge with DIIS and `FULL_SINGLE_INVERSE` in 100 steps;
  CG with `FULL_ALL` converged in about 190 steps for the first geometry and 30 to 50 after
  that. Silicon with an SZV basis did not converge at all with OT/DIIS; DZVP did. Hence the OT
  minimizer and preconditioner are choices in Theory Details and `MAX_SCF` defaults to 100.
- **OT line-search rows** (`38 OT LS  0.57E+00  0.3   <blank>   -184.9...`) have no convergence
  and no change column; the SCF-step patterns require both and skip them. With OT off the
  method column is `Broy./Diag.` (one word), with OT it is `OT DIIS` (two).
- **`cp2k --check <file>`** parses an input and prints `SUCCESS` without running it, so every deck of
  the test is checked by CP2K's own parser.
- **The input checker counts "element and three numbers" lines as atoms**, and `A`, `B` and `C`
  of a `&CELL` are elements (boron, carbon): the cell vectors are written `A [angstrom] x y z`,
  which the pattern does not match.
- **Forces are printed as `FORCES| Atomic forces [hartree/bohr]` only when `&FORCE_EVAL/&PRINT/&FORCES`
  asks** (ENERGY_FORCE and GEO_OPT write it, ENERGY alone does not); the gradient is minus
  that, in the same unit. The Mulliken table of an unrestricted run has four columns after
  the kind (alpha, beta, net charge, spin moment), a restricted one two; Hirshfeld's net
  charge is the last column in both.
- **The Hirshfeld table never says which shape function made it** (#669). CP2K's default is
  `GAUSSIAN`, which gave Na -1.02 (Mulliken +0.82) for sodium niobate; `SHAPE_FUNCTION DENSITY`
  gives Na +0.24, Cl -0.23 for a NaCl cell (CP2K 2025.1, keyword accepted in `&DFT/&PRINT/&HIRSHFELD`).
  `ai.cp2k` writes DENSITY and `ECHO_INPUT` (the only place the shape appears is the echoed input);
  `cp2k.hirshfeldfile`, a `File=cp2k.cp2kout` entry, emits `HIRSHFELD` for DENSITY and
  `HIRSHFELDGAUSS` for anything else, including no echo. Without the echo nothing
  decides it: the output table (even its `Ref Charge` column) is the same for both shapes,
  and the parser sees only the output, not the deck. The menu title therefore says only
  "not marked as atomic densities", never "Gaussian"; the key name is historical.
- **A failed job's reason** (`matchCp2kError` in `include/comm/JobFailureReason.H`) comes from the
  `[ABORT]` box every CP2K error ends in: the text beside the `\___/` drawing, wrapped over
  lines. A run that hit `MAX_SCF` gets advice and the step count from the "Leaving inner SCF
  loop after reaching N steps" line before the box. Fixtures: real tails in
  `tests/jobstore/fixtures/synthetic/cp2k-*.cp2kout`.
- **CalcEd's `gui KEY VALUE` script command sets a value but not the field's enabled flag**, and a
  disabled field is not exported to the `.param`. The DFT+U rows start disabled (no element
  typed), so a script cannot switch U on that way; the generator test covers U, and the editor
  test leaves it out.
- **Cube files need no parser** (#592): the job store copies every `*.cube`, and the EDML line
  `<Output type="property" ...gaussian-cube">CUBE</Output>` gives the calculation the Cube File panel.
  `SingleGrid` is a rectangular box, so `PropGrids::readCubeFile` refuses skewed axes.
