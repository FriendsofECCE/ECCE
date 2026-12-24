# Input and output files

A program reads one text file, the input, and writes another, the output.
ECCE writes the input from your choices in the editor and reads the results
from the output. You rarely need to touch either, but reading them shows
you exactly what was calculated, and an error message is always in the output.

- **See the input:** open the calculation in the editor. The right-hand area
  shows it under **Input file**. **Final Edit...** opens it for changes by
  hand.
- **See the output:** choose **Output file** in the same area, or select the
  calculation in the Organizer and choose **Run Mgmt > View Output File...**.

## What an input looks like

Every input says the same four things: the molecule with its charge and spin,
the method, the basis set and the task. This is water for ECCE-QM:

```
title Water, B3LYP/6-31G*, optimisation and frequencies
charge 0
multiplicity 1
method b3lyp
basis 6-31G*
runtype optfreq
geometry
 O     0.0000000000     0.0000000000     0.1200000000
 H     0.0000000000     0.7600000000    -0.4800000000
 H     0.0000000000    -0.7600000000    -0.4800000000
end
```

The coordinates are x, y and z in Å. In the other programs the same choices
look like this, taken from the finished examples:

| Your choice | ORCA | Gaussian 16 | NWChem |
|---|---|---|---|
| Method and basis set | `! B3LYP 6-31G*` | `#p B3LYP/6-31+G(d)` | `xc b3lyp` and `* library 6-31G*` |
| Run type `GeoVib` | `Opt Freq` | `Opt Freq` | `task dft optimize`, `task dft freq` |
| Charge and spin | `* xyz 0 1` | `-1 1`, above the atoms | `charge`, and `mult` in the `dft` block |
| Processors | `%pal nprocs 4 end` | `%NProcShared=4` | not in the input |
| Memory | `%maxcore 2000` (MB for each core) | `%Mem=6GB` | `memory 2000 mb` |

You enter memory in GB in ECCE; it writes the unit each program expects. The
file ECCE writes may hold more lines, which ask for results the Viewer shows.

GROMACS is different. It needs a structure, a topology (which atoms are
bonded, and the forces between them) and a file of run settings with lines
such as `nsteps = 2000`. ECCE makes all three; see
[Your first GROMACS calculation](gromacs-first-calculation.md).

## What an output looks like

An output is long, from a few hundred to many thousand lines. Look for three
things: did it end normally, did it converge, and what is the energy?

| Program | The line with the energy | A finished run says |
|---|---|---|
| ECCE-QM | `energy_total` | `converged yes`, and `opt_converged yes` for an optimisation |
| ORCA | `FINAL SINGLE POINT ENERGY` | `ORCA TERMINATED NORMALLY` |
| Gaussian 16 | `SCF Done:` | `Normal termination` |
| NWChem | `Total DFT energy` or `Total SCF energy` | `Total times` in the last lines |

In a geometry optimisation the energy line comes once for every step; the last
one counts. Energies are in Hartree; 1 Hartree is 2625.5 kJ/mol.

ECCE reads the energies, the geometry at each step, the orbitals, the charges
and the frequencies, and puts what it finds in the Viewer's **Properties**
menu. A result that the program did not print cannot appear there. For an
output made outside ECCE, see
[Importing a calculation](importing-a-calculation.md).

## A common mistake

Taking the last energy of a run that did not finish. The number is there, but
it is not the result. Look at the run state first; see
[Run states](run-states.md).

## The full formats

[ECCE-QM input and output files](ecce-qm-files.md) lists every keyword and
line. For the other programs, read the maker's own manual.
