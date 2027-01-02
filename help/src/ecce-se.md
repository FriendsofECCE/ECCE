# ECCE-SE: quick calculations with GFN2-xTB

ECCE-SE is a semi-empirical program that uses the GFN2-xTB method [1] with D4
dispersion [2]. It calculates energies, optimised structures and harmonic
frequencies of molecules with the elements hydrogen to radon. It is included in
ECCE and requires no additional software.

Typical applications are starting structures for density functional calculations,
relative energies of conformers, and structures of molecules with up to several
hundred atoms. Total energies refer to the valence electrons and can only be
compared with other GFN2-xTB energies.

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

**Properties > Population analysis > Bond Orders** lists the Mayer bond order of
every pair of atoms above 0.1 at the final structure, calculated from the
GFN2-xTB density. A single bond has an order near 1 and a double bond near 2;
the C–C bonds of benzene have about 1.4. The box **Show on the bonds in the
Viewer** writes each order on its bond.

## Settings

| Where | Setting | Meaning |
|---|---|---|
| **Theory Details...** | **Electronic temperature:** | 300 K. A higher value can improve the convergence of the charges, in particular for metal complexes |
| **Theory Details...** | **Solvent:** | `None` (gas phase), one of eight solvents, or `Custom` with a **Dielectric constant** |
| **Runtype Details...** | **Convergence:** | `Normal`, or `Tight` before a frequency calculation of a flexible molecule |
| **Runtype Details...** | **Maximum steps:** | 200 |
| **Runtype Details...** | **Find:** | `Minimum`, or `Transition State` for a saddle-point search from the structure in the editor (Geometry and GeoVib) |

| **Runtype Details...** | **Energy window:** | 25 kJ/mol, for a conformer search. Conformers above it are not kept |
| **Runtype Details...** | **Maximum number of start structures:** | 200, for a conformer search |
| **Runtype Details...** | **Energy window:** | 120 kJ/mol, for Protonation Sites. Structures above it are not kept |
| **Runtype Details...** | **Energy window:** | 120 kJ/mol, for Tautomers. Structures above it are not kept |
| **Runtype Details...** | **Solvent:** | `Water`, `Methanol` or `Acetonitrile`, for Solvation Shell: the molecules that are added |
| **Runtype Details...** | **Number of solvent molecules:** | 10, for Solvation Shell |

The run types are `Energy`, `Geometry`, `Vibration`, `GeoVib`,
`Conformer Search`, `Protonation Sites`, `Tautomers`, `Solvation Shell`, `Transition State (Two Ends)` and `IRC`.

## Transition states and reaction paths

ECCE-SE finds transition states with the same methods as [ECCE-QM](ecce-qm.md),
on GFN2-xTB energies. A search takes seconds for a small molecule, so it is a good
start for a refinement with a density functional.

- **Held coordinates and scans.** Bonds, angles and torsions marked in the Builder
  are held in a `Geometry` run; a coordinate marked for a scan gives a relaxed scan
  (`Geometry`) or a rigid scan (`Energy`). The Viewer shows the scan as for ECCE-QM.
  A structure with the forming bonds held at about 2.2 Å is a good guess for a
  transition state.
- **From a guess.** `Geometry` with **Find:** `Transition State` follows the lowest
  mode of the Hessian uphill. **Start along mode n** or **Start along the mode that
  moves** (for example `bond 1 5`) choose another mode. The frequencies are
  calculated at the end; a transition state has exactly one imaginary frequency.
- **From reactant and product.** `Transition State (Two Ends)` takes the reactant
  (this calculation) and the product picked in the Calculation Editor, as for
  ECCE-QM. The energies along the straight path between them give the start.
- **IRC.** From a transition state, the path is followed downhill in both
  directions until each reaches a minimum. **Max points per direction** is 0
  (automatic) by default: the path may then be as long as (5 + number of atoms)
  bohr·√amu, which for allyl vinyl ether (14 atoms) is 190 points of 0.1; where
  the gradient is already small but the energy still falls slowly (a soft
  torsion), the rest is a geometry optimisation and its minimum is the last
  point. A number sets the ceiling instead, and the path is followed step by
  step all the way. The output says for each direction whether it reached a
  minimum or the ceiling (`irc_end forward minimum`). The Viewer shows the path
  as for ECCE-QM.

