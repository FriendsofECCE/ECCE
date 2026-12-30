# GPAW: DFT with plane waves or atomic orbitals

GPAW is a density-functional program that treats molecules, solids and surfaces
with the same methods. In ECCE it gives the **energy** and the **geometry
optimisation** of a molecule or of a periodic cell, with the orbitals expanded in
plane waves (**PW**) or in atomic orbitals (**LCAO**). The core electrons are
replaced by PAW datasets that come with GPAW.

## Run a calculation

1. Build the molecule, or a crystal in the Periodic Builder. A structure with a
   unit cell is calculated as periodic in all three directions; a structure
   without one is a molecule.
2. In the Calculation Editor choose Category **DFT** and Theory **PW** or **LCAO**,
   then Run Type **Energy** or **Geometry**.
3. In **Theory Details** set:
   - **Functional**: LDA, PBE (the default), RPBE or PBEsol.
   - **Plane-wave cutoff** (PW only, eV, default 400): the kinetic energy of the
     largest plane wave. Raise it until the energy no longer changes.
   - **LCAO basis** (LCAO only): dzp (double-zeta with polarisation, the default),
     szp or sz. LCAO is much faster than PW and less accurate.
   - **k-points** (periodic cell only): three whole numbers, the k-point grid along
     the three reciprocal axes, for example `2 2 2`. A molecule uses the Gamma point.
   - **Smearing width** (eV): the Fermi-Dirac width that spreads the occupation
     over the levels near the Fermi level. Default 0.1 eV for a periodic cell and
     0.01 eV for a molecule; the energy printed is the one extrapolated to zero width.
   - **Vacuum around the molecule** (Å, default 5): the molecule is put in a box with
     this much space on every side.
   - **Max. Iterations**: the limit of SCF cycles.
4. For **Geometry**, **Runtype Details** gives the maximum number of steps (100) and the
   force criterion (0.05 eV/Å). The atoms are moved by the BFGS optimiser of ASE; the
   cell stays fixed.

**Charge and multiplicity** are those of the structure. A multiplicity above 1 makes the
calculation spin-polarised, with starting magnetic moments that add up to the number
of unpaired electrons; for a molecule that number is kept fixed. A molecule whose electron
count does not fit its multiplicity is refused with the reason.

## Results

| Property | What it is |
|---|---|
| Total energy | the energy of the run in Hartree, with the PAW reference energy of the atoms added |
| Energy gradient | the forces of the last step, as a gradient in Hartree/Bohr |
| Fermi level | in eV |
| Total magnetic moment | of a spin-polarised run, in Bohr magnetons |
| Geometry trace and energies | of an optimisation, step by step |

## Install GPAW

GPAW does not come with ECCE and runs on Linux and on clusters only. On Debian:
`apt install gpaw gpaw-data`; with conda: `conda install -c conda-forge gpaw`. Name the
program, `gpaw` with its full path, in **Register Machines**. With more than one processor
ECCE starts it as `gpaw -P <n> python`, which needs an MPI build.

## Good to know

- The input is a Python script, `gpaw.gpawpy`. A script edited by hand runs as it is; the
  settings in the Calculation Editor are not read back from it.
- The total energy includes the energy of the PAW reference atoms, so it is a
  frozen-core total energy and can be compared between calculations with the same
  functional and the same PAW datasets, not with other programs.
- An output made outside ECCE (`gpaw python script.py > log`) is imported; the energy,
  forces, geometry and Fermi level are read from the log, and the settings from its header.
- Not yet offered: constant-potential electrodes (SJM), DFT+U, GW and BSE, frequencies and
  orbital plots. They come in later versions.

## Cite

GPAW: J. Enkovaara et al., *J. Phys.: Condens. Matter* **22**, 253202 (2010);
J. J. Mortensen et al., *J. Chem. Phys.* **160**, 092503 (2024).
