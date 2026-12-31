---
type: pitfall
title: "GPAW log: energies are relative to the PAW atoms, one block per SCF, and a failed run still prints 'Memory usage'"
area: codereg
paths: ["packs/GPAW/parsers/gpaw.desc", "packs/GPAW/parsers/gpaw.results", "packs/GPAW/parsers/gpaw.expt", "packs/GPAW/parsers/ai.gpaw", "scripts/parsers/ai_common.py", "tests/packs/gpaw_pack_test.py"]
issues: [1545]
---
- The energy under "Energy contributions relative to reference atoms: (reference = R)" is relative to
  the isolated PAW atoms; R is on the heading line. `TE` is `(R + Extrapolated) / 27.2114` in hartree
  (the energy at zero smearing, what ASE's `get_potential_energy()` and the BFGS log call the energy).
  That is a frozen-core total energy: comparable between GPAW runs with the same functional and datasets only.
- Every SCF prints `Positions:`, the energy block, `Fermi level:` and (after `get_forces()`) `Forces in eV/Ang:`.
  The `Positions:` block comes first, so frame k and energy k of an optimisation belong together, and
  the counts are equal: the converged step has no further SCF. An Energy run therefore also has one frame.
- A .desc entry owns the line its Begin matches; the energy block, the positions and the forces are
  separate lines, so `TE`/`TEVEC` share one entry and `GEOMTRACE`, `EGRADVEC` have their own.
- Forces are eV/Angstrom and are forces: `EGRADVEC` is `-F * 0.529177 / 27.2114` (hartree/bohr).
- A spin-polarised run with a fixed moment prints `Fermi levels: up, down` (the first is read) and
  `Total magnetic moment: (0.0, 0.0, m)`; the moment is the last number. The `Magnetic moment:` line at the
  top is the starting value.
- ASE's `BFGS(logfile='-')` prints `BFGS:  step  time  energy  fmax` and nothing at the end, so ai.gpaw
  prints `Optimizer converged` or `Optimizer did not converge` itself, then `ECCE: GPAW script finished`.
- GPAW's own log ends with `Memory usage:` and `Date:` even when the run failed (a missing PAW dataset
  gave a Python traceback and those two lines), so `NORMAL_END` is the script's last line.
- The `Input parameters:` block lists only what differs from GPAW's defaults (`mode: lcao`, `xc: PBE`,
  `kpts: [2 2 2]`, `occupations: {..., width: 0.1}`, `basis: dzp`, `charge:` when not 0); a missing
  `mode` is the finite-difference mode (FD; `h:` only when the spacing was given). The banner's `|__ |  _|___|_____|` is the
  verifypattern (grep reads it as plain text: `|` is a literal in a basic regular expression).
- GPAW 25.1 accepted every script syntax ai.gpaw writes (`mode=PW(300)`, `mode='lcao'`, `FermiDirac(w, fixmagmom=True)`,
  `convergence={'maximum iterations': n}`, `atoms.center(vacuum=v)`). Lawrencium has no dataset, which is the
  failing input of the test. `gpaw -P n python` is the MPI start.
- SJM (constant potential) raises "System must be non-periodic perpendicular to dipole-layer" unless
  `pbc=[True, True, False]`, and NotImplementedError for plane waves (real-space modes only). It prints a
  full "Energy contributions" block for every attempt at the potential, but `Positions:` only once per
  geometry; after `Extrapolated:` come the dipole work functions, the cavity lines and the
  `Legendre-transformed energies` block (` N (excess electrons):`, ` mu (workfunction, eV):`,
  ` (Grand) extrapolated:`, relative to the same reference), then the eigenvalues. So the TE block of
  gpaw.desc ends at the eigenvalue heading (`Band  Eigenvalues`, `Showing all/only first 2 kpts`, the
  spin `Up  Down` heading, or `Spin contamination` before it), not at `Extrapolated:`, and TEVEC is not
  published under SJM (its frames would outnumber GEOMTRACE's). GPAW_NEW logs print the eigenvalues
  differently; ECCE writes old-API scripts.