The Hessian is calculated from gradients at every step up to 40 atoms, and only at
the start for larger molecules.

For the Diels-Alder reaction of butadiene and ethene, ECCE-SE gives both forming
C–C bonds at 2.32 Å and one imaginary frequency of −394 cm⁻¹, from a guess and
from the two ends, in about 2 s on four processor cores. B3LYP-D3BJ/def2-TZVP
gives 2.24 Å and −531 cm⁻¹. The IRC leads to cyclohexene on one side and to the
two molecules 3.3 Å apart on the other.

## Solvent

With a **Solvent:** the molecule is placed in a cavity in a medium with the
dielectric constant of the solvent. The model is the conductor-like polarisable
continuum (CPCM) of ECCE-QM. The charges, dipoles and quadrupoles of the atoms
polarise the medium, and the medium acts on the electrons until both agree. All
run types can be used with a solvent.

A solvent is important for ions and zwitterions. Glycine is an example: in the gas
phase a proton moves from the NH₃⁺ group to the oxygen during the optimisation,
and in water the zwitterion is a stable structure.

**Total Energy** includes the polarisation energy of the medium, which the output
also gives as `solvation_energy`. The solvation energy of a molecule is the
difference between its total energies with and without solvent.

- The model contains the electrostatic part only. The energies of forming the
  cavity and of dispersion between solute and solvent are not included, and
  hydrocarbons are therefore described as slightly soluble in water.
- For 16 neutral molecules the calculated energies differ from the measured
  hydration free energies [3] by about 7 kJ/mol on average. Molecules that GFN2-xTB
  makes too polar are described as too soluble. The table compares the solvation
  energy with that of ECCE-QM (B3LYP, CPCM) at the same geometry:

  | Molecule | Measured [3], kJ/mol | ECCE-SE, kJ/mol | ECCE-QM, kJ/mol | Dipole moment, ECCE-SE / ECCE-QM, D |
  | --- | --- | --- | --- | --- |
  | Nitromethane | −16.8 | −38.2 | −25.9 | 4.1 / 3.4 |
  | Bromobenzene | −6.1 | −24.8 | −11.0 | 3.6 / 1.6 |
  | Acetic acid | −28.0 | −31.8 | −26.5 | 1.9 / 1.6 |
  | Methane | 8.4 | −3.9 | −1.2 | 0 / 0 |

  The basis set of ECCE-QM is 6-31G\*, and def2-SVP for bromobenzene. The dipole
  moments are those of the gas phase.
- Hydration energies of ions are not described quantitatively. Use them only to
  compare similar ions.
- The cavity has 50 surface points on a carbon atom. More points change the energy
  of caffeine by about 2 kJ/mol; `cavity_points 194` in the input file gives a
  finer surface and a longer calculation.
- With a solvent, an energy of a molecule with 50 atoms takes about three times
  as long as in the gas phase.
- A solvent is not available for molecules with d- or f-block elements.

## Conformer search

The run type `Conformer Search` finds the stable shapes of a flexible molecule
that differ by rotations about single bonds and by the shape of saturated rings.
It is suited to molecules with up
to about six such bonds, and its result can be used as the starting point of a
more accurate calculation.

1. Create a calculation with the code **ECCE-SE** and build the molecule.
2. Select the run type **Conformer Search**. The settings are under
   **Runtype Details...**.
3. Launch the calculation, and open **Properties > Conformers** when it has
   finished. The conformers are listed with the lowest first. The final
   structure of the calculation is the lowest conformer.

The search consists of four steps:

- The rotatable bonds are identified. Bonds in rings, double bonds and groups
  such as methyl, for which a rotation gives the same structure, are excluded.
- Saturated rings of five to twelve atoms are puckered: the ring is inverted (a
  chair becomes the other chair, so that axial and equatorial substituents
  exchange) and atoms are lifted out of the mean plane to give envelope, twist and
  boat starts. Each of these shapes is combined with the torsion starts below.
  Methylcyclohexane, for example, gives the equatorial chair and the axial chair,
  which lies about 6 kJ/mol higher. For rings of eight atoms and more, the ring is
  also redrawn with each atom up or down in turn, so that cyclooctane gives the
  boat-chair as the lowest conformer, the crown and others. Planar rings (aromatic or with a double bond
  in the ring) and fused or bridged rings are not puckered.
