# ORCA composite methods (-3c)

The ORCA Theory Details dialog offers the composite methods of ORCA 6 in the
**Functional** list for DFT calculations: **r2SCAN-3c**, **B97-3c**,
**PBEh-3c**, **wB97X-3c** and **HF-3c**.

Each composite is defined together with its own basis set, a geometric
counterpoise correction and a dispersion correction. When one is chosen:

- the dialog shows "the composite carries its own basis" and the
  **Dispersion** choice is greyed out;
- no basis set has to be chosen: the Basis Set buttons are greyed out, the box
  shows "Own basis set of r2SCAN-3c", and the calculation can be launched. A
  basis set chosen before is removed. After a change back to an ordinary
  functional, a basis set has to be chosen again;
- the input file has the composite keyword on the `!` line, for example
  `! RKS r2SCAN-3c Opt PrintBasis`. No basis-set keyword, no `%basis` block and
  no D3 or D4 keyword is written. `PrintBasis` makes ORCA list the basis set in
  the output, from which ECCE draws the orbitals.

Choose an ordinary functional if you want to pick the basis set or the
dispersion correction yourself. HF-3c is a Hartree-Fock method and is written
as `HF-3c` without the `RKS` keyword.

**B97-D3**, **wB97X-D3**, **wB97X-V**, **wB97M-V** and **B97M-V** also carry
their own dispersion term (D3, or the VV10 non-local correlation), so the
**Dispersion** choice is greyed out for them as well and no D3 or D4 keyword
is written; a stored choice from before is left out with a note. The input
checker marks a hand-edited `!` line that adds D3 or D4 to one of these, or
to a composite, as a problem.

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
`RDFT · PBE0 D3BJ · RIJCOSX`) and shows the auxiliary basis under **CD
Fitting** in the Basis Set box; **XC Fitting** stays empty because neither mode
fits exchange.

## Excited states (TD-DFT)

**Calculate excited states** in the **Excited States (TD-DFT)** box gives the
excited states of the structure in the calculation, in an **Energy** run.
With any other run type (an optimisation, frequencies, a gradient, a reaction
path or a conformer search) ORCA would follow the first excited state instead
of the ground state, so ECCE writes no input and says so. To get the excited
states of an optimised structure, optimise it first without excited states,
then make an Energy calculation of the result with the box ticked. The input
checker marks a hand-edited input with `%tddft` and `Opt`, `Freq` or another
such keyword as a problem unless `%tddft` names the state to follow with
`iroot`.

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
run type except Conformer Search (GOAT), which has no Properties box: it adds `%elprop Polar 1` and the static polarizability tensor
appears under Properties > Polarizability (atomic units).

The run types **Transition State (NEB)**, **(NEB-CI)** and **(NEB-TS)** take
the same reactant, product and number of images; only NEB-TS uses a TS guess.
When the job has finished, the energies and structures of the converged path
are in the IRC Path panel, one point per image (the interpolated TS row of
NEB-TS is not an image).

## Conformer search with GOAT

The run type **Conformer Search (GOAT)** finds the low-energy conformers of a
molecule with GOAT, the global optimisation algorithm of ORCA 6 (B. de Souza,
*Angew. Chem. Int. Ed.* 2025, **64**, e202500393,
[doi:10.1002/anie.202500393](https://doi.org/10.1002/anie.202500393)). From an
optimised structure, GOAT pushes the molecule uphill in energy in random
directions until it crosses into another valley, and optimises it there. Several
such searches run at the same time, and the rounds are repeated until the lowest
energy no longer changes.

The run type is available for Hartree-Fock, DFT and the composite methods, and
for the tight-binding methods GFN2-xTB (C. Bannwarth, S. Ehlert, S. Grimme,
*J. Chem. Theory Comput.* 2019, **15**, 1652–1671,
[doi:10.1021/acs.jctc.8b01176](https://doi.org/10.1021/acs.jctc.8b01176)) and
GFN-FF. A search takes hundreds of geometry optimisations, so a fast method is
the usual choice: GFN2-xTB, or HF-3c. For 1-propanol (12 atoms) the search with
GFN2-xTB took 3.5 minutes on 2 processors and gave five conformers within
3 kcal/mol (12.6 kJ/mol).

**Runtype Details** has two settings:

- **Energy window** (25 kJ/mol by default): conformers higher than this above
  the lowest are not kept.
- **Converge the conformational entropy too (slower)**: writes `GOAT-ENTROPY`
  instead of `GOAT`. The search then continues until the entropy of the ensemble
  is converged as well.

The conformers appear under **Properties > Conformers**, with the relative energy
and the Boltzmann population of each at 298.15 K. The populations count every
conformer once, as ORCA does; mirror images and rotamers are not weighted. The
lowest conformer is the final structure of the calculation. A workflow step can
start from the best conformers, for example to optimise them again with DFT:
the order often changes with the method.

GFN2-xTB and GFN-FF need the `xtb` program on the machine that runs the job. The
job uses `otool_xtb` in the ORCA folder if it is there, then the program named by
the variable `XTBEXE`, then the **xTB** path registered for the machine, then
`xtb` on the `PATH`.

[CREST](crest.md) is a separate program for the same task; its page says which
of the two to use.
