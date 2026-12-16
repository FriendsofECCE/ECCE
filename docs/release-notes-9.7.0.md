**ECCE 9.7.0.** Please report problems as [issues](https://github.com/FriendsofECCE/ECCE/issues).

**Platforms.** Linux (Debian 13; Ubuntu 26.04, RHEL/Rocky 9 and Fedora 45 packages are built on those systems but not tested). Windows 10 and 11. macOS, Apple silicon and Intel: experimental.

**Install with apt.** Debian 13 and Ubuntu 26.04 can now install and update ECCE from the project's signed apt repository instead of downloading each `.deb`; see GETTING_STARTED.md, "Install with apt". The Ubuntu packages are now built on Ubuntu 26.04 (apt suite `resolute`); the Ubuntu 24.04 suite (`noble`) stays at 9.6.1.

Three things make up most of this release: docking a molecule of your own into a protein now has a starting point and says what the structure needs before the job runs; ECCE no longer needs Perl anywhere on the client or the data server; and the Builder reads the structure formats people actually have (SDF/MOL, MOL2, PDBQT, PDBx/mmCIF, and whatever Open Babel reads).

## No Perl on the client or the server

Every Perl script that ECCE ran on the desktop or on the data server is now Python 3 (#868): the input generators and parsers of every code, the basis-set exporters, the job-script generator (`gensub`), the job monitor and the machine-registration scripts. This is what the Windows client needed, since Windows has no Perl, and it removes Perl from the Linux and macOS packages' requirements. On a compute machine the job monitor runs with Python 3.6 or later and falls back to the old Perl monitor where there is no suitable Python, so clusters with an old system Python keep working.

## Work is no longer lost without warning

- **The Builder knows it has unsaved work whenever an edit is made** (#1305). It marked itself modified only when an edit announced itself to the other tools, and several edits did not, so closing could discard them without a prompt. The edit now sets the flag itself.
- **A Builder save no longer resets Theory Details** (#1379). After saving the structure, the next save in the Calculation Editor put dispersion, grid and convergence settings back to their defaults.
- **A deck made by ecce-series or New Calculations in Another Code is not "edited by hand"** (#1376). Its first save in the editor offered to keep the "edited" input, which would have dropped the change just made.
- **A launch no longer blocks the other tabs** (#1390). The checks against the remote machine ran on the interface thread, so a remote command that hung froze every tab.

## Docking

Docking set-up now says what the structure needs before the job runs, rather than leaving it to be discovered in the results. Nothing here strips or adds anything to a structure on the user's behalf: every check warns and none of them blocks.

- **Docking a molecule of your own has a starting point** (#1298). Docking set-up opens from the Organizer, with the receptor and the ligand chosen before the calculation exists, and can open a structure file that is not yet in the project (#1399). Cancel leaves the project as it was (#1416).
- **Set-up says what the receptor still carries** (#1442). A receptor read from a crystal structure usually keeps its waters and has no hydrogens at all, and nothing said so: the job ran, scored and returned poses that looked ordinary. A note under the pickers now names both, for each side separately. It is a statement about the structure, not an instruction: crystal waters are sometimes the point of the experiment. Launch adds the polar hydrogens to the file it hands Vina, placed from the geometry alone and not saved, so adding them in the Builder is how to see and keep the ones that are used.
- **The other copy of the ligand is offered for removal** (#1444). A PDB of a dimer holds the ligand twice, and the second copy stayed in the receptor, where it blocks its own site. Set-up now asks. A candidate must be a molecule of its own, with the ligand's residue name and its exact atom count, so a sugar bonded to the protein is not offered.
- **A second docking in a project gets a free name** (docking-2, ...) (#1450). The set-up offered the fixed name "docking" and, when that was taken, made nothing and said so only after the dialog had closed; a name already in use now disables Create while the dialog is open.
- **Open File... beside Receptor opens the receptor** (#1441); it ran the Ligand button's handler.
- **Structures from set-up are drawn with their bonds** (#1419), and the note says why the ligand is parked beside the receptor (#1420).

**The search box.** Verify now reports a box larger than 27 000 Å³, the size at which Vina itself warns, and a box with a side shorter than the ligand's own span (#1411). A box that holds no receptor atoms is named where it is placed (#1423). A box placed in the Builder survives the Calculation Editor opening (#1410), File > Add Structure marks the box unplaced (#1411), and a manual box reaches the deck instead of becoming a 20 Å cube at the origin (#1367).

**Poses.** A new calculation from a pose is of the ligand alone, not a DFT optimisation of the whole complex (#1408). The ligand comes from the run's own deck rather than being re-derived by distance (#1409, #1337). The panel opens on pose 1 with an RMSD over the ligand only (#1402, #1403), says why when it is empty (#1407), follows the selected pose in its notes (#1406), no longer widens the left dock (#1413) and fits its Contacts column (#1418). Contacts include salt bridges judged from formal charges, and say when charges are unknown (#1295). The shipped examples have enough poses to compare (#1348) and the acetylcholinesterase-huprine example finds its contacts again (#1414).

**Runs and decks.** A finished Vina run can be imported, including one made outside ECCE (#1341, #1342), and its settings, `energy_range` included, are recovered (#1388, #1398). A repeated `#| LIGAND_ATOMS=` or `#| FLEXIBLE_AMIDES=` line in a hand-edited deck now means the same to the job as to Verify, and Verify names the repeat (#1446). `ecce-pdbqt` keeps the polar hydrogens of a ligand that has some hydrogens (#1360), keeps the cofactors named with `--keep-residue` (#1363) and derives formal charges when the input states none (#1313).

**Experimental:** binding-pocket detection on a receptor (#1320).

**Still open:** in one hand test, hydrogens added with Tools > Add Hydrogens to a protein were not drawn (#1443). It does not reproduce: the added hydrogens are bonded and drawn in every style tried. The Calculation Editor's "Not ready: open bonds" message now names the residues and atoms concerned.

## Structure files and the viewer

- **The Builder opens SDF/MOL, MOL2 and PDBQT natively, and any format Open Babel reads** (#1343), and PDBx/mmCIF, the format the RCSB hands out by default (#1415).
- **Coordination polyhedra** are drawn in the Viewer and offered in Render > Style (#1432).
- **Residue labels**: Cartoon draws them (#1362), a ticked box is drawn on load, waters are not labelled and labels no longer lie on top of each other (#1437); they follow the Foreground colour instead of white on white (#1353, #1357).
- **Packing in solids**: NaCl and CsCl, with smoother CPK spheres (#916).
- Bond orders guessed from geometry are right for adenine (#1346) and no longer join the two P atoms of a diphosphate (#1344).
- Coordinates are written with 10 fixed decimals in MVM files and every other writer (#1116, #1412).

## Calculations and launching

- **Launch warns when the code is not installed or registered on the target machine** (#1422).
- **`ecce-launch procs=N`**, and `on=` fills the machine's default core count when none is stored (#1375). A stored node count of 0 launches as 1 instead of failing with "Illegal division by zero" (#1449).
- **The Launcher offers this computer's real core count** (#436), its window is laid out without controls on top of each other (#1438), and machine lists refresh after a registration (#1428, #1447).
- **New calculations in another code from several selected calculations** in the Organizer (#1037), and **Import as Calculation** from an output file in a browsed SSH or local folder (#1092).
- **Gaussian 16**: NBO version "Built-in (NBO 3.1)" writes `Pop=NBO` and needs no external NBO program (#1372).
- **ORCA**: import keeps dispersion, thresholds, OptTS and IRC settings (#1374); analytic Raman with a B88 functional warns with the alternatives and a failed run states the reason (#1378); Re-Parse restores the theory and basis of ORCA calculations imported by earlier versions (#1436).
- A calculation made from a relaxed-scan point drops the scanned coordinate (#1377).
- The reaction examples carry their orbitals (#1434, #1435).

## Data server and configuration

- **Configuration profiles and per-server TLS certificates** (#1387), a **server administration TUI** (#1394; `ecce-server-tui` is part of `ecce-server`, and upgrading removes the old separate package), and **changing a data-server password over HTTPS** (#1396).
- **Remote job submission**: a data server can launch and track jobs after the client disconnects. It uses the machine profile sent with each request, so the server needs no copy of the client's Register Machines entries. This is enabled per data server and remains opt-in. Preferences > Data shows a Remote submission column per server, off for new servers, and the Launcher says Local or Remote Submission beside Machine settings.

## Fixes

- A click in the Properties list selects the row clicked when the list is scrolled (#965).
- Closing a tab no longer blanks the window for half a second (#1349); choosing Cartoon a second time no longer crashes the Builder (#1427).
- In Windowed mode, Save in an editor no longer brings the Organizer to the front (#1439).
- The editor's Launch button works after a failed launch and a tab switch (#1391).
- A floating panel docks only with Ctrl held, except on the right (#1215).
- A calculation without a code shows the calculation overview in the Organizer, not a raw table of properties.
- Selecting one atom in the Builder shows which atom it is (#976).
- Quantum ESPRESSO decks can name a `pseudo_dir` that does not exist on the client (#989).
- Periodic Builder: no stray box next to the replication fields (#1243); diffraction views: the zoom tooltip no longer covers the spot readout (#1255).
- Windows: stale broker folders are removed (#1318). One less GTK warning from spin controls (#995).
- Out-of-range reads in fragment code fixed (#1315, #1333, #1370).
- A refused example copy says which check refused it (#1392).

## For people who script or test ECCE

- `dialoginfo` reports the innermost open modal dialog (#1132); a new `panelkind URL` hook names the Organizer's right-hand panel.
- A Builder script line the Builder does not recognise fails the test instead of being skipped (#1361), a scripted `detail` is no longer overwritten by the dialog's defaults (#1366), and a test given a build tree fails rather than skips when a program is missing (#1368).
- `central_server_test` passes 130/130 (#1395, #850); `cpack` refuses a private-install tree.
- Packaging: `ecce-server`, `nwchem`, `autodock-vina`, `openbabel`, `gromacs`, `mopac`, `xtb` and `cp2k` are Suggests of `ecce-client`, not Recommends, so installing the client no longer pulls them in unasked.