- Start structures are formed from the typical values of each torsion: −60°, 60°
  and 180° between tetrahedral atoms, and values near 0° and 180° for amides and
  other conjugated bonds. All combinations are used up to the maximum number of
  start structures. Above it, a random selection is used, which is the same in
  every run. Where atoms overlap, one of the torsions is opened by 35°; if that
  is not sufficient, the structure is omitted.
- Each start structure is optimised, first roughly and then, if it is within the
  energy window, tightly.
- Structures with the same energy, rotational constants and atomic positions are
  counted once. A structure in which a bond was formed or broken is omitted.

Two conformers that are mirror images of each other have the same energy and are
listed as one. The output marks such a pair with `mirror_images 2` and includes
both in the population at 298.15 K. Butane is an example: the anti conformer is
the lowest, and the gauche conformer, which represents a pair of mirror images,
lies 2.5 kJ/mol above it.

For butane, 1-propanol and ethylene glycol, all conformers within 12 kJ/mol that
CREST gives with the same method were found. For hexane, 10 of 11 were found; the
missing one lies 11.5 kJ/mol above the lowest. For alanine dipeptide, 3 of 4 were
found; the missing one lies 9.2 kJ/mol above the lowest. CREST also lists
structures that differ only by the rotation of a methyl group, and these are not
counted here. For aspirin, four conformers were found below the lowest one of the
CREST search, by up to 22 kJ/mol. In these the O–H bond of the acid group points
to the same side as its C=O bond.

The output also gives the number of start structures, duplicates and omitted
structures. If it contains `conformer_sampling random`, not all combinations were
used, and a larger maximum number of start structures can give further
conformers.

The shape of a fused or bridged ring is kept as it was drawn, and so is the
arrangement of several molecules. The output contains a remark in both cases. For
such rings, complexes and long chains, [CREST](crest.md) or the run type
`Conformer Search (GOAT)` of ORCA is the appropriate method.

**Host and Guest** is for a small molecule bound to a larger one. Build both as
one structure, tick **Guest position and interaction energy** under
**Runtype Details...** and, if the guest is not the smallest separate molecule,
give its **Guest atoms**, such as `1-5,9`. The **Guest charge** (0 by default)
is taken from the charge of the calculation; the host gets the rest of the
charge and all unpaired electrons, and the guest must be a closed shell.

After the search, the host and the guest of the lowest conformer are each
relaxed on their own with the same method and solvent. The Conformers panel
then has two more columns for every conformer: **E int**, the energy of the
conformer minus those of the relaxed host and guest (negative: bound), and
**Guest**, *inside* or *outside* with the depth in Å, which is how far the
centre of the guest lies inside the convex hull of the host's atoms (negative:
outside). Each part is relaxed from its shape in the lowest conformer, which
is not necessarily the lowest conformer of the free host. The search does not
often move the guest from one site to another, so start one calculation with
the guest inside and one with it outside, and compare them. The same analysis
is given by [CREST](crest.md).


## Protonation sites

The run type `Protonation Sites` finds where a molecule takes up a proton and
ranks the sites by the energy of the protonated molecule, as `--protonate` of
[CREST](crest.md) does. It is suited to the question of which atom of a molecule
is the most basic one.

1. Build the neutral molecule, or open it in the Builder. Set the **Charge** of
   the calculation to the charge of the molecule before protonation.
2. Create an ECCE-SE calculation and select the run type **Protonation Sites**.
   Under **Runtype Details...**, **Energy window** is the largest energy above the
   lowest site that is kept (120 kJ/mol). Under **Theory Details...**, choose
   a **Solvent** for the protonation in solution (the energy order of the
   sites can differ from that in the gas phase).
3. Launch the calculation and open **Properties > Protonation Sites** when it has
   finished. The structures are listed with the lowest first, and each one has
   the added proton as its last atom. The structures carry the charge plus one.
   The final structure and the results of the calculation (energy, charges) are
   those of the lowest site.

