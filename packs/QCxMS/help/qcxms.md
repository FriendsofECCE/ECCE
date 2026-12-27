# QCxMS: a calculated electron-ionisation mass spectrum

QCxMS calculates the electron-ionisation (EI) mass spectrum of a molecule from first
principles. It ionises the molecule, gives the ion internal energy as the 70 eV electron
would, and follows many short molecular dynamics trajectories at the GFN2-xTB or
GFN1-xTB level. The fragments counted at the end of all trajectories make the spectrum:
m/z and relative intensity, to put next to a measured one.

## Example: 2-pentanone

1. Build 2-pentanone (CH₃COCH₂CH₂CH₃) and clean the structure.
2. Make a new QCxMS calculation, choose **GFN2-xTB** and **Mass Spectrum (EI)**.
3. In **Runtype Details** keep 0 trajectories (QCxMS then runs 25 per atom, 400 here)
   and the 70 eV electron energy. Launch it on as many cores as the machine has: the
   trajectories run side by side.
4. Open **Mass Spectrum** among the properties, under Mass spectrometry.

In the measured spectrum the cleavage next to the carbonyl group gives the base peak,
the acetyl ion at m/z 43, and the McLafferty rearrangement the ion at m/z 58; the
molecular ion is at m/z 86. Look for these in the calculated one.

## Settings

| Setting | Keyword | Default |
|---|---|---|
| Number of trajectories | `ntraj` | 25 per atom |
| Longest time each | `tmax` | 5 ps |
| Electron energy | `eimp0` | 70 eV |
| Mean internal energy per atom | `ieeatm` | 0.6 eV |

## Install QCxMS

QCxMS does not come with ECCE. Install it where the jobs run, from the program's
release page (a ready-made Linux program). Name `qcxms` with its full path in
**Register Machines**; `plotms`, which makes the spectrum, must be in the same
folder, or `ECCE_PLOTMS` must name it.

## Good to know

- The spectrum is read at unit resolution and scaled to the base peak (100).
- The plot shows the spectrum as a line through every integer m/z, 0 between peaks.
- The molecule must be neutral: EI starts from the neutral molecule.
- The run takes from minutes for a small molecule to hours for a large one; the
  number of trajectories sets the time.

## Cite

S. Grimme, *Angew. Chem. Int. Ed.* **52**, 6306 (2013); J. Koopman, S. Grimme,
*ACS Omega* **4**, 15120 (2019).
