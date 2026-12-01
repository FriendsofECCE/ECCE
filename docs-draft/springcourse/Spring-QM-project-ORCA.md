# Quantum-chemistry project with ORCA: three exercises in ECCE

Level of theory for every calculation: **B3LYP**, dispersion **D3BJ**, basis set **6-31G\***. Three exercises:
a Diels-Alder reaction (1), a hydrogen bond (2) and Raman spectra (3). The calculations are set up
in ECCE's windows; the script `tools/springcourse/make_orca.sh` makes all of them at once in the
folder layout below, as Ready calculations that are not launched.

```
springcourse/
  exercise1-diels-alder/orca/
  exercise2-hydrogen-bond/orca/
  exercise3-raman/orca/
```

## 0. Settings used in every calculation

Open a calculation in the **Calculation Editor** (double-click it in the Organizer).

1. Code row: **ORCA**.
2. Theory: **RDFT**. Click **Theory Details...**, DFT Functional: **B3LYP**, Dispersion: **D3BJ**.
3. Basis set (quick pick menu): **6-31G\***.
4. Run type: see each step. Click **Save** (the calculation becomes Ready).

<img src="img/orca-theory.png" width="400">
<img src="img/orca-theory-details.png" width="400">

## Exercise 1: Diels-Alder reaction of butadiene and ethene

**1.1 s-trans butadiene, Opt+Freq.** Builder: draw or load butadiene, C=C-C=C dihedral 180 degrees.
Calculation Editor: Run type **GeoVib** (geometry optimisation + frequencies). Name: `butadiene-s-trans`.

**1.2 Relaxed dihedral scan, 36 points of 10 degrees.** Builder: select the atoms C1, C2, C3, C4
(the four chain carbons, in this order), then **Geometry Constraints > Scan...**, Steps **36**,
Step size **10** degrees. Calculation Editor: Run type **Geometry**. Name: `butadiene-scan`.

<img src="img/builder-scan-select.png" width="400">
<img src="img/builder-scan-dialog.png" width="400">

**1.3 Frequencies at the scan maximum.** When the scan has finished, open it in the Builder with
the **Relaxed Scan** panel, click the highest point of the plot (near 100 degrees) and press
**New calculation from this point**. In the new calculation set Run type **Vibration**.

<img src="img/scan-panel.png" width="400">

**1.4 s-cis butadiene, Opt+Freq with NBO charges.** Same action on the scan point at 0 degrees. Run type **GeoVib**;
**Runtype Details...**: tick **NBO** (charges). Name: `butadiene-s-cis`.

**1.5 Ethene, Opt+Freq with NBO charges.** Run type **GeoVib**, NBO ticked. Name: `ethene`.

<img src="img/orca-runtype-details-nbo.png" width="400">

**1.6 Reactant complex and product, one atom numbering.** Both are made from the same
16-atom structure series (butadiene + ethene complex and cyclohexene), so atom *n* is the
same atom in both. Do not rebuild the product by hand; a new drawing renumbers the atoms.

**1.7 Transition state by NEB-TS.** ORCA has no QST3; NEB-TS joins the two end structures.
New calculation `ts-neb`: Calculation Editor, **Structure > Other calculations (transition state)**,
reactant: `reactant-complex`, product: `cyclohexene-product`. Run type **Transition State (NEB-TS) + Frequencies**.
The frequency step must give exactly one imaginary mode.

<img src="img/neb-ts-picker.png" width="400">
<img src="img/neb-ts-structures.png" width="400">

**1.8 IRC, both directions, 20 points.** From the finished TS: new calculation with its final
geometry, Run type **IRC**, **Runtype Details...**: Maximum steps **20**, Direction **Both**.

<img src="img/irc-runtype-details.png" width="400">

## Exercise 2: hydrogen bond, phenol and water

Each of `phenol`, `water` and `phenol-water-complex`: Run type **GeoVib**, NBO charges ticked. After the runs:
dipole moments (Properties list of each calculation), the O-H...O distance and angle
(Builder, **Measure**), total density mapped with the electrostatic potential (Builder,
**Density Map** panel, surface: total density, mapped property: ESP).

## Exercise 3: Raman spectra

`cocaine` and `benzocaine`: Run type **GeoVib**, **Runtype Details...**: tick **Raman activities**.
Compare both spectra in one plot with the spectrum tool.

<img src="img/orca-runtype-details-raman.png" width="400">

## Seeing the result in the Organizer

<img src="img/organizer-ready.png" width="400">