A proton is placed 1.0 Å from each nitrogen, oxygen, sulfur and phosphorus atom
that has a lone pair, in the direction of the pair, and from each carbon atom of
a pi system or aromatic ring, perpendicular to its plane. Each placement is
optimised with the charge plus one. A structure is dropped if its bonds changed
other than by the new X-H bond (for example when the proton moved to another atom
or a bond broke), if it is above the energy window, or if it is the same
structure as a lower one: sites that the symmetry of the molecule makes equal
count once. The output lists the atom that took the proton for each
structure under `protonation_sites`, followed by all the atoms whose sites the
symmetry makes equal to it (in pyridine, the two carbon atoms next to the
nitrogen share one row that names both). Every
site tried is either listed or counted in the output under the reason it was
dropped.

For 4-aminopyridine, the ring nitrogen is the lowest site, in the gas phase and
in water, and the amine nitrogen is higher; a window of 120 kJ/mol may not reach
the amine, so widen it to see that site. The sites are those of the
structure given; the conformers of a flexible molecule are not searched (see
**Conformer search**), and a molecule that has to rearrange to take the proton
gives fewer structures.

## Tautomers

The run type `Tautomers` finds the forms of a molecule that differ in the place
of a hydrogen atom and ranks them by energy, as `--tautomerize` of
[CREST](crest.md) does. It is suited to the question of which form of a molecule,
such as a hydroxypyridine or a keto-enol pair, is the most stable.

1. Build the molecule, or open it in the Builder, and set the **Charge** of the
   calculation.
2. Create an ECCE-SE calculation and select the run type **Tautomers**. Under
   **Runtype Details...**, **Energy window** is the largest energy above the
   lowest form that is kept (120 kJ/mol). Under **Theory Details...**, choose a
   **Solvent** for the tautomers in solution (the order of the forms can differ
   from that in the gas phase).
3. Launch the calculation and open **Properties > Tautomers** when it has
   finished. The forms are listed with the lowest first, with the atoms in the
   order of the molecule that was given. The final structure and the results of
   the calculation are those of the lowest form.

A proton is placed on each site as for **Protonation Sites**, and then each
hydrogen atom on a nitrogen, oxygen or sulfur atom of that cation is taken off,
the added proton included. A structure is kept if its heavy atoms have the same
bonds as in the molecule, if a hydrogen atom sits on another atom than in the
molecule, and if it is within the energy window; the molecule itself is listed
too. Equal structures count once, also when the symmetry makes them equal (in
imidazole, the hydrogen atom moved from one nitrogen to the other gives the
form that was given). Every structure tried is either listed or counted in the
output under the reason it was dropped (`tautomer_unmoved`: no hydrogen atom
moved). The output lists, under `tautomers`, the atom
that gave up a hydrogen atom and the atom that took it for each structure.

For 2-hydroxypyridine the run finds the hydroxy form and 2-pyridone (the
hydrogen atom on the nitrogen). A hydrogen atom can move to a carbon atom
(keto-enol), but not away from one, and a molecule without a nitrogen, oxygen or sulfur atom
with a hydrogen atom has only the form that was given.

## Solvation shell

The run type `Solvation Shell` surrounds a molecule with solvent molecules, one
at a time, as the quantum cluster growth (`--qcg`) of [CREST](crest.md) does. It
shows how many solvent molecules bind to the solute, how strongly each one binds
and what the first shell looks like.

1. Build the molecule, or open it in the Builder.
2. Create an ECCE-SE calculation and select the run type **Solvation Shell**.
   Under **Runtype Details...**, choose the **Solvent** (water, methanol or
   acetonitrile) and the **Number of solvent molecules** (10). To have the
   cluster in a continuum as well, choose a **Solvent** under **Theory Details...**.
3. Launch the calculation. The final structure and the results (energy, charges)
   are those of the whole cluster, with the solvent molecules after the solute.

The solute is optimised first. For each solvent molecule, ten placements are
tried: a random orientation on a random side of the cluster, at a distance where
the closest contact is 0.8 to 1.0 times the sum of the van der Waals radii. Each
cluster is optimised roughly, the lowest in which every molecule kept its own
bonds is optimised tightly and becomes the next cluster. The random numbers are
seeded, so a run repeats exactly. The output gives a line `shell_step` per
molecule (the energy in hartree and the **binding energy** in kJ/mol, the
energy of the new cluster minus that of the previous cluster and of a free
solvent molecule), the table `solvation_shell` and the mean binding energy per
solvent molecule, `shell_mean_binding`. A negative value means that the molecule
binds.

