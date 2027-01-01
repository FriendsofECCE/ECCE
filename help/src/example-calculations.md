# Example calculations

ECCE ships the outputs of finished calculations, so that you can look
at orbitals, charges and vibrations without running anything and without any
computational chemistry code installed.

## Open them

The first time you start ECCE, the Organizer imports the Getting Started set
of examples by itself into the project `Examples/Getting_Started`. It does
this once: if you delete the project, it does not come back at the next
start, and an `Examples` project you already have is left as it is.

The examples come in sets. To import another set, or to find the first one
again, choose **File > Open Example Calculations** in the Organizer. A small
window lists the sets with a line on what each holds; choose one and click
**OK**. ECCE imports the set into its own project in the project `Examples`, as
described in [Importing a calculation](importing-a-calculation.md). The
calculations show the run state "Imported" and take a few seconds to be read.

Choosing a set that is already in `Examples` again adds the topics and
calculations that a newer version has added to it, and keeps everything that
is there. It also removes your copy of an example that the new version no
longer ships, but only if you have not run or changed it; a topic folder
left empty by this is removed too. A copy that is yours stays, with its folder.

Each set is divided into topics, which are projects of their own:
`Examples/<Set>/<Topic>/<calculation>`. Project names have no spaces, so a
space in a set or topic name shows as an underscore.

