# First calculations with other programs

Each program here follows [the same five steps](first-calculation.md). The
numbers are from the finished examples in ECCE (**File > Open Example
Calculations**), which you can open and look at without the program.

## NWChem

**Good for** molecules, and for large jobs on a cluster. **Try** methane:
theory `RDFT` with B3LYP, basis set `6-31G*`, run type `GeoVib`. **Look at**
**Vibrational Frequencies**: nine vibrations but only four different values,
1373, 1593, 3053 and 3163 cm⁻¹, because methane is so symmetric. The total
energy is −40.5184 Hartree. **Common mistake:** keeping the
functional **Theory Details...** opens with, PBE0, and then comparing with
these B3LYP numbers.
More: [The steps of a calculation](calculation-steps.md) uses NWChem.

## xTB

**Good for** a quick first shape, also of large molecules. **Try** water with
GFN2-xTB and `GeoVib`; it takes a second or so. **Look at** the three
vibrations, 1539, 3643 and 3651 cm⁻¹, and the total energy, −5.0705 Hartree.
**Common mistake:** comparing this energy with one from another method. xTB
leaves out the inner electrons, so its zero is a different one.
More: [xTB](xtb.md).

## MOPAC

**Good for** very fast estimates, and for heats of formation. **Try** ammonia
with PM7 and `GeoVib`. **Look at** the heat of formation, −17.8 kJ/mol.
**Common mistake:** reading the heat of formation as a total energy. It is
measured from the elements, so it is a small number and can have either sign.
More: [Running codes on Linux](running-codes-on-linux.md).

## Quantum ESPRESSO

**Good for** crystals, metals and surfaces, where the atoms repeat without
end. **Try** bulk silicon, two atoms in a cell; it runs in seconds. **Look
at** the total energy (−45.6784 Hartree in the walkthrough; there is no
finished example of it) and at how it changes with the
cutoff and the k-points. **Common mistake:** trusting a result before that
check. More: [Your first Quantum ESPRESSO calculation](qe-first-calculation.md).

## CP2K

**Good for** large periodic systems: liquids, molecular crystals, surfaces.
There is no finished example in ECCE yet. **Try** one water molecule in a box
with 1 nm sides. **Common mistake:** a box so small that the molecule feels
its own copies. More: [the SCF loop](cp2k-scf.md) and
[basis sets and potentials](cp2k-basis-potential.md).

## LAMMPS

**Good for** molecular dynamics of materials and of simplified, coarse-grained
models. There is no walkthrough here yet; learn the tasks with
[GROMACS](gromacs-first-calculation.md) first, since the study has the same
steps. **Common mistake:** a force field that does not cover all the atoms in
your system. More: the LAMMPS page of this help, if it is installed.
