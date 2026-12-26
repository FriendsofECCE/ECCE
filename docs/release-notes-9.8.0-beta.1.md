**ECCE 9.8.0-beta.1** is a test version. Please try it and report problems as [issues](https://github.com/FriendsofECCE/ECCE/issues). For work that matters, and for teaching, use [9.7.4](https://github.com/FriendsofECCE/ECCE/releases/tag/v9.7.4). 9.8.0 brings LAMMPS, three programs that need no installation (ECCE-MD, ECCE-PW and ECCE-SE), membranes, and every code as a pack that can be updated without a new ECCE. Please read the first section if you have results from 9.7 or older.

**Platforms.** Linux (Debian 13; Ubuntu, RHEL/Rocky 9 and Fedora packages are built on those systems but not tested). Windows 10 and 11. macOS, Apple silicon and Intel: experimental.

## Results that can change
Everything corrected in 9.7.2 and 9.7.3 is in 9.8.0 too. The first four lines are from there.
- **CREST and AutoDock Vina:** the highest conformer or the weakest pose was taken as the result, for example by **Duplicate with Last Geometry**. Check calculations that were started in this way (#1534).
- **Windows and a cluster:** trajectories and other binary files were damaged on the way. Fetch them again (#1529).
- **Gaussian: held distances, angles and dihedrals** were not held. NWChem let go in some cases. Repeat such runs. ECCE now also says when a finished run did not hold a value (#1514).
- **GROMACS, protein with crystal water** got no solvent. Prepare and run again (#1516).
- **GROMACS, protein with missing residues:** the two sides of the gap were joined with a bond. Now the chain ends there, and ECCE names the residues. Charges that the file's hydrogens give to His, Asp, Glu, Lys and Cys are kept (#1517).
- **GROMACS pull runs** started with the spring already ahead, so the force curve was distorted. Repeat them. Umbrella windows have no moving spring (#1501).
- **Displacement and diffusion of long molecules:** for a polymer chain longer than half the box, the mean square displacement and D came out too large. Analyse such runs again (#1536).
- **GROMACS settings follow the force field** for systems prepared in 9.8: GROMOS 1.4 nm with all bonds constrained, CHARMM36 1.2 nm. Before, every force field got 0.9 nm. Existing calculations keep their values (#1507).
- **Minerals (MINFF, ClayFF):** if the first atom had no bond, for example potassium between layers, bonds and angles were put on the wrong atoms. Atoms could also lose bonds in very oblique cells. Prepare such systems again (#1167).
- **MINFF with OPC water** had a wrong shape of the rigid water molecule. Repeat such runs (#1497).
- **Gibbs energies:** the Energy Calculator and Reaction Overview now treat low frequencies in the same way (quasi-harmonic). The Energy Calculator used the program's own value before, so its ΔG can differ. The treatment stands beside the value, and you can change it (#1512).
- **Entropy after an optimisation with frequencies** used the starting structure for the rotation. The error was at most about 1 J/(mol K) in our tests (#564).
- **Symmetry:** some highly symmetric molecules, such as adamantane and cubane, could be found as C1 (#1475).
- **A new workflow step** calculated with the simplest method instead of the one before it. It now keeps functional and basis set (#1499).
- **Double bonds from SMILES** could be twisted, above all in rings (#1498).
- **Densities of open-shell molecules** could leave out shells that only beta electrons use.
- **The Organizer could crash** when a calculation shown in its table was removed or replaced by another program or user, or when ECCE renewed an example set after an update.
- **ECCE-QM: wrong vibrational frequencies** for CO2, CS2 and other molecules with an atom at their centre of symmetry, for linear molecules such as N2O, and with DFT for heavier elements and weakly bound pairs. Results from 9.4.0 to 9.7.3 for such molecules should be calculated again (#1539).
- **ECCE-QM, free atoms** could end in an excited state. They now find the lowest one (#797).

## New: teaching and first steps
- **ECCE-MD** (molecular dynamics) and **ECCE-PW** (crystals) come with ECCE; nothing to install. They are for small systems, not for research (#1183, #1191).
- **ECCE-SE** calculates energies, structures and vibrations with the semi-empirical GFN2-xTB method. A molecule with 50 atoms is optimised in seconds. The run type **Conformer Search** finds the stable shapes of a flexible molecule (#1520, #1535).
- One short walkthrough for each program: help page **Your first calculation** (#264).
- New examples: metals, semiconductors and insulators; gases, liquids and solids; SN1 and E1; O₂ and He₂⁺ with paired orbitals (#1098, #1496).
- The Periodic Table shows the data of an element, also isotopes and reduction potentials (#988).
- Your own changed or repeated examples are never replaced (#569).
- One energy unit for the reaction, scan, path and step plots (#520).

## New: biomolecules and molecular dynamics
- **LAMMPS:** molecules, proteins, minerals, metals, polymers, and reactive force fields, with stages, stretching and shear (#1177, #1482, #1483).
- **Martini 3 membranes** in GROMACS Prepare: one lipid or a mixture, cholesterol, water and salt. **MD Analysis** gives the area per lipid and the thickness (#1205).
- **Umbrella sampling: Run all windows** runs them in one job. Finished windows are kept if the job stops (#1506).
- GROMACS energies, umbrella curves, RMSD and radius of gyration need no GROMACS on your own computer (#1146).
- **Verify** checks the settings in every GROMACS editor, also without GROMACS (#371).
- GROMACS Prepare takes capped ends (ACE, NME) and can fill a box with molecules (#1508, #543).
- GROMACS on graphics cards: chosen in the Launcher (#526).
- Viscosity, thermal conductivity, elastic constants, ionic conductivity (#1484, #484).
- Watch a running simulation in the Viewer (#752).
- A series of ligands docked from one Vina calculation, all with the same box: `ecce-batch-smiles --template` (#1373).

## New: quantum chemistry
- **ECCE-QM:** excited states, range-separated functionals, core potentials for elements beyond krypton, broken-symmetry singlets, density fitting, transition state from reactant and product (#454, #563, #1197, #1198, #1472, #1480).
- Orbitals of equal energy are lined up with the symmetry axes, as in a textbook (#1495).
- Bond orders, also drawn on the bonds; deformation density and Fukui functions; molecular surface; orbitals as clouds of dots (#576, #801, #802, #969, #786).
- ECD spectra from ORCA and Gaussian 16, VCD from Gaussian 16. Up to six spectra in one plot (#878, #562).
- Reaction paths over several steps; NEB with ORCA and CP2K; rigid scans (#1147, #471, #591, #818).
- ORCA: relativistic Hamiltonian and EPR properties (#820).

- **ORCA:** conformer search with GOAT (#1533).
- **Fragments:** the orbitals of a molecule described by those of its parts, with ORCA, ECCE-QM and Gaussian 16; fragments as the starting guess for ORCA (#201, #252).
- **Rates** over a range of temperatures (#330).

## New: solids
- **Quantum ESPRESSO:** band structure and density of states; k-points and cutoff are suggested from the cell and the pseudopotentials (#153, #349).
- The cell, its volume and the pressure for each step, compared with a reference (#702).
- Powder patterns with peak shape and preferred orientation; lattice planes in the structure (#992).
- Disordered crystals: ordered cells ranked by energy (#595).
- **Primitive Cell** in the Periodic Builder (#1523). Rounded positions in a CIF, such as 0.3333, become exact fractions (#1525).
- Filled and empty parts of a band have two colours (#1524).
- The Periodic Builder keeps a cell cubic, tetragonal or another system while you edit it (#345).

## New: Viewer and Builder
- Structures from the Protein Data Bank and the Crystallography Open Database: **File > Add Structure > From a Database** (#959).
- Structure Library checked and corrected; it finds short names such as acac. Replace a group by a fragment (#327, #866).
- Polymer chains and crystals, solvent shells, ligands round an ion (#694, #643).
- Large structures open two to three times faster; trajectories play up to ten times faster (#343, #570).
- Labels and handles stay with their atoms after Undo and Redo (#1513).
- A plot in the side column keeps a readable height on a small screen (#1225).
- **Rotation** fields: Y and Z were exchanged. If you noted a view, exchange the two numbers.

## New: clusters and launching
- **Every code is a pack.** **Edit > Preferences > Codes** chooses which are shown (#475).
- **Save Configuration** and **Load Configuration** (in Preferences) carry servers and machines in one file. ECCE shows what it brings before it changes anything (#1286).
- Register Machines can add a code and run a test job; compute nodes can be left out (#857, #1401).
- The Machine Browser's check mark now means that a login has worked (#1491).
- Fewer frozen windows while a slow machine answers. Folders on a data server open faster (#628, #675).
- A job stops with a clear message when its module is missing.
- A job is submitted once, also when the connection ends at that moment (#1518). Incomplete results are named and not shown as Complete (#1521).
- **One problem report** with names and passwords masked, ready to attach to an issue (#143).

## Windows and macOS
- Windows: machines behind a jump host work (#1384). Launcher texts fit at 150 % scaling (#1143).
- The packages hold no wxPython any more, and no numpy on Windows. Examples are packed, so there are far fewer files to install (#1157, #1167, #569).
- macOS: ECCE-QM uses all cores (#1200).

## After updating
- Look through the first section and repeat the runs it names.
- **LAMMPS on your own computer:** if this computer was registered before, open **Tools > Register Machines** and use **Find**.
- **Don't open new kinds of calculation in 9.7:** LAMMPS, ECCE-MD and ECCE-PW calculations can't be opened there, and saving an NEB run changes its run type.
- **To get a corrected example** that you have changed: rename yours and open the set again.

## Known faults, corrected in the final 9.8.0
- **ECCE-QM, transition-metal compounds with unpaired electrons:** the restricted open-shell method (ROHF, ROKS) can fail to converge, or end with an energy that is far too high (seen for the ferrocenium ion). Choose the unrestricted method, which gives the right energy there.
- **Transition-state searches between two structures** (QST2, QST3, NEB): when reactant and product are numbered differently, hydrogens can be assigned to the wrong carbon. Compare the atoms of both structures in the input before you launch (#1541).
- **Point group:** after a molecule is changed, the old point group can remain in the Symmetry panel, and the Calculation Editor then shows a wrong formula and number of electrons. Type C1 in the Symmetry panel, and check charge and multiplicity in the input (#1541).
- **Find Irreduc. Frag.** in the Symmetry panel: after a save, only the fragment is calculated. Choose **Gen. Molecule** before you save (#1542).
- **The mouse wheel** can change a list in the Calculation Editor, for example the theory, while you scroll.

## Missing or experimental
- Submitting many jobs to a cluster takes several seconds for each (#1504). **Run all windows** avoids it for umbrella sampling, but runs the windows one after the other.
- Membranes are of lipids only: no proteins or polymers with Martini yet. Beads can't be edited in the Builder (#1201, #1202).
- LAMMPS with a MACE model: the input is written, but was never run.
- ECCE-QM with core potentials: no frequencies or transition states yet.
- ECCE-PW: 28 elements, small cells. ECCE-MD: noble gases, water, salt and a few small molecules.
- CP2K 2023.1 and older: reading the forces was not tried on a real output (#783).
