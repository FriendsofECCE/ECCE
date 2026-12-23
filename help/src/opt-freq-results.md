# Opt+Freq: what appears when

An optimisation followed by a frequency calculation can run for hours after
the geometry has converged. ECCE does not make you wait for the end: the
results of the optimised structure appear while the frequencies still run.
Use them to look at the final structure, its orbitals and its charges.

What appears, and when, depends on the code.

| Code | Shown when the optimisation has ended | Shown only at the end |
|---|---|---|
| ECCE-QM | orbital energies, orbitals, charges, dipole moment and energies, as soon as the frequencies start | frequencies, thermochemistry, the total run time |
| ORCA | orbitals and charges when the optimisation is done; dipole and quadrupole moments when the Hessian step starts | frequencies, thermochemistry |
| Gaussian 16 | the results of the first job step, when the frequency step starts | molecular orbital coefficients and orbital energies, frequencies |

In the **Viewer**, the first orbitals that arrive make it show the last
geometry step, so the **Density Map** and the **MOs** panel lie on the atoms
of the optimised structure. This does not happen if you have chosen another
step in a trace panel, or while a trace is playing. It happens once per run.

When the job ends, the stored results are the same as for a run that showed
nothing early.
