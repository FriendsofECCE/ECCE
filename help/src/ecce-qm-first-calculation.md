# Your first ECCE-QM calculation

**Purpose:** find the shape of a water molecule and the ways it vibrates. The
vibrations are what an infrared spectrum shows, so you can recognise a
molecule by them.

ECCE-QM is the quantum chemistry program inside ECCE. It is good for small
molecules and needs no installation. This run takes less than a minute.

## Steps

1. **Make a project.** In the Organizer, select your home folder and choose
   **File > New > Project...**. Enter `first` and click **OK**.
2. **Make a calculation.** Select the project and choose **File > New >
   ECCE-QM Calculation...**. Enter `water` and click **OK**.
3. **Build water.** Click **Builder**. Choose **Mode > Add Structure**
   (Ctrl+7), then the library `Inorganic`, the folder
   `Small_inorganic_molecules` and `Water`. Click in the empty 3-D view to
   place it. Choose **File > Save** and close the Builder's tab.
4. **Set it up.** Select `water` and click **Editor**. Choose **Theory:**
   `DFT` and **Runtype:** `GeoVib`, which finds the best shape and then the
   vibrations. Under **Basis Set**, click **Quick Basis Menu** and choose
   `6-31G*`. The functional is B3LYP unless you change it in **Theory
   Details...**.
5. **Check and launch.** Click **Verify**, choose **File > Save**, then click
   **Launch...**. Leave **Machine:** at `localhost` and click **Launch**. The
   state goes from **Submitted** to **Running** to **Complete**.
6. **Look.** Select `water` in the Organizer and click **Viewer**. Open the
   results from the **Properties** menu.

## What to look at

| In the Properties menu | What to expect |
|---|---|
| **Energies** | **Total Energy** −76.3699 Hartree |
| **Vibrational Frequencies** | 1711, 3717 and 3841 cm⁻¹ |
| **Dipole Moment** | 2.09 D |

The O–H bonds are 0.969 Å long and the angle between them is 103.8°.

Water has three vibrations. The lowest is the bend; the two high ones are the
stretches. Choose **Animation** in the frequency panel and click each one to
see it move. None is imaginary, so the shape is a true minimum.

The total energy means little alone. It is differences between energies,
from the same method and basis set, that tell you something.

The finished calculation is `water` in the project
`Examples/Getting_Started`.

## A common mistake

Choosing `Vibration` instead of `GeoVib` for a molecule you have just drawn.
Frequencies have a meaning only at the optimised shape for the same method
and basis set.

## Where next

- [ECCE-QM](ecce-qm.md): all methods, run types and limits.
- [The MO diagram](mo-diagram.md): the orbitals of your molecule.
- [Input and output files](input-and-output.md): what ECCE sent and got back.
