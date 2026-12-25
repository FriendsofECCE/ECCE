# ORCA composite methods (-3c)

The ORCA Theory Details dialog offers the composite methods of ORCA 6 in the
**Functional** list for DFT calculations: **r2SCAN-3c**, **B97-3c**,
**PBEh-3c**, **wB97X-3c** and **HF-3c**.

Each composite is defined together with its own basis set, a geometric
counterpoise correction and a dispersion correction. When one is chosen:

- the dialog shows "the composite carries its own basis" and the
  **Dispersion** choice is greyed out;
- the input file has only the composite keyword on the `!` line, for example
  `! RKS r2SCAN-3c Opt`. No basis-set keyword, no `%basis` block and no D3 or
  D4 keyword is written, so the basis set picked in the Basis Set tool is not
  used.

Choose an ordinary functional if you want to pick the basis set or the
dispersion correction yourself. HF-3c is a Hartree-Fock method and is written
as `HF-3c` without the `RKS` keyword.

## RI approximation

Next to **Auxiliary Basis**, **RI approximation** offers three choices:

- **None** (default) adds no RI keyword and leaves ORCA's method defaults in
  effect. ORCA 6.1.1 automatically enables RIJCOSX for hybrid DFT such as
  B3LYP even without an RI keyword; None does not override that default.
- **RIJCOSX** uses RI-J for the Coulomb contribution and the COSX numerical
  approximation for exchange, speeding up HF and hybrid DFT calculations.
- **RIJONX** uses RI-J for Coulomb and exact exchange without the COSX grid.
  Use it to check whether a small imaginary frequency is a COSX grid effect:
  recompute frequencies with the same method, basis and geometry using RIJONX.

The auxiliary basis applies to both RI modes and is disabled for None.
Existing calculations with **Use RIJCOSX** enabled retain RIJCOSX.

The Calculation Summary names an active RI mode in the theory line (for example
`DFT/RDFT · PBE0 D3BJ · RIJCOSX`) and shows the auxiliary basis under **CD
Fitting** in the Basis Set box; **XC Fitting** stays empty because neither mode
fits exchange.

## Broken-symmetry guess (UHF and UDFT)

For an unrestricted calculation the dialog has an **Initial Guess** box with
**Broken-symmetry guess (mix HOMO and LUMO)**. From a symmetric start, a UHF
or UKS singlet keeps the closed-shell (restricted) solution even where a
lower, spin-polarised one exists, for example in a stretched bond. Ticked,
ECCE writes `%scf GuessMix 75 end`: ORCA rotates the alpha HOMO and LUMO by
75° before the SCF, which lets it reach the broken-symmetry solution. In a
scan ORCA applies the mixing at every point, so near the equilibrium distance
the SCF still returns to the closed-shell solution. ⟨S²⟩ in the output shows
which one was found (0 closed shell; near 1 for two separated electrons of
opposite spin).

For two metal ions with opposite spins, start from
[fragments](calculation-steps.md#starting-guess-from-fragments-orca-and-gaussian-16)
instead.

## CCSD optimisations and scans

CCSD offers the Gradient and Geometry run types, so a bond can be scanned at
the CCSD level. ORCA 6.1.1 has analytic CCSD gradients for a closed-shell
reference; for an open-shell one ECCE adds `NumGrad`, and each step costs
a numerical gradient.

## Polarizability and NEB paths

In the ORCA Runtype Details, **Properties > Polarizability** works for every
run type: it adds `%elprop Polar 1` and the static polarizability tensor
appears under Properties > Polarizability (atomic units).

The run types **Transition State (NEB)**, **(NEB-CI)** and **(NEB-TS)** take
the same reactant, product and number of images; only NEB-TS uses a TS guess.
When the job has finished, the energies and structures of the converged path
are in the IRC Path panel, one point per image (the interpolated TS row of
NEB-TS is not an image).
