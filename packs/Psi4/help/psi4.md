# Psi4: what holds two molecules together

Psi4 is a free quantum chemistry program. Use it in ECCE to split the interaction
energy of two molecules into its parts with **SAPT0** (symmetry-adapted
perturbation theory). It also does energies, geometries and vibrational frequencies with HF,
DFT and MP2, coupled-cluster energies (CCSD and CCSD(T)), excited states for a UV/Vis
spectrum (TD-DFT, TD-HF and CIS) and the optical rotation of a chiral molecule with CC2.
It gives no orbitals in ECCE yet.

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

## Example: the excited states of formaldehyde

1. Build formaldehyde, H₂CO.
2. Make a new Psi4 calculation, choose **RDFT**, the basis set **def2-SVP** and **Energy**.
3. In **Theory Details**, choose the functional **PBE0**, tick **Calculate excited states**,
   set **Number of states** to 5 and tick **Tamm-Dancoff approximation**. Launch it; the run
   takes under a minute.
4. Open **UV/Vis Spectrum** (group Electronic spectra) among the properties. The table
   lists the states with their energy, wavelength and oscillator strength f; click a state
   to see which orbitals it comes from.

With PBE0/def2-SVP at a near-equilibrium structure:

| State | eV | nm | f | Orbitals |
|---|---|---|---|---|
| 1 | 4.03 | 307 | 0.0000 | 8 → 9 (HOMO → LUMO) |
| 2 | 8.56 | 145 | 0.1666 | 8 → 10 |
| 3 | 9.26 | 134 | 0.0019 | 6 → 9 |

The first state is the n → π* excitation of the C=O group: the electron goes from the
oxygen lone pair to the π* orbital. Its f is zero because the transition is forbidden by
symmetry, so it is in the table but not in the spectrum. The higher states need a basis set
with diffuse functions (an aug- set) to be meaningful.

**Singlets and triplets** gives N states of each spin; **Triplets** gives triplets only. Both
need a restricted reference (RHF or RDFT); an open shell (UHF, UDFT) gives its states
without a spin name. With **RHF** the method is TD-HF, or CIS with Tamm-Dancoff. Psi4
has no excited states for TPSS and wB97X-V. The states are computed at the final
structure of a **Geometry** run and at the structure as it is in an **Energy** run; other
run types have none. The molecule is run without symmetry, so the states are the lowest N
whatever their symmetry, and the UV/Vis panel shows the spin, not the symmetry.

## Optical rotation with CC2

The specific rotation [α] is the angle by which a chiral substance turns the plane of
linearly polarised light, in deg dm⁻¹ (g/mL)⁻¹. Psi4 calculates it from the CC2 linear
response.

1. Make a new Psi4 calculation, choose the theory **RCC2** and the run type **Property**.
2. Choose a basis set with diffuse functions, such as aug-cc-pVDZ: [α] depends strongly
   on them.
3. In **Run Type Details**, the box **Optical Rotation** holds the wavelengths in nm
   (589.3, the sodium D line, unless you give others, such as `589.3 355`) and the gauge.
4. Open **Optical Rotation** (Electric properties): one row per wavelength, one column
   per gauge.

The length gauge, `[alpha](length)`, depends on where the origin of the coordinates is;
the modified velocity gauge, `[alpha](MVG)`, does not, and is the one to quote. ECCE
keeps the molecule where the Builder put it. The mirror image gives the same values with
the opposite sign. CC2 is an expensive method, and each wavelength adds a set of response
equations: methyloxirane, ten atoms, at two wavelengths took about ten minutes in cc-pVDZ
on four cores, and aug-cc-pVDZ is several times slower, so run such jobs on a cluster.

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
  Its excited states are, but the orbitals of a transition only when it was run without symmetry.

## Cite

D. G. A. Smith et al., *J. Chem. Phys.* **152**, 184108 (2020). SAPT0: T. M. Parker et al.,
*J. Chem. Phys.* **140**, 094106 (2014). Optical rotation: T. D. Crawford, *Theor. Chem. Acc.*
**115**, 227 (2006); modified velocity gauge: T. B. Pedersen et al., *Chem. Phys. Lett.* **393**,
319 (2004).
