# ECCE-PW against Quantum ESPRESSO: twelve crystals

Both programs calculate the same crystal with the same PseudoDojo files, PBE,
plane-wave cutoff (four times that for the density), k-points and number of
bands; metals and graphite have cold smearing of 0.02 Ry. Every k-point grid
contains Gamma. The other program is pw.x 6.7. In short:

- energies agree to 0.26 meV per atom (largest in copper), gaps to 0.4 meV (rutile),
  Fermi levels to 0.02 meV, pressures to 0.15 kbar (copper);
- the six relaxed lattice constants agree to 0.002 %;
- no crystal gives a different picture in the two programs.

What the columns mean:

- The first table is at the measured lattice constants. Differences are ECCE-PW
  minus Quantum ESPRESSO. The gap is that between the k-points of the grid; in
  silicon and diamond the lowest empty level lies between grid points, so the
  gap of PBE itself is a little smaller.
- In the second table each program changed the lattice constant until the
  pressure was below 0.02 kbar, with the plane waves of the starting cell.
- Processor times are of one run with one thread each, four runs at a time on a
  desktop computer that did other work too. They show the size, not a ranking.
- Measured values are for about room temperature, written down from general
  knowledge and **still to be checked** against a source.

<!-- made by tests/pw/make_validation.py -->

| crystal | cutoff, Ry | k-points | energy, meV per atom | gap or Fermi level (F), eV: ECCE-PW | QE | difference, meV | pressure, kbar: ECCE-PW | QE | difference | processor time, s: ECCE-PW | QE |
|---|---|---|---|---|---|---|---|---|---|---|---|
| diamond | 82 | 8x8x8 | +0.018 | 4.1886 | 4.1886 | +0.00 | 17.56 | 17.55 | +0.013 | 1 | 1 |
| Si | 36 | 8x8x8 | +0.016 | 0.6132 | 0.6132 | +0.01 | 19.17 | 19.17 | +0.003 | 1 | 2 |
| GaAs | 84 | 8x8x8 | +0.123 | 0.5185 | 0.5185 | +0.02 | 34.06 | 34.05 | +0.006 | 21 | 15 |
| MgO | 84 | 6x6x6 | +0.074 | 4.7677 | 4.7677 | -0.01 | 45.37 | 45.37 | -0.007 | 2 | 2 |
| NaCl | 88 | 6x6x6 | +0.052 | 5.1083 | 5.1084 | -0.01 | 7.74 | 7.74 | -0.000 | 6 | 6 |
| TiO2 (rutile) | 84 | 4x4x6 | +0.045 | 1.9140 | 1.9143 | -0.37 | 44.36 | 44.39 | -0.022 | 99 | 96 |
| Al | 40 | 12x12x12 | -0.014 | F 7.7541 | 7.7541 | -0.00 | -6.58 | -6.58 | -0.003 | 1 | 2 |
| Cu | 92 | 10x10x10 | +0.259 | F 17.3506 | 17.3506 | +0.02 | 52.47 | 52.33 | +0.147 | 6 | 6 |
| Na | 88 | 10x10x10 | +0.064 | F 1.4195 | 1.4195 | +0.00 | -4.34 | -4.34 | -0.009 | 9 | 9 |
| Mg (hcp) | 84 | 12x12x6 | +0.115 | F 5.4840 | 5.4840 | +0.01 | -4.02 | -4.02 | -0.001 | 25 | 19 |
| Fe, no spin | 90 | 10x10x10 | +0.030 | F 17.8382 | 17.8382 | -0.01 | -240.21 | -240.19 | -0.020 | 5 | 5 |
| graphite | 82 | 9x9x3 | +0.018 | F 7.0719 | 7.0719 | +0.01 | 26.10 | 26.11 | -0.004 | 11 | 7 |

| crystal | relaxed a, angstrom: ECCE-PW | QE | difference, % | measured | ECCE-PW from measured, % | processor time, s: ECCE-PW | QE |
|---|---|---|---|---|---|---|---|
| diamond | 3.5718 | 3.5717 | +0.001 | 3.567 | +0.13 | 4 | 10 |
| Si | 5.4686 | 5.4686 | -0.000 | 5.431 | +0.69 | 5 | 11 |
| MgO | 4.2518 | 4.2518 | +0.000 | 4.212 | +0.95 | 11 | 17 |
| NaCl | 5.6976 | 5.6976 | -0.000 | 5.640 | +1.02 | 23 | 73 |
| Al | 4.0385 | 4.0386 | -0.001 | 4.050 | -0.28 | 4 | 8 |
| Cu | 3.6528 | 3.6528 | -0.000 | 3.615 | +1.05 | 28 | 48 |

| crystal | measured lattice constants, angstrom | gap, eV: ECCE-PW | measured |
|---|---|---|---|
| diamond | 3.567 | 4.19 | 5.5 |
| Si | 5.431 | 0.61 | 1.1 |
| GaAs | 5.653 | 0.52 | 1.4 |
| MgO | 4.212 | 4.77 | 7.8 |
| NaCl | 5.640 | 5.11 | 8.5 to 9 |
| TiO2 (rutile) | 4.594, 2.959 | 1.91 | 3.0 |
| Al | 4.050 | none | none |
| Cu | 3.615 | none | none |
| Na | 4.291 | none | none |
| Mg (hcp) | 3.209, 5.211 | none | none |
| Fe, no spin | 2.867 | none | none |
| graphite | 2.461, 6.708 | none | none |

<!-- end of the tables -->

PBE usually makes lattice constants too large: here by 0.1 to 1.1 % in five of the
six crystals, while that of aluminium is 0.3 % too small. Its gaps are too
small, here by a quarter (diamond) to almost two thirds (GaAs).

Iron is calculated without spin, because ECCE-PW has none. Real iron is
ferromagnetic, so its pressure of -240 kbar says nothing about real iron; the row
only compares the programs. PBE has no dispersion forces, which hold the layers of
graphite together, so its layer distance should not be relaxed this way.

## Where the programs differ

- Energy: `README.md` ("Comparison with Quantum ESPRESSO") traces most of the
  difference in Si, NaCl, MgO, Na and Cu to one constant of the PBE correlation,
  which pw.x 6.7 rounds. This was not tested for the other crystals.
- Pressure of copper and gap of rutile: the cause was not looked for.
- FFT grid: for diamond, Si and graphite pw.x takes a larger grid that fits all
  symmetry operations (32 instead of 27 points; 80 instead of 75 along the c axis
  of graphite). ECCE-PW leaves out the operations that do not fit, and so
  calculates 31 k-points instead of 24 in graphite.

## What this does not show

- Convergence: the grids and cutoffs are those of a class exercise,
  and whether the results change with better ones was not tested.
- Other functionals, magnetism, and crystals with atoms not listed here.
- Relaxation of cells that are not cubic, and of atoms (for these see the tests
  in `README.md`).

## The test

The test `eccepw_validation_run` calculates silicon, diamond, graphite, sodium chloride
and aluminium again with the ecce-pw that was built, and the relaxed cells of silicon
and aluminium, and compares them with the stored numbers of Quantum ESPRESSO. It does
not need `pw.x` and takes about 40 s on two cores.

## To make the tables again

    tests/pw/make_validation.py run ECCE_PW third_party/pseudodojo/pbe WORK_DIR tests/pw/validation_reference.json --jobs 4
    tests/pw/make_validation.py table tests/pw/validation_reference.json docs/pw/validation.md

This needs `pw.x` and takes about three minutes with four processor cores. The
inputs of both programs are kept in the JSON file.
