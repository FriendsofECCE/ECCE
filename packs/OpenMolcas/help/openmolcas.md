# OpenMolcas: bonds that break, states that cross

OpenMolcas is a free quantum chemistry program for molecules that one electron
configuration cannot describe: a bond being stretched, a diradical, an excited
state. Use it in ECCE for **CASSCF** (the electrons of a chosen set of orbitals,
the *active space*, are distributed over all arrangements), **CASPT2** (the correlation
of the other electrons added on top), and for **RHF** and **UHF** energies and
geometries. CASSCF has geometry optimisation; CASPT2 is an energy only.

## Choose the active space

1. Choose **Multiconfigurational** and **CASSCF** or **CASPT2**, then **Energy**.
2. In **Theory Details**, box **Active Space**, set **Electrons in the active orbitals** and
   **Active orbitals**, for example 4 and 4 for the two O–H bonds of water, or 2 and 2 for H₂
   pulled apart. The other electrons fill doubly occupied (inactive) orbitals; ECCE counts them.
3. **States averaged (equal weights)** is the number of states CASSCF optimises together; it must
   be above 1 for excited states. In box **CASPT2**, **With several states** chooses single-state
   (SS), multistate (MS) or extended multistate (XMS) CASPT2; with one state they are the same.
   **IPEA shift** (0.25 hartree, the usual value; 0 switches it off) and **Imaginary shift**
   (0 = none; 0.1–0.2 hartree removes intruder states) are in hartree.
4. The basis set is a name of OpenMolcas's own library; the ANO-RCC sets are the usual
   choice for CASPT2.
5. With two or more states, **UV-vis spectrum of the states (RASSI)** (ticked by default) adds a
   RASSI step: it computes the transition dipoles between the states, and the **UV-vis Spectrum**
   (group *Electronic spectra*) then shows each excitation from the lowest state with its oscillator
   strength. With CASPT2 the excitation energies are the CASPT2 ones (SS, MS or XMS, as chosen) and
   the oscillator strengths come from the CASSCF (SS) or rotated (MS, XMS) wave functions.

The active orbitals are the ones just above the doubly occupied orbitals of the SCF, in order of
energy. Check the **natural orbital occupations** of the result: an active orbital with an occupation
near 2 or near 0 does nothing, and a larger active space may be needed.

## Results

| Property | What it is |
|---|---|
| Total energy | the best energy of the run: CASPT2, else CASSCF, else SCF |
| CASPT2 energy | the energy of the first state (CASSCF's is the standard CASSCF energy) |
| CASSCF and CASPT2 state energies | one value for each state of the average, as a plot |
| Natural orbital occupations | of the first state, one value for each active orbital |
| UV-vis Spectrum | excitations from the lowest state (eV) and their oscillator strengths, with two or more states |
| Geometry trace and energies | of an optimisation, step by step |

## Install OpenMolcas

OpenMolcas does not come with ECCE. On Debian: `apt install openmolcas`. Name the program,
`pymolcas` with its full path, in **Register Machines**.

## Good to know

- No symmetry is used, so orbitals are counted for the whole molecule.
- The memory is in GB for the whole job.
- CASPT2 gradients are not offered; optimise with CASSCF.
- The states of the average all have the multiplicity of the molecule, so the spectrum has only
  spin-allowed excitations. Choose enough states: an excitation above the highest averaged state is missing.
- An optimisation computes the spectrum once, at the last geometry.
- The total energy of an output made outside ECCE is read; the settings are imported from its input
  echo when it is in the standard form.

## Cite

OpenMolcas: I. Fdez. Galván et al., *J. Chem. Theory Comput.* **15**, 5925 (2019).
