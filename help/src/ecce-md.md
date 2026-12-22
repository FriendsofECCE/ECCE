# ECCE-MD

**Not offered yet.** ECCE-MD comes with ECCE but is not in the menus until ECCE
can show its results. This page describes how it will be set up.

ECCE-MD is a small program for classical molecular dynamics, meant for teaching:
some hundred to a few thousand atoms on the computer you are sitting at, with
nothing to install or register. It knows neon, argon, krypton, xenon, water,
methane, ethane, propane, methanol, Na⁺ and Cl⁻, and mixtures of them. For other
molecules or larger systems use GROMACS.

## The box

- A structure **with a cell** is simulated as it is, for example a crystal of
  NaCl. The cell must be rectangular and each edge at least twice the cutoff:
  repeat a small cell first.
- A structure **without a cell** is copied into a box. Build one molecule, and
  give the number of copies and the density in Theory Details. For a mixture,
  build one molecule or more of each kind: the whole structure is copied.

The force field parameters follow from the molecules; only the water model is a
choice. If ECCE-MD has no parameters for a molecule, ECCE names it and does not
write an input.

## Settings

| Setting | Default | |
|---|---|---|
| Water model | SPC/E (rigid) | or TIP3P (rigid), SPC/Fw (flexible, at most 1 fs; not with ions) |
| Cutoff | 9 Å | range of the direct forces |
| Copies, density | 500, 1.0 g/cm³ | only for a structure without a cell |
| Ensemble | NVT | constant temperature; NPT also constant pressure; NVE constant energy |
| Temperature, pressure | 300 K, 1 bar | in NVE the temperature at the start |
| Time step, steps | 2 fs, 50000 | together 100 ps |

For a gas, set the density and use NVT: at constant pressure a thin gas takes
very long to find its volume.
