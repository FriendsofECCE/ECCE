**ECCE 9.7.3** corrects faults that could damage or lose results without a word. **Everyone who uses ECCE on Windows with a cluster should update.** Problems: please report them as [issues](https://github.com/FriendsofECCE/ECCE/issues).

**Platforms.** Linux (Debian 13; Ubuntu, RHEL/Rocky 9 and Fedora packages are built on those systems but not tested). Windows 10 and 11. macOS, Apple silicon and Intel: experimental.

## Results from a cluster
- **Windows: trajectories and other binary files were damaged.** This happened when ECCE fetched them after a login with a password or a one-time code, and when it sent such files along with a calculation (all versions up to 9.7.2). Text output was not affected. The files on the cluster are whole: fetch them again with 9.7.3, or copy them with another program (#1529).
- **An incomplete result was shown as Complete.** An output file that didn't come back whole is now named, and the calculation is shown as Incomplete. The end of an output that arrives late is still read (#1521).
- **Reconnect could delete the only copy.** It removed the results stored in ECCE before it looked for new ones; if the run folder was empty by then, they were gone. They now stay until the folder has newer ones. For an earlier calculation that lacks results, choose **Run Management > Reconnect** while its run folder still exists. Make sure first that no later job has used that folder.
- **"The login was refused" or a second password window** could appear although the login was right, when many calculations used one machine (#684).
- **A job could be submitted twice** when the connection ended at that moment. If you now see "submitted? check the queue", look in the queue before you launch again (#1518).

## GROMACS
- **Too coarse a grid for electrostatics.** If a step was saved before the water was added, ECCE wrote a grid that fitted the protein, not the box. GROMACS now chooses the grid itself. To check an earlier run, look for `fourier-nx` in its .mdp file and divide the length of the box in nm by it: above about 0.16, repeat the run (#1527).
- **A protein with missing residues.** The two sides of a gap were joined with a bond, however far apart they were. The chain now ends there, with free, charged ends, and ECCE names the two residues before the job starts (#1517). Gaps in DNA and RNA are treated in the same way. A chain cut by the wall of its cell is put together.
- **Charge states:** if the file has hydrogens, they now decide the charge of His, Asp, Glu, Lys and Cys, also with **Ignore hydrogens** on. OPLS-AA and GROMOS can't keep a protonated Asp or Glu in this version; ECCE warns and names the residue.
- **Water:** water with four or five sites (TIP4P, TIP5P) is recognised, so such a system is no longer filled a second time. A full box is recognised also when the file has no cell.
- **Atoms in two places (A and B):** one place is used for the whole residue. Before, the two could be mixed.
- **New warnings:** a file with several models, a disulfide bridge between two chains that are kept apart, a Cys or His at a metal ion, and a ligand bonded to the protein.
- **The density curve** no longer stops after half an hour, and the run folder no longer fills with `#dens_tmp.xvg` files (#1532).

## Pictures and the 3-D view
- **Saved pictures could lack small atoms** in large structures (9.6.0 to 9.7.2, mostly at 1x and 2x). Save such pictures again (#1522).
- **Linear molecules** such as H2 and CO2 open seen from their side. H2, Li2 and LiH are drawn with their bond.
- **The Rotation fields:** Y now turns about the vertical axis and Z in the plane of the screen; before, they were exchanged. If you noted a view with an older version, exchange the two numbers.

## In a course
- **H2+ and He2+ examples:** their orbitals can now be shown.
- **New examples:** O2_paired_orbitals and He2_cation_paired_orbitals, with all orbitals in one list. O2 and He2_cation have one list for each spin.
- **ECCE-QM outputs with a basis set of their own** show their orbitals after an import, if the input file is beside the output.
- **Shares in the MO table** can add up to more than 100 % for an empty orbital, because others are negative. The panel now says so.
- **Your own examples stay:** ECCE replaces an example only if you haven't run or changed it, and names those it keeps. To get the new one, rename yours and open the example set again.
- **The mouse wheel** scrolls a panel also when the pointer is over a number, a list or a slider. Before, it changed the value there.
- **Tabs** are named after the calculation and the tool, for example "H2_cation – Viewer".
- **A selected row of a table** stays readable when you click elsewhere.
- **Energies** in a narrow panel: the names are shortened, never the unit.

## Known, and not corrected here
- **Windows: the 11 GROMACS runs in the General Chemistry examples are read slowly**, for 20 minutes or more in the background after you first open the set. ECCE can be used meanwhile, and the other examples are ready at once. In 9.8.0 the whole set takes about a minute (#1094).
- **CREST and AutoDock Vina: the wrong structure is taken as the result** (CREST since 9.5.0, docking since it was added). The last structure in the list is used, which is the highest conformer or the weakest pose. This concerns **Duplicate with Last Geometry**, continuing from such a calculation, the structure the Viewer shows first, and the export for Supporting Information. Take the structure from the first row of **Properties > Conformers** (0.0 kJ/mol) or from the best pose of the **Poses** panel instead, and check calculations that were started in one of these ways. **From the best conformers** in a workflow is correct. The repair comes with 9.8.0 (#1534).

Nothing else has changed since 9.7.2.