| Set | Project | Holds |
|---|---|---|
| Getting Started | `Examples/Getting_Started` | The first calculation in each code: the six calculations below. |
| Computational | `Examples/Computational` | One showcase job per code, in a topic for each code: a GROMACS molecular dynamics study of the Trp-cage (topic GROMACS); and, in the topic H2 dissociation with RHF, UHF and CCSD, four ORCA scans of the H–H distance with cc-pVTZ: RHF, UHF with a broken-symmetry guess and CCSD from 4.0 to 0.3 Å, and UHF without that guess outwards from 0.5 to 4.0 Å. Open one in the Relaxed Scan panel and use **Compare...** to draw the others beside it, and **Fit Morse** for the bond constants. |
| General Chemistry | `Examples/General_Chemistry` | One hundred and eighteen ECCE-QM calculations and one ORCA calculation in the topics Atoms (the neutral atoms hydrogen to argon, plus calcium, chromium and copper), Ionisation energies and electron affinities (HF/aug-cc-pVTZ neutral atoms and cations of lithium, beryllium, carbon, nitrogen, oxygen, fluorine and neon; PBE0/aug-cc-pVDZ neutral atoms and anions of lithium, beryllium, carbon, nitrogen, oxygen and fluorine; with **Tools > Energy Calculator**, the ionisation energy is the energy of the cation minus that of the atom, and the electron affinity the energy of the atom minus that of the anion), Koopmans' theorem (Hartree-Fock orbital energies of the atoms), How a chemical bond forms (the energy of two hydrogen atoms as they approach, from 5.0 to 0.4 Å, in the Relaxed Scan panel, where **Fit Morse** gives the bond length, the bond energy and the vibrational wavenumber), Molecular orbitals of diatomics (O₂ is there twice: `O2_paired_orbitals`, restricted open-shell with one list of orbitals, and `O2_spins_separate`, unrestricted with a list for each spin; He₂⁺, H₂⁺ and B₂ in the same way: `He2_cation_paired_orbitals`, `H2_cation_paired_orbitals` and `B2_paired_orbitals` beside the unrestricted `He2_cation`, `H2_cation` and `B2`; each diatomic stores its Mayer bond order, under **Bond Orders**), Polar bonds and dipole moments, VSEPR, Resonance structures, and Intermolecular interactions (ECCE-QM, B3LYP-D3(BJ)/def2-TZVP: the water dimer and a water molecule for a hydrogen bond, Na⁺·H₂O for an ion–dipole interaction, the gas-phase NaCl ion pair with HCl as a covalent comparison, and the argon dimer for London dispersion, each to be looked at with the Density Profile along the contact and the Density Map in a plane through it), and, in the topic Gases, liquids and solids, eleven GROMACS molecular dynamics runs: argon gas and helium gas (300 K, 20 bar, 1000 atoms), a slab of 864 argon atoms in vacuum at 40, 100, 130 and 200 K (solid, melted, evaporating), liquid argon (85 K), SPC/E water, OPLS-AA decane, a NaCl crystal dissolving in water, and ice melting and evaporating as it is heated; and seven short ECCE-MD runs (argon as a gas at 120, 300 and 1000 K, as a liquid and as a solid, the speeds of neon, argon, krypton and xenon in one box, and liquid water), described in [ECCE-MD](ecce-md.md); and the topic Packing in solids, seven Quantum ESPRESSO crystals, each stored as its conventional cubic or hexagonal cell (the Builder draws the atoms on the cell's corners, edges and faces again at every equivalent position, for display only, so that the packing can be seen, with touching spheres under **Render > CPK**): simple cubic polonium, body-centred cubic sodium, face-centred cubic aluminium and copper (layers stacked ABC) and hexagonal close-packed magnesium (layers stacked ABA), and two ionic crystals, caesium chloride (eight nearest neighbours) and sodium chloride (rock salt, six). Each note on a metal gives the atoms in the cell, the nearest neighbours and the fraction of space filled (52, 68 and 74 %). The topic Molecular and covalent solids holds seven Quantum ESPRESSO crystals (PBE-D3(BJ), structures from the Crystallography Open Database or standard structures, named in each note): ice, urea and sucrose, molecular crystals held together by hydrogen bonds; dry ice and benzene, held together by dispersion; diamond, a covalent network; and graphite, covalent layers held together by dispersion. Each has a **Diffraction** entry in its results for its powder pattern. The topic Diffraction holds four Quantum ESPRESSO crystals (potassium chloride, sodium chloride for Bragg's law and for its powder pattern, and α-quartz) and two xTB (GFN-FF) helices for fibre diffraction, a polyalanine α-helix and 20 base pairs of B-DNA. The topic Metals, semiconductors and insulators holds three [ECCE-PW](ecce-pw.md#a-metal-a-semiconductor-and-an-insulator) calculations with bands and density of states: aluminium, silicon and sodium chloride. The gases and liquids show the distribution of atomic speeds and the mean-square displacement, in the Speed Distribution and Displacement (MSD) panels described in [Speeds and diffusion](md-speeds-and-diffusion.md); use **Compare...** in those panels to draw one run over another. Each run holds its last structure, 26 frames of the trajectory (NaCl: 101 frames over the first 3 ns, while the crystal dissolves) and the energy plots of its log. |
| Organic Chemistry | `Examples/Organic_Chemistry` | Fifty-two calculations in the topics Bonding in hydrocarbons, Conformations, Reactions, Substitution vs elimination, SN1 and E1, Keto-enol tautomerism and Chirality: ECCE-QM ethane, ethene and ethyne with localised orbitals; ORCA benzene; the Diels-Alder reaction (butadiene, ethylene, cyclohexene, transition state, IRC) and an SN2 reaction (reactants, complexes, transition state, IRC, products); and four ECCE-QM relaxed torsion scans (B3LYP/6-31G*) shown in the Relaxed Scan panel: ethane, butane, and N-methylacetamide scanned in both directions, whose two curves differ (hysteresis); ECCE-QM (B3LYP-D3(BJ), localised orbitals) SN2 and E2 transition states, IRCs and products from one F- + CH3CH2Cl complex; and keto-enol tautomerism: acetone and propen-2-ol with the direct and the water-relayed transition state, and acetylacetone keto and enol; and chirality: (2R,3R)- and (2S,3S)-2,3-dichlorobutane and the meso form (ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies), where the mirror images have the same energy, frequencies and dipole moment and the meso form does not; and SN1 and E1 (ECCE-QM, B3LYP-D3(BJ)/def2-SVP, localised orbitals): the methyl, ethyl, isopropyl and tert-butyl cations with their alkanes, which give the order of carbocation stability, a 1,2-hydride shift with its transition state and IRC, and 1-butene, (E)- and (Z)-2-butene and 2-methylpropene for Zaitsev's rule. |
| Spectroscopy | `Examples/Spectroscopy` | Twenty-one calculations in the topics Sulfate coordination, Carbonyl compounds, Amides and peptides, Sugars, Small molecules and Excited states: the S–O stretches of sulfate free, bound to cobalt through one oxygen (with ammine or with ethylenediamine and chloride ligands), chelating and bridging; carbonyl stretches with substituent and charge (formaldehyde, acetaldehyde, acetone, acetic acid, acetate, three esters); the amide bands of N-methylacetamide and of Ac-Ala-NHMe; α-D-glucopyranose and α-D-galactopyranose; and the IR spectrum of water and ethanol. The ORCA calculations use PBE0-D3BJ/def2-SVP, with frequencies, IR and Raman intensities and molecular orbitals. The topic Excited states holds two ECCE-QM calculations (B3LYP/def2-SVP, optimisation, then excited states with the Tamm-Dancoff approximation) for the UV/Vis panel: formaldehyde, with six singlets and six triplets, where the lowest singlet (n to pi*, 4.08 eV) has no height and the first tall band lies at 8.20 eV; and butadiene, whose first singlet (pi to pi*, 6.51 eV, orbital 15 into 16) is tall and whose second has no height. |
| Workflows | `Examples/Workflows` | Two workflows, opened in the workflow view. Aminopyridine protonation: 4-aminopyridine optimised with xTB (GFN2-xTB), CREST protonation sites from that geometry, and the two protomers with the proton on the ring nitrogen and on the amino nitrogen, each optimised with ORCA (r2SCAN-3c, optimisation and frequencies) from the CREST structure. SN2 Cl- and CH3Br: five Gaussian 16 calculations (reactant complex, scan, product complex, QST3 transition state, IRC). Use **Tools > Energy Calculator** to compare the two protomers. |

If the project of a set exists already, ECCE only selects it and never
changes it, so you can edit and delete the examples freely. The project
remembers which version of the example sets it was made from. If your
`Examples` projects are from an earlier version of ECCE, in which each set was
a project of its own (`Examples_Organic` and so on), ECCE replaces the example
calculations in them with the sorted ones at the first start; calculations of
your own that you had put there stay where they are.

Select a calculation and click **Viewer**, then open
entries from the **Properties** menu.

## The Getting Started set

| Calculation | Code | What was run | What it shows |
|---|---|---|---|
| `water` | ECCE-QM | B3LYP/6-31G*, geometry optimisation and frequencies | Energies, vibrational frequencies and IR intensities, and the atomic charges from Mulliken, Löwdin, CHELPG and Merz-Kollman (MK) fits. |
| `benzene` | ORCA | B3LYP/6-31G*, geometry optimisation and frequencies | Molecular orbitals, vibrational frequencies, and the charges from CHELPG, Hirshfeld, MBIS and natural population analysis (NPA, from NBO 7). |
| `ethanol` | ECCE-QM | B3LYP/6-31G*, geometry optimisation, frequencies and Raman activities | Vibrational frequencies with IR intensities, Raman activities and depolarisation ratios, shown in the spectrum viewer's IR and Raman panes. |
| `ammonia` | MOPAC | PM7, geometry optimisation, then frequencies | Molecular orbitals and vibrational frequencies of a semiempirical calculation. |
| `water_xtb` | xTB | GFN2-xTB, geometry optimisation, then frequencies | Orbitals, atomic charges and the three vibrations of a tight-binding calculation, imported from the output files of a run made outside ECCE. |
| `methane` | NWChem | B3LYP/6-31G*, geometry optimisation, frequencies and properties | Molecular orbitals, vibrational frequencies and Mulliken charges. |

The original output and input files are in the folder
`data/client/examples` of the ECCE installation, one folder for each set
and in it one for each example. The file `stored.zip` in a set's folder holds
the calculations as ECCE has already read them, so that opening a set is
quick; ECCE needs it as it is. The Gaussian 16 examples are in the Workflows set.

A code pack can bring example sets of its own. They are listed after the sets
of ECCE, with the name of the pack, once ECCE has been restarted.

## How the examples were made

The programs were run with the inputs in the example folders and nothing in
the outputs was edited. The NWChem example was run with the `ecce_print`
line that ECCE's own NWChem inputs have, because ECCE reads NWChem results
from that formatted output. The ORCA example used the NBO 7 program for the
natural population analysis.

## Citation

The natural population analysis in the `benzene` example was made with NBO 7:

E. D. Glendening, J. K. Badenhoop, A. E. Reed, J. E. Carpenter, J. A.
Bohmann, C. M. Morales, P. Karafiloglou, C. R. Landis, and F. Weinhold,
NBO 7.0, Theoretical Chemistry Institute, University of Wisconsin, Madison
(2018).