The result is one cluster found by a growth, not the lowest one: a different
`conf_seed` can give a different arrangement, and the energies of two seeds show
how much the arrangement matters. There is no ensemble of clusters, and a
cluster of many molecules takes minutes to hours.

## How long it takes

Measured with two processor cores of a desktop computer:

| Atoms | Energy | Geometry | Vibration |
|---|---|---|---|
| 10 (glycine) | 0.01 s | 0.03 s (10 steps) | 0.1 s |
| 52 (a peptide) | 0.1 s | 4 s (62 steps) | 11 s |
| 102 (a peptide) | 0.7 s | 24 s (51 steps) | not measured |

Conformer searches with the default settings, on the same number of cores:

| Molecule | Rotatable bonds | Start structures | Time |
|---|---|---|---|
| 1-Propanol | 2 | 10 | 0.1 s |
| Aspirin | 4 | 115 | 19 s |
| Alanine dipeptide | 4 | 201 | 35 s |

Flexible molecules require more steps than rigid ones of the same size.

## Limits

- Molecular dynamics is not available.
- The output contains no orbitals.
- Molecules with unpaired electrons are described with one set of orbitals for
  both spins. The energy does not include the preference for parallel spins, and
  relative energies of spin states are not reliable.
- Reaction barriers are approximate and should be confirmed with a density
  functional calculation.
- A geometry optimisation leads to the nearest minimum, which is not necessarily
  the lowest. A flexible molecule requires a conformer search.

If the charges do not converge, the calculation is marked as not converged and
no energy is given. In this case the charge and the multiplicity should be
checked first, and then an **Electronic temperature:** of 1000 K can be tried.
If the maximum number of steps is reached, the optimisation can be continued
from the last structure.

## ECCE-SE or xTB?

ECCE also supports the program [xTB](xtb.md). GFN2-xTB energies from the two
programs agree within 10⁻⁸ Hartree for the 33 cases tested.

| | ECCE-SE | xTB |
|---|---|---|
| Installation | Included in ECCE | Separate |
| Methods | GFN2-xTB | Also GFN1-xTB and GFN-FF |
| Implicit solvent | Electrostatic part (CPCM) | Several models |
| Molecular dynamics, orbitals | No | Yes |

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

`runtype` is `energy`, `optimize`, `frequency`, `optfreq`, `conformers`, `protonate`, `tautomerize`, `solvate` (the Solvation Shell run type), `ts` or
`irc`; coordinates are in Å. The keywords and blocks of the transition-state search,
the IRC, held coordinates and scans are those of ECCE-QM: `reactant`, `product`,
`constraints` and `scan` blocks, `ts_mode`, `ts_follow`, `ts_images`,
`ts_hessian_every`, `irc_step`, `irc_max_points`, `irc_direction` and
`irc_hessian_every`. `solvent water` or `epsilon 78.4` selects a solvent, and `cavity_scale` (1.2)
multiplies the radii of the cavity. `scf_maxcycles` sets how many cycles the charges may take (250). In a
terminal, `ecce-se FILE.sein > FILE.seout` runs it, and
**File > Import Calculation from Output File...** reads the output.

## References

1. C. Bannwarth, S. Ehlert, S. Grimme, *J. Chem. Theory Comput.* **2019**, *15*,
   1652–1671, [doi:10.1021/acs.jctc.8b01176](https://doi.org/10.1021/acs.jctc.8b01176)
2. E. Caldeweyher et al., *J. Chem. Phys.* **2019**, *150*, 154122,
   [doi:10.1063/1.5090222](https://doi.org/10.1063/1.5090222)
3. D. L. Mobley, J. P. Guthrie, *J. Comput.-Aided Mol. Des.* **2014**, *28*, 711–720
   (the FreeSolv database), [doi:10.1007/s10822-014-9747-x](https://doi.org/10.1007/s10822-014-9747-x)

[How to cite ECCE](citing-ecce.md) has the reference for ECCE itself.
