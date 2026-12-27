# OpenMolcas: bonds that break, states that cross

OpenMolcas is a free quantum chemistry program for molecules that one electron
configuration cannot describe: a bond being stretched, a diradical, an excited
state. Use it in ECCE for **CASSCF** (the electrons of a chosen set of orbitals,
the *active space*, are distributed over all arrangements), **CASPT2** (the correlation
of the other electrons added on top), and for **RHF** and **UHF** energies and
geometries. CASSCF has geometry optimisation; CASPT2 is an energy only.

## Choose the active space

1. Choose **Multiconfigurational** and **CASSCF** or **CASPT2**, then **Energy**.
2. In **Theory Details** set the active electrons and orbitals, for example 4 and 4
   for the two O–H bonds of water. The other electrons are put in doubly occupied orbitals.
3. **States** is the number of states in the state average; it must be above 1 for
   excited states. **CASPT2 variant**: single-state (SS), multistate (MS) or extended
   multistate (XMS) CASPT2. With one state they are the same.
4. The basis set is a name of OpenMolcas's own library; the ANO-RCC sets are the usual
   choice for CASPT2.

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
| Geometry trace and energies | of an optimisation, step by step |

## Install OpenMolcas

OpenMolcas does not come with ECCE. On Debian: `apt install openmolcas`. Name the program,
`pymolcas` with its full path, in **Register Machines**.

## Good to know

- No symmetry is used, so orbitals are counted for the whole molecule.
- The memory is in GB for the whole job.
- CASPT2 gradients are not offered; optimise with CASSCF.
- The total energy of an output made outside ECCE is read; the settings are imported from its input
  echo when it is in the standard form.

## Cite

OpenMolcas: I. Fdez. Galván et al., *J. Chem. Theory Comput.* **15**, 5925 (2019).
