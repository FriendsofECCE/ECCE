# ECCE-SE: quick calculations with GFN2-xTB

**Purpose:** simple calculations on your own computer, for students and for
anyone who is curious, without installing another program. It gives a reasonable
structure in seconds, before you spend hours on a better method.

ECCE-SE is the semi-empirical program inside ECCE. It needs no installation and
no basis set. Its method is GFN2-xTB: quantum mechanics for the valence
electrons only, with the hardest parts replaced by fitted parameters. It covers
the elements hydrogen to radon.

## What it is for, and what not

| Good for | Not for |
|---|---|
| A first structure for a DFT calculation | Final energies |
| Comparing the shapes (conformers) of one molecule | Reaction barriers: only a rough idea |
| Molecules of 50 to 200 atoms | Which spin state is lowest: only a rough idea |
| Trying things out in class | Pictures of orbitals: the output has none |

**Never compare its energies with DFT energies.** The two count different
electrons, so the numbers differ by many Hartree. Compare only energies from the
same method, for the same atoms.

## Your first calculation: water

1. **Make a project.** In the Organizer, select your home folder and choose
   **File > New > Project...**. Enter a name and click **OK**.
2. **Make a calculation.** Select the project and choose **File > New >
   ECCE-SE Calculation...**. Enter `water` and click **OK**.
3. **Build water.** Click **Builder**. Choose **Mode > Add Structure**
   (Ctrl+7), then the library `Inorganic`, the folder
   `Small_inorganic_molecules` and `Water`. Click in the empty 3-D view to
   place it. Choose **File > Save** and close the Builder's tab.
4. **Set it up.** Select `water` and click **Editor**. **Theory:** is already
   `GFN2-xTB`. Choose **Runtype:** `GeoVib`, which finds the best shape and then
   the vibrations.
5. **Check and launch.** Click **Verify**, choose **File > Save**, then click
   **Launch...**. Leave **Machine:** at `localhost` and click **Launch**.
6. **Look.** Select `water` in the Organizer and click **Viewer**. Open the
   results from the **Properties** menu.

| Result | What to expect |
|---|---|
| **Total Energy** | −5.07054 Hartree |
| **Vibrational Frequencies** | 1540, 3642 and 3650 cm⁻¹ |
| **Dipole Moment** | 2.22 D |
| O–H bonds and the angle | 0.959 Å and 107.2° |

No frequency is imaginary, so the shape is a true minimum. The run takes less
than a second.

To go on with DFT, make an ECCE-QM calculation with this structure and choose
`GeoVib` again. It starts close to its own minimum and needs fewer steps.

## Settings

| Where | Setting | Meaning |
|---|---|---|
| **Theory Details...** | **Electronic temperature:** | 300 K. A higher value can help when the charges don't converge, often with metals |
| **Runtype Details...** | **Convergence:** | `Normal`, or `Tight` before frequencies of floppy molecules |
| **Runtype Details...** | **Maximum steps:** | 200 |

The run types are `Energy`, `Geometry`, `Vibration` and `GeoVib`.

## How long it takes

Measured with two processor cores on an office computer that was doing other
work as well:

| Atoms | Energy | Geometry | Vibration |
|---|---|---|---|
| 10 (glycine) | 0.01 s | 0.03 s (10 steps) | 0.1 s |
| 52 (a peptide) | 0.1 s | 4 s (62 steps) | 11 s |
| 102 (a peptide) | 0.7 s | 24 s (51 steps) | not measured |

Floppy molecules need more steps than rigid ones of the same size.

## Limits

- No solvent, no constraints, no transition-state search and no molecular
  dynamics.
- Frequencies only for molecules of the elements hydrogen to krypton.
- Molecules with unpaired electrons use one set of orbitals for both spins.
  The energy doesn't see that parallel spins are favoured, so don't use it to
  decide between spin states.
- A geometry optimisation ends in the nearest minimum, which need not be the
  lowest one. Try several starting shapes.

If the charges don't converge, the run ends as not converged and gives no
energy. Check the charge and the multiplicity first; then try an
**Electronic temperature:** of 1000 K. If the geometry runs out of steps, start
again from the last structure.

## ECCE-SE or xTB?

ECCE also supports the separate program [xTB](xtb.md). Both have the GFN2-xTB
method and give the same energies for the molecules tested, 33 cases.

| | ECCE-SE | xTB |
|---|---|---|
| Installation | None, comes with ECCE | Install and register it |
| Methods | GFN2-xTB | Also GFN1-xTB and GFN-FF |
| Solvent, molecular dynamics, orbital pictures | No | Yes |

ECCE-SE was written from the published equations. It is not a version of the
xTB program.

## The input file

The input, `eccese.sein`, is plain text with one keyword on each line:

```
method GFN2-xTB
runtype optfreq
charge 0
multiplicity 1
opt_conv tight
maxsteps 200
electronic_temperature 300
geometry
O  0.000  0.000  0.000
H  0.960  0.000  0.000
H -0.240  0.930  0.000
end
```

`runtype` is `energy`, `optimize`, `frequency` or `optfreq`; coordinates are in
Å. `scf_maxcycles` sets how many cycles the charges may take (250). In a
terminal, `ecce-se FILE.sein > FILE.seout` runs it, and
**File > Import Calculation from Output File...** reads the output.

## Whose work this is

**The method is not ours.** GFN2-xTB was developed by Christoph Bannwarth,
Sebastian Ehlert and Stefan Grimme. ECCE-SE follows their published method and
uses their parameters unchanged, so its energies agree with those of their
program xTB.

**The program is ours.** It was written for ECCE from the published papers. No
code of xTB was used. The parameter tables come from versions that the
authors released under the Apache 2.0 licence.

**It does not replace xTB and CREST.** For research, large systems, solvents or
difficult conformer searches, use the authors' own programs. ECCE works with
both: see [CREST](crest.md) and choose **xTB** under **File > New**.

## Citing the method

In a report, name the authors of the method:

- C. Bannwarth, S. Ehlert, S. Grimme, *J. Chem. Theory Comput.* **2019**, *15*,
  1652–1671, [doi:10.1021/acs.jctc.8b01176](https://doi.org/10.1021/acs.jctc.8b01176)
  (GFN2-xTB).
- E. Caldeweyher et al., *J. Chem. Phys.* **2019**, *150*, 154122,
  [doi:10.1063/1.5090222](https://doi.org/10.1063/1.5090222) (the dispersion
  model D4 in it).

[How to cite ECCE](citing-ecce.md) has the reference for ECCE itself.
