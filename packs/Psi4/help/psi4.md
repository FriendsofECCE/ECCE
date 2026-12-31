# Psi4: what holds two molecules together

Psi4 is a free quantum chemistry program. Use it in ECCE to split the interaction
energy of two molecules into its parts with **SAPT0** (symmetry-adapted
perturbation theory). It also does energies, geometries and vibrational frequencies with HF,
DFT and MP2, and coupled-cluster energies (CCSD and CCSD(T)). It gives no orbitals in ECCE yet.

| Part | What it is |
|---|---|
| Electrostatics | the attraction or repulsion of the unchanged charge clouds |
| Exchange | the repulsion of electrons that come too close (Pauli repulsion) |
| Induction | each molecule is polarised by the other |
| Dispersion | the correlated motion of the electrons in the two molecules |

## Example: the water dimer

1. Build two water molecules, with one O–H pointing to the other oxygen (O···O about 2.9 Å).
2. In the Builder, open **Tools > Fragments** and make each molecule a fragment.
3. Make a new Psi4 calculation, choose **SAPT0** and **Energy**, and launch it.
   The basis set, jun-cc-pVDZ, is chosen in **Theory Details**. The run takes seconds.
4. Open **SAPT Interaction Energy** among the properties.

For the dimer in Psi4's own examples the result is:

| Part | kJ/mol |
|---|---|
| Electrostatics | −37.0 |
| Exchange | +29.8 |
| Induction | −8.8 |
| Dispersion | −5.3 |
| Sum | −21.3 |

Electrostatics is the largest attraction: this is a hydrogen bond. Between two argon atoms
it is dispersion.

SAPT0 needs exactly two fragments, with every atom in one of them, and closed shells in both.

## Example: the vibrations of water

1. Build a water molecule.
2. Make a new Psi4 calculation, choose **RHF**, the basis set **def2-SVP** and the run type
   **GeoVib** (optimise, then frequencies), and launch it. The run takes under a minute.
3. Open **Vibrational Frequencies** among the properties: three modes, the bend near
   1750 cm⁻¹ and the two O–H stretches near 4150 and 4245 cm⁻¹. HF frequencies are
   about 10 % too high; this is a property of the method.
4. The spectrum in the same panel has the IR intensities (km/mol). **Thermochemistry**
   has the zero-point energy, enthalpy, entropy and Gibbs energy.

The run type **Vibration** computes the frequencies at the structure as it is. Do that only
for a structure optimised with the same theory and basis set; elsewhere the frequencies
have no meaning. Temperature and pressure of the thermochemistry (298.15 K and 1 atm)
are in **Runtype Details**.

## Example: the coupled-cluster energy of water

1. Build a water molecule.
2. Make a new Psi4 calculation, choose **RCCSD(T)**, the basis set **cc-pVDZ** and **Energy**,
   and launch it. The run takes seconds.
3. Open **Energies** among the properties. For water near its equilibrium structure:

| Part | Hartree |
|---|---|
| SCF Energy | −76.0268 |
| MP2 Energy | −76.2284 |
| CCSD Energy | −76.2380 |
| CCSD(T) Energy | −76.2410 |
| Correlation Energy (CCSD, under Components) | −0.2112 |
| (T) Correction (under Components) | −0.0030 |

The correlation energy is the CCSD energy minus the SCF energy; (T) adds the connected
triple excitations by perturbation theory. **Theory Details** has the integrals:
**Conventional** (the default), **Density fitting** or **Cholesky**. The last two are faster
for larger molecules and change the energy by about 0.1 mEh here; the SCF uses the same kind
of integrals. For an open shell choose **UCCSD** or **UCCSD(T)**, which are always
conventional. The core electrons are left uncorrelated unless you clear that box.
The cost of CCSD grows with the sixth power of the size of the molecule and that of (T)
with the seventh, so keep the molecule small.

## Install Psi4

Psi4 does not come with ECCE. Install it where the jobs run (about 2 GB):

    micromamba create -p ~/psi4/env -c conda-forge psi4

Then name the program, `~/psi4/env/bin/psi4` with its full path, in **Register Machines**.

## Good to know

- While it runs, the Progress box shows the SCF iterations, the steps of an optimisation
  with their forces and limits, and which of the seven parts of a SAPT0 run is under way:
  the pair, each molecule alone, then the four parts of the energy.
- The memory is in GB for the whole job.
- Where Psi4 has no analytic second derivatives for a theory, it computes the frequencies from
  the gradients of displaced structures, one gradient for each; that takes longer.
- Dipole moment and charges are those of the HF or DFT density. For an MP2 or coupled-cluster energy this is the HF density.
- Each element can have its own basis set. A set Psi4 has in its library is named in the
  input; a def2 set brings its effective core potentials. Any other set is written into the
  input, and then it must have no effective core potentials.
- The total energy and the coupled-cluster parts of an output made outside ECCE are not read; the SAPT parts are.

## Cite

D. G. A. Smith et al., *J. Chem. Phys.* **152**, 184108 (2020). SAPT0: T. M. Parker et al.,
*J. Chem. Phys.* **140**, 094106 (2014).
