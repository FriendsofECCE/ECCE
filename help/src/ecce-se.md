# ECCE-SE: quick calculations with GFN2-xTB

ECCE-SE calculates energies, optimised structures and harmonic vibrational
frequencies of molecules with the GFN2-xTB method. It covers the elements
hydrogen to radon and is included in ECCE, so that no additional software is
required. The structure of a molecule with 50 atoms is optimised within seconds
on a laptop, and one with 100 atoms in less than a minute.

## Applications

- Starting structures for density functional calculations
- Structures and relative energies of conformers
- Structures of molecules with up to several hundred atoms, for which density
  functional calculations are time-consuming
- Harmonic frequencies, zero-point energies and thermochemical corrections

GFN2-xTB treats the valence electrons explicitly. Its total energies are
therefore compared only with other GFN2-xTB energies, and not with those of
ECCE-QM or other programs that treat all electrons.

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

All frequencies are real, and the structure is therefore a minimum. The
calculation takes less than a second.

The structure can be used as the starting point of an ECCE-QM calculation with
the same run type, which then requires fewer steps.

## Settings

| Where | Setting | Meaning |
|---|---|---|
| **Theory Details...** | **Electronic temperature:** | 300 K. A higher value can improve the convergence of the charges, in particular for metal complexes |
| **Runtype Details...** | **Convergence:** | `Normal`, or `Tight` before a frequency calculation of a flexible molecule |
| **Runtype Details...** | **Maximum steps:** | 200 |

The run types are `Energy`, `Geometry`, `Vibration` and `GeoVib`.

## How long it takes

Measured with two processor cores of a desktop computer:

| Atoms | Energy | Geometry | Vibration |
|---|---|---|---|
| 10 (glycine) | 0.01 s | 0.03 s (10 steps) | 0.1 s |
| 52 (a peptide) | 0.1 s | 4 s (62 steps) | 11 s |
| 102 (a peptide) | 0.7 s | 24 s (51 steps) | not measured |

Flexible molecules require more steps than rigid ones of the same size.

## Limits

- Implicit solvation, constraints, transition-state searches and molecular
  dynamics are not available.
- Frequencies are available for the elements hydrogen to krypton.
- The output contains no orbitals.
- Molecules with unpaired electrons are described with one set of orbitals for
  both spins. The energy does not include the preference for parallel spins, and
  relative energies of spin states are not reliable.
- Reaction barriers are approximate and should be confirmed with a density
  functional calculation.
- A geometry optimisation leads to the nearest minimum, which is not necessarily
  the lowest. Flexible molecules should be optimised from several starting
  structures.

If the charges do not converge, the calculation is marked as not converged and
no energy is given. In this case the charge and the multiplicity should be
checked first, and then an **Electronic temperature:** of 1000 K can be tried.
If the maximum number of steps is reached, the optimisation can be continued
from the last structure.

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

## Method and implementation

ECCE-SE is an independent implementation of the GFN2-xTB method of Bannwarth,
Ehlert and Grimme, including the D4 dispersion model. The method and its
parameters are used without modification, and the energies agree with those of
the xTB program. The implementation is based on the published descriptions and
contains no source code from xTB. The parameter tables were taken from
distributions released by the authors under the Apache License 2.0.

ECCE-SE provides a small part of the functionality of xTB. For implicit
solvation, large systems and extensive conformer searches, the programs xTB and
CREST are recommended; both are supported by ECCE (see [CREST](crest.md)).

## References

Publications that report results obtained with ECCE-SE should cite:

- C. Bannwarth, S. Ehlert, S. Grimme, *J. Chem. Theory Comput.* **2019**, *15*,
  1652–1671, [doi:10.1021/acs.jctc.8b01176](https://doi.org/10.1021/acs.jctc.8b01176)
  (GFN2-xTB).
- E. Caldeweyher et al., *J. Chem. Phys.* **2019**, *150*, 154122,
  [doi:10.1063/1.5090222](https://doi.org/10.1063/1.5090222) (the dispersion
  model D4 in it).

[How to cite ECCE](citing-ecce.md) has the reference for ECCE itself.
