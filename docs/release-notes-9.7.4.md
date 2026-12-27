**ECCE 9.7.4** corrects vibrational frequencies calculated with **ECCE-QM**. If you have frequencies, zero-point energies, entropies or Gibbs energies from ECCE-QM for one of the molecules below, calculate them again. Energies and optimised structures were right, and results from other codes are not affected. Problems: please report them as [issues](https://github.com/FriendsofECCE/ECCE/issues).

**Platforms.** Linux (Debian 13; Ubuntu, RHEL/Rocky 9 and Fedora packages are built on those systems but not tested). Windows 10 and 11. macOS, Apple silicon and Intel: experimental.

## Frequencies from ECCE-QM (#1539)
- **Molecules with an atom at their centre of symmetry, such as CO2 and CS2** (9.4.0 to 9.7.3). The bending and the antisymmetric stretching vibrations could be wrong, or imaginary, and could change with the number of threads. CO2 with HF/6-31G* now has its bend at 751 cm-1 however it is run.
- **Linear molecules, such as N2O.** A molecule whose atoms lay very slightly off a straight line was treated as bent. One bending vibration was then missing, and the Gibbs energy could be missing too. The example N2O (General Chemistry) has been calculated again.
- **DFT for heavier elements and for weakly bound pairs.** The grid of the DFT calculation could shift some frequencies: Ar2 (B3LYP-D3(BJ)/def2-TZVP) had an imaginary one at -49 cm-1, and now has 33 cm-1. ECCE-QM estimates this error, and calculates the second derivatives in a slower way when it could change a frequency by 2 cm-1 or more. Most molecules keep the fast way. LiF, BF3, SF4, PF5, BrF5 and Ar2 are examples that do not. The calculation then takes longer, for a larger weakly bound complex about ten times. 9.8.0 will not need this.
- **A check of its own.** ECCE-QM now tests that the second derivatives stay the same when the whole molecule is moved or turned. If they do not, it uses the slower way here too. The error output of the run then has the line `analytic Hessian unavailable`, with the reason.

## The Organizer
- **A crash when a calculation shown in the table was removed or replaced**: by another ECCE program, by another user on the same data server, or when ECCE renewed an example set after an update.

Nothing else has changed since 9.7.3.
