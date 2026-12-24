# Your first ORCA calculation

**Purpose:** see the infrared spectrum and the orbitals of benzene, and learn
why most of its vibrations do not show in the infrared.

ORCA is good for molecules of many kinds: organic molecules, metal complexes
and spectra. You install it yourself; see [Linux](running-codes-on-linux.md),
[macOS](running-codes-on-macos.md) or [Windows](running-codes-on-windows.md).
The stored example took two minutes on four cores.

## Steps

1. **Make a calculation.** Select a project in the Organizer and choose
   **File > New > ORCA Calculation...**. Enter `benzene` and click **OK**.
2. **Build benzene.** Click **Builder** and choose **Mode > Add Structure**
   (Ctrl+7). Choose the library `Small_organic_molecules`, the folder `Arenes`
   and `Benzene`, then click in the 3-D view. Choose **File > Save** and close
   the Builder's tab.
3. **Set it up.** Click **Editor**. Choose **Theory:** `RDFT` and
   **Runtype:** `GeoVib`. Under **Basis Set**, click **Quick Basis Menu** and
   choose `6-31G*`. In **Theory Details...**, set **Functional:** to `B3LYP`.
4. **Check and launch.** Click **Verify**, choose **File > Save** and click
   **Launch...**. Set **Processors:** to the number of cores you want to use,
   at most what your computer has, and click **Launch**.
5. **Look.** When the state is **Complete**, click **Viewer** and use the
   **Properties** menu.

## What to look at

| In the Properties menu | What to expect |
|---|---|
| **Energies** | **Total Energy** −232.0897 Hartree |
| **Vibrational Frequencies** | 30 vibrations, the lowest at 415 cm⁻¹, none imaginary |
| **MOs** | The highest occupied orbitals are a pair with the same energy |

Look at the **Graph** tab of the frequencies. Below 1000 cm⁻¹ there is one
strong band, at 693 cm⁻¹. In this vibration all the hydrogen atoms move out
of the ring's plane together. Most of the others have no height, because they
do not change the dipole moment of such a symmetric molecule.

Many frequencies come in pairs, such as 415 and 415 cm⁻¹. This too is the
symmetry of the ring.

The finished calculation is `benzene` in the project
`Examples/Getting_Started`.

## A common mistake

Asking for more than one processor without a working Open MPI (on Windows,
Microsoft MPI). ORCA then stops at once. Try with **Processors:** at 1: if
that works, the MPI installation is the problem.

## Where next

- [Composite methods](orca-composite-methods.md): good results at low cost.
- [Localised orbitals](localised-orbitals.md) and
  [the MO diagram](mo-diagram.md): two ways to see the bonds.
