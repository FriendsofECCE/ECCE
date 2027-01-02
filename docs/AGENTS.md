# ECCE for scripts and AI assistants

Much of what ECCE does can be driven from the command line, so scripts and AI
assistants can work with it too. This file says what ECCE is and can do, how
to do the usual tasks, how to set up compute machines and codes, how ECCE
stores its data, which commands there are, and how to check a result. It is read by people,
scripts and coding assistants alike. The scientist stays in control: the
assistant prepares, checks and explains, and acts on ECCE only when asked to.
Nothing here says that an assistant gets the chemistry right; the results are
the scientist's to judge.

Privacy: what an assistant reads (inputs, outputs, structures, this file) is
sent to the provider of that assistant. Do not point an assistant at data that
may not leave the machine.

## Contents

1. Safety rules
2. What ECCE is
3. What ECCE can do (codes, run types, help pages)
4. How to do things (task recipes)
5. Compute machines and HPC
6. Registering a new code (a developer task)
7. Data layout
8. Commands
9. Checking a result
10. Documentation shipped with ECCE
11. Keeping this file current

## Safety rules

1. Never edit a stored calculation by hand (`.ecce-meta`, `Inputs/`,
   `Outputs/`, `Props/`, `Parameters/`, `linkbase.xml`). ECCE keeps the files
   consistent with each other; a hand edit makes the calculation look
   finished, failed or different from what ran. To change a calculation, use
   ECCE, or make a new one.
2. Launch, terminate, reconnect or delete only what the user asked for, and
   only the calculations the user named.
3. Before submitting, say what will be submitted: which calculations, on which
   machine, with which queue, cores and wall time. Wait for the user's yes.
4. For experiments, use a separate state directory so the user's own data and
   settings are not touched (see "Data layout", "A separate state directory").
5. Say plainly what was checked and what was not. Do not raise optimisation
   cycle limits to make a calculation converge; find the cause.

## Unknown script lines

The script command `quit` ends the Builder and discards edits without asking.
`ECCE_BUILDER_SCRIPT` skips a line it does not know, goes on, and logs
`ECCE_BUILDER_SCRIPT: <line>: unknown command`. A scene script
(`ECCE_VIEWER_SCENE`) stops at the first line that fails.
A command that only the other script knows is handed to it (see the list
below), so one script can use both sets.
In `tests/apps/builder_overlay_test.py`, `runScript` raises on such a line;
pass `allowUnknown=True` only to send a bad line on purpose.
`panel NAME` opens a Tools panel or a property panel (`panel MOs`,
`panel IRC Path`), as its menu entry does; for any other name it logs
`no Tools or Properties menu item NAME`.

## Which script knows which command

A command found in one list only works in the other script too:

- In a Builder script, a scene command runs in the Builder's own 3D view and
  writes its files next to the script. It needs an open calculation; without
  one the log says `FAIL: NAME is a scene-script command ...`.
- In a scene script, a Builder command runs to its end, with what it waits
  for, before the next line. Its answer goes to stderr as
  `ECCE_BUILDER_SCRIPT: <line>: <answer>`; `FAIL` stops the scene. `quit` is
  refused: a scene ends with its last line.
- A name in both keeps the meaning it has in the script it stands in.

After adding a command, run `tests/tools/script_commands_test.py --write`: it
writes this list and `src/apps/builder/ScriptCommands.inc`, by which the
program decides.

<!-- script commands: tests/tools/script_commands_test.py --write -->
Both scripts:

`background` `gtencalc` `gtencsv` `gtendistinct` `gtenfit` `gtenpng`
`gtenrows` `gtenselect` `gtensort` `gtenthumbs` `gtenviewer` `list` `moshow`
`pbc` `property` `redo` `resetview` `residuelabels` `savegro` `saveimage`
`savepdb` `selectoverlay` `style` `undo` `viewall`

Both scripts, but not the same thing (each script keeps its own meaning):

- `cmd`: the Builder script also fits the view afterwards.
- `columnwidth`: the Builder script sets the width of the Properties pane; the scene script drags the edge of the column beside the view.
- `display`: Builder script: `display info` goes to the log; scene script: `display info NAME` writes a file, and `display open` exists.
- `measure`: atoms from 1 in the Builder script; in the scene script `measure I J` counts from 1, `measure dist|angle|torsion I J [K [L]]` from 0.
- `mosurf`: Builder script: to the log; scene script: `mosurf NAME` writes a file.
- `rotate`: about the world axis; the two turn the camera itself in a different order.
- `rotatex`: as `rotate`.
- `select`: `select 0` clears in the Builder script only; use `deselect` in a scene.
- `shot`: waits at most 90 s in the Builder script, 120 s in the scene script.
- `translate`: `translate X Y Z selected` in the Builder script only.
- `zoom`: a factor above 1 zooms out in the Builder script, in in the scene script.

Builder script (`ECCE_BUILDER_SCRIPT`), usable from a scene script too, except `quit`:

`add` `addelem` `addhydrogens` `atomclick` `atompos` `atomstyles` `atomtable`
`bandcsv` `bandopen` `bandpng` `bandsplit` `bandwindow` `bonddipoles`
`bondkind` `bondlen` `bondnumbers` `bondorders` `bonds` `calcdiffraction`
`calcfragment` `calcframe` `calclayer` `calcmeasure` `calcpowder`
`camerastate` `cancelwait` `cell` `cellunits` `charge` `chooser` `clean`
`click` `comparewith` `constraints` `contacts` `context` `coords` `coordsraw`
`counterpoise` `ctrlz` `cutcluster` `dclick` `debye` `delete` `delkey`
`diffraction` `diffractionplane` `distortdlg` `dna` `drawn` `drawnbonds`
`drawnstyles` `dummy` `element` `elementdata` `ellipsoid` `emptyclick`
`energyunit` `expect` `exportclick` `fetchdlg` `findpockets` `focus` `fold`
`fragment` `fragmentpanel` `fragments` `framesize` `gmxa` `gridstate` `hbonds`
`hover` `import` `importcalc` `importend` `info` `inview` `ionsites` `ircadd`
`ircaxes` `irccalc` `ircclick` `ircpath` `ircplayopt` `ircpng` `ircremove`
`ircrow` `ircstep` `ircview` `isotope` `key` `labelclick` `labelcolors`
`libatom` `library` `libsearch` `ligand` `ligands` `manipulator` `markclean`
`mdcompare` `mdcsv` `mdfiles` `mdfit` `mdloglog` `mdplot` `measurelabels`
`menu` `menuenabled` `menustate` `method` `minsizes` `modal` `mode`
`molsurface` `mopick` `mostate` `mult` `nmr` `openbusy` `overlay` `panel`
`paneloverlaps` `paneltoggle` `paneoptions` `panesize` `pertab` `pickatom`
`plane` `plist` `plotheights` `pockets` `pointnotes` `polyhedra` `polymer`
`popup` `poses` `progress` `propchange` `propertyitem` `pullcsv` `quit`
`raytrace` `receptor` `refine` `refinecancel` `refinestate` `refinewait`
`replacegroup` `replacegroupcalc` `replacegrouplib` `resatoms` `residues`
`rotamers` `rotationfields` `rows` `rxnenergies` `save` `saveimagemenu`
`savemenu` `savestate` `savexyz` `scan` `scancalc` `scanclick` `scancompare`
`scancsv` `scanjoin` `scanlayout` `scanmorse` `scanplayopt` `scanpng`
`scanrow` `scanstatus` `scanstep` `scanview` `scanxaxis` `scanzero` `scfstep`
`select_hetero` `select_ligand` `select_protein` `select_within` `selectatoms`
`selectbonds` `selectelem` `selection` `selectnub` `setelement` `sethome`
`showh` `showwater` `silentedit` `smiles` `solvate` `specclick` `specfactor`
`spectrumcsv` `stamp` `stepseries` `stressinfo` `stubs` `surface` `symmetry`
`tablecopy` `takefrom` `thermo` `thermolayout` `toolbar` `umbrellaanalysis`
`umbrellaclip` `umbrellacreate` `umbrelladetails` `umbrellaexport`
`umbrellafind` `umbrellapage` `umbrellarunall` `umbrellaruns` `umbrellashot`
`umbrellastate` `umbrellawham` `undolabel` `unitcell` `uvvis` `vector`
`vibnote` `vibvisible` `viewer` `viewpos` `vinabox` `vinaboxinfo`
`vinaligandinfo` `wait` `watershell` `xrd`

Scene script (`ECCE_VIEWER_SCENE`), usable from a Builder script too:

`assigncharges` `atomcolours` `atomlook` `atomnumbers` `bondlabels` `camera`
`chargediff` `chargevalues` `clear` `clipdir` `clipflip` `clipinfo`
`clipoffset` `clipplane` `coin:` `collapse` `columntab` `cubegrid`
`densitymap` `depthcue` `deselect` `dm3d` `dmclose` `dmcollapse` `dmcsv`
`dmdiff` `dmdrag` `dmfill` `dmfollow` `dmhide` `dmlayout` `dmoffset` `dmopen`
`dmpan` `dmperp` `dmpick` `dmplane` `dmpng` `dmpoint` `dmrefine` `dmreset`
`dmresetoffset` `dmshow` `dmspin` `dmstate` `dmstep` `dmview` `dmviewcurrent`
`dmwheel` `dmzoom` `dmzoomreset` `dockfloating` `dockpane` `dpatoms`
`dpcancelafter` `dpcentre` `dpclip` `dpclose` `dpcombine` `dpcsv` `dpcylinder`
`dpdiff` `dpfollow` `dplayout` `dpmargin` `dpmark` `dpmo` `dpmode` `dpmore`
`dpopen` `dppick` `dppng` `dpquantity` `dpselect` `dpshift` `dpshow` `dpspin`
`dpstate` `dpunit` `dpxaxis` `dpyaxis` `dpzoom` `drag` `dropat` `dropside`
`dsstyle` `esp` `espdump` `esptest` `exportiso` `field` `floatstyle`
`foldclick` `fragdump` `gridfaces` `gridnuclei` `gtclick` `gtclose`
`gtcontext` `gtdisp` `gtdispcolour` `gtdispcompare` `gtdispexport`
`gtdispselect` `gtenkind` `gtexpect` `gtfloat` `gtfocus` `gtframe` `gtinview`
`gtmark` `gtpatterns` `gtpick` `gtplay` `gtremovepanels` `gtrepeat` `gtselect`
`gtselected` `gtseries` `gtstep` `gtstepclick` `gtstop` `gtsweep` `gttake`
`gttitle` `gtunfocusall` `gtunwrapped` `gtupdate` `handturn` `hold`
`idleframes` `importfile` `isolobe` `isotest` `labels` `layerpasses` `layout`
`mo` `mobar` `moclick` `modiagram` `modioptions` `modipick` `mofield` `mogrid`
`mogridspacing` `moiso` `mopanel` `mopreset` `moselect` `motable` `mowait`
`narrowcolumn` `nmcheck` `nmhide` `nmstep` `nmtest` `nmvect` `offscreen`
`opacity` `opdosatoms` `opdosclick` `opdoscsv` `opdosint` `opdoslayout`
`opdosmore` `opdosoccupied` `opdosopen` `opdospng` `opdosrange` `opdosreset`
`opdosselect` `opdosshape` `opdosshow` `opdosstate` `opdossticks` `opdoswidth`
`opdoswinclose` `opdoswindow` `opdoswinshot` `ortho` `paneclose` `panefold`
`panelfloat` `panelmode` `panelpaints` `panelsize` `paneorder` `panestate`
`pbclayer` `pbcopen` `pbcpress` `pbcset` `pbcsites` `perpixel` `pick`
`plotshot` `povray` `propswitch` `ptree` `redraws` `sashdrag` `savecalc`
`savethumb` `savewatch` `scale` `screen` `setcontext` `snap` `stickradius`
`storedthumb` `stylecs` `stylerq` `surfmesh` `thumb` `timeframes` `toolclip`
`tooldock` `toolfloat` `toolmenu` `transparency` `vibanim` `vibbandclick`
`vibbandshift` `vibdirs` `vibdisplace` `vibfocus` `vibframe` `vibmode`
`vibplay` `vibscale` `vibspace` `vibspectrum` `vibstarts` `vibstate` `vibstep`
`vibunfocus` `vibvector` `vizfile` `vizthumb` `water` `wheelburst`
`windowsize` `wxpick` `xshot` `zoomburst`
<!-- end of script commands -->

`hover N` passes the pointer over the 3-D view in N steps; `openbusy PATH open
PATH2|delete|close` opens a structure with that action already waiting.
`ECCE_DEBUG_DRAW=1` prints one line per drawing of the view.

## One Builder script per tab

`ECCE_BUILDER_SCRIPT` runs once per process: in one program only the first
Builder or Viewer tab runs it. With `ECCE_BUILDER_SCRIPT_EACH=1` every
Builder and Viewer runs the script when it opens, so a test can rewrite the
file between `start` commands and give each tab its own steps (the
Viewer-tab close test in `tests/apps/one_process_test.py --panels-only`).

## Element data (#988)

Clicking an element in the Periodic Table window shows its data in a text
area under the table (name, mass, group, configuration, oxidation states,
electronegativity, ionisation energy, electron affinity, three radii, natural
isotopes with abundances from `config/IsotopeData.csv`, standard reduction
potentials from `config/ReductionPotentials` (CC BY 4.0, source in the file); a dash
where no good value exists). The data file is `config/ElementData`, one `|`
separated line per element with the source of each column in its header.
`ECCE_BUILDER_SCRIPT` command `elementdata Fe` prints that text, one line each as
`BUILDER: elementdata Fe <Label>: <value>`. `tests/builder/elementdata_check.py`
compares the file with python3-periodictable, ase and openbabel and lists
every difference above 1 %.

## Reading the selection (#1359)

`ECCE_BUILDER_SCRIPT` command `selection` prints
`BUILDER: selection atoms=N bonds=M drawn=D`: `atoms`/`bonds` are what the
next command (Delete, Copy, a style, the docking box) acts on, `drawn` is
the number of atoms the 3-D view shows selected (the Open Inventor
selection). After any selecting step the two atom counts must agree; a
`drawn` that differs means a selection the user cannot see.

## Lattice planes (#992)

Tools > Periodic Builder, box "Lattice planes (h k l)", for a structure with a
cell: h, k, l (negative too), "Whole family", Add; up to four planes (magenta,
green, orange, violet), each a see-through polygon clipped to the cell with an
edge; Remove / Remove all; hidden while the panel is closed. The Diffraction
window's Reflection fold has "Show plane" for the indices typed there. Core:
`include/util/LatticePlane.H` (`clip`, `planes`, `dSpacing`), scene node
`include/viz/LatticePlanes.H` under `SGContainer`.

`ECCE_BUILDER_SCRIPT`: `plane add H K L [family]`, `plane remove N` (1-based),
`plane clear`, `plane show 0|1` (the panel closing and opening), `plane info`;
`xrd reflection H K L` then `xrd show-plane` adds the reflection's plane. Each
`plane` line prints `BUILDER: planes=N polygons=P visible=V`, `BUILDER:
planescene faces=F` (what a render traversal reaches) and one `BUILDER: plane
(h k l) d = ... A, n in the cell, colour` per plane. Refused: no cell, (0 0 0),
a fifth plane (FAIL). Tests: `latticeplane` and `latticeplane_numpy` (core),
`apps_lattice_planes` (Builder).

## Coordination polyhedra (#1432)

Render > Style > Coordination Polyhedra (a check item: on/off) and
Render > Style > Coordination Polyhedra Settings... (opens the section below);
Render > Display Settings..., section "Coordination polyhedra": a check box,
**Centres** (element symbols, `TM` for the d-block metals, `selection`; any
mix, e.g. `Si Al` or `TM selection`) and **Cut-offs (Å)** (`Ti=2.6 Sr=3.0`).
A centre's polyhedron is the convex hull of its bonded atoms (Nubs, the
open valences, are not ligands and never centres); a centre with
no bonds, and every centre in a periodic cell, takes the atoms within its
element's cut-off (default 1.25 x (covalent radius of the centre + that of
O); at most 10 A), from the neighbouring cells too. Fewer than four such
atoms: none; all in one plane: one face; more than 24: none (counted as
`oversized`). With the cell shown, a centre on a cell face is drawn at its
boundary images as well, as the cell's boundary atoms are. The settings are
kept in `wxbuilder.ini` (`Display/Polyhedra*`) and a change (Reset
included) reaches every Builder and Viewer tab and every structure open in
it. Display only: not pickable, not in the saved or
exported structure, not in calculation thumbnails.

`ECCE_BUILDER_SCRIPT`: `polyhedra on|off`, `polyhedra centres <tokens>`,
`polyhedra cutoffs [El=A ...]` (empty clears; an unreadable entry is put in
the field, red, and reported as FAIL), `polyhedra info`. Each prints
`BUILDER: polyhedra=N faces=F edges=E oversized=K searched=S` (boundary
copies counted only while the cell is shown; S = neighbour positions
examined in the last rebuild), `BUILDER: polyscene sets=N vertices=V
centre=X Y Z mean=D` (what a render traversal reaches: face sets, their
vertices, the first one's world centre and mean vertex distance) and one
`BUILDER: polyhedron <atom> <El> ligands L faces F edges E image 0|1 mean D`
per polyhedron drawn; `info` prints the count line too. `polyhedra info`
reads what is drawn and never rebuilds it.

`display` in the two script languages:
- Builder script: `display <form>` takes the Display panel's own forms
  (`style`, `scheme`, `slider`, `auto`, `background`, `foreground`, `lobes`,
  `preset`, `surface`, `dots`, `opacity`, `cell`, `celllabels`, `atomlabels`,
  `bondlabels`, `residuelabels`, `summary`, `axes`, `polyhedra ...`,
  `reset`; an unknown style or scheme name is a FAIL, also before the
  panel has been shown); `display info` prints the panel's report to the log as
  `BUILDER: display <key> <value>` lines, including `polyfield` and
  `polyfieldred` (the Cut-offs field's text and whether it is red).
- Scene script (`ECCE_VIEWER_SCENE`): the same panel forms, plus
  `display open` and `display info <name>` (the report written to
  `<name>.txt` in `ECCE_VIEWER_SCENE_OUT`). There is no `display polyhedra
  info`; the report has `polyhedra`, `polycentres`, `polycutoffs`,
  `polyfield`, `polyfieldred`, `polydrawn`.

Atom Table with a cell (#992): the basic view gains `x/a`, `y/b`, `z/c`
(fractional, editable, one `SetCoordinatesCmd` = one undo step) and `Occ.`
(read-only; 1 unless the file gives another, a 0 included; CIF import keeps an
occupancy below 1 on the atom, `dumpPDB` and `CifIO::write` write it). The
Periodic Builder shows "Formula units per cell: NaCl, Z = 4", from the
occupancy sums (`include/tdat/CellSites.H`, `formulaUnits`; faces, edges and
corners drawn as 1/2, 1/4, 1/8 count their share). `ECCE_BUILDER_SCRIPT`:
`atomtable` prints the rows with the new columns, `atomtable set ROW LABEL
VALUE` types into a cell (row from 0, the column's heading), `cellunits` prints
`BUILDER: cellunits <text>`. Tests: `cell_sites` (core, compiles alone),
`cell_files` (PDB and CIF of NaCl, KCl, LiCl, NaBr, MgO and a NaCl supercell).

Builder tool panes: the Atom Table, Residue Table and Symmetry start folded to
their caption bars (#1358). Scene script: `panefold <tool> [on|off]` folds or
opens one (`_` for a space; without on/off it toggles), `toolmenu <tool> on`
opens it, and `panestate <name> <tool>...` reports `shown` and `folded`.
Symmetry > Find (scene command `symmetry`) names I, Ih and the groups of a C7 to
C10 axis (D7h, D8d, D10h, S10) too; Clean accepts them. NWChem has no tables for a C7 or
higher axis except C7, C8 and D8h: such a deck gets `noautosym` and a message.
MO diagrams of groups without a character table (D7h, D8h, D8d) are drawn in C1.
An unrestricted calculation's MO diagram draws each calculated level twice: alpha bars (up arrows) at the alpha energy, beta bars (down arrows) beside them at the beta energy (#1563); the dump (`ECCE_MODIAGRAM_DUMP`) gives `calcEnergyBeta`/`energyBeta` in Hartree.
The MO diagram's **Ligand-field view** (#162) is on by default for an octahedral transition-metal complex (six ligand atoms, t2g/eg levels) and off for everything else; `ECCE_MODIAGRAM_LFVIEW=1` or `=0` forces it on or off, as ticking or unticking the box does. For an octahedral complex it names the case beside the title (`σ only` when the calculated t2g is at least 85 % metal, else `π acceptor`/`π donor` by whether t2g's ligand partner is empty or filled), keeps the t2g* partner, marks a metal d level with under 10 % ligand share non-bonding in the `σ only` case (`t2g nb`, character `NONBONDING`; `ModelDiagram::LF_NONBONDING_LIGAND_SHARE`), hides the lower of two ligand σ stacks (CO 4σ), and draws Δo as an arrow in the calculation column (`Δo 3.9 eV`; only `Δo` for Hartree–Fock). The dump adds `case: π acceptor` and `deltao: low=<t2g eV> high=<eg* eV> text=<label>`; the scene `modiagram <name> calcboxes 0` adds `deltao <x> <top> <bottom>`. "Octahedral" is judged from the ML6 core (metal + six donor atoms): Oh when the M–L distances agree within 0.05 Å and the angles are within 3° of 90/180° (`MoFragments::SKELETON_SYMMETRY_TOLERANCE`/`SKELETON_ANGLE_TOLERANCE`); two trans bonds outside that give a D4h core and no automatic view. When the whole molecule is less symmetric than its core (ammine hydrogens), the levels are labelled in the core's group and the dump's About/note text reads `Symmetry from the CoN6 core: Oh; the whole molecule is C1, so a level's label describes its part on the core.` (a Jahn–Teller core: `CuN6 core: D4h, Jahn–Teller elongated` or `compressed`).
Gaussian 16 decks name the group with two digits, `Symmetry=(PG=D06H,Loose)`
(`PG=D6H` runs in D2h); C2, C2v and C2h give `Symmetry=Loose` only, and the
program then uses the molecule's full group.

Residue labels (`display residuelabels on`, #1437): a style made after the
toggle (Cartoon chosen on load) takes it too; water (HOH, WAT, SOL ...) and
one-atom ions get no label, and a label that would cover one already drawn
is left out, so a dense view shows a readable subset that changes with
rotation and zoom. With `ECCE_RESIDUE_LABEL_TRACE=1` the viewer prints
`ECCE_RESIDUE_LABELS: NAME @x0,y0,x1,y1 ...` (screen boxes) to stderr each
time the placed set changes. Test: `tests/apps/residue_label_colour_test.py`.

`select N ...` (Builder script) selects atoms N, ... (from 1).

`pbc sites ACTION key=value ...` (Builder script; `pbcsites ...` in a viewer
scene) is the **Sites** fold of the Periodic Builder. Actions: `replace`
(`new=Ti`), `remove`, `add` (`new=H|F|OH|OH2|NH3|CH3`), `select`, `voids`,
`fill` (`new=Na`). Keys: `sites=Al1,O` (site labels or elements, `any`),
`n=4|25%|all` (default 1), `near=Ti min=2.5 max=6` (distance in Å of the
nearest such atom, periodic images included), `spread=off` (random instead of
as far apart as possible), `seed=2`, `radius=1.2` (smallest void, Å, between
van der Waals surfaces). A key left out has its default, not the last value.
The answer is printed after `SITES:`; a refusal is an error of the line. Each
action is one undo step. A replicated cell becomes the cell. Labels come from
the CIF and are kept whole in the saved structure (`site_label_list:` in the
.mvm; the atom name keeps its first four characters for PDB/GROMACS); a
replaced atom's label follows its element (Al1 to Ga1). Each structure-changing
action adds a line to the structure's site history (`site_history:` block of
the .mvm, copied with the structure); `pbc sites history` prints the `pbc sites`
commands that rebuild the model, one per line after `SITES:`. The last
geometry of a CP2K/QE cell optimisation (workflow step, Duplicate with Final
Geometry) carries the cell of the last step (LATTICEVEC). Example:
`pbc sites replace sites=Nb1 new=Ti n=25% near=Na min=3`. Geometry without a
window: `tdat/SiteOps.H`. Tests: `site_ops`, `site_labels`, `step_cell`, `apps_pbc_sites`.

`pbc primitive` (Builder script; button **Primitive Cell** of the Periodic
Builder, #1523) turns the cell shown, replicates included, into the smallest one
of the crystal, one Undo step: silicon 8 atoms -> 2 with 60 degree angles, bcc
iron 2 -> 1 with 109.47. Use it before a band structure; an empty path of ECCE-PW
and Quantum ESPRESSO knows these cells. Tolerance 0.02 Å; the space group becomes
P1; spins are not compared, so keep the large cell of an antiferromagnet.
`pbc info` prints the panel's text (`PBC: text=`), which says what happened.
Without a window: `primitivecell::find` in `tdat/PrimitiveCell.H`. Tests:
`primitive_cell`, `primitive_cell_bandpath`, `apps_primitive_cell`.

`translate X Y Z [selected]` (Builder script) moves every atom or the
selected ones, as the Translate panel does; `pbc center on|off` and
`pbc showlattice on|off` tick the Periodic Builder's Center Lattice and Show
Lattice boxes. `pbc system NAME [yes|no]` is its **Keep cell** choice
(`triclinic`, `monoclinic`, `orthorhombic`, `tetragonal`, `hexagonal`,
`rhombohedral`, `cubic`): the tied lengths and angles then follow the typed
ones. `yes` lets a cell that does not fit be changed; without an answer such a
cell stays as it is and the command is an error. Undo and Redo bring the
choice back with the cell. `pbc info` prints `system=`.
`pbc equal on|off` still works: cubic, or rhombohedral when the angles are not
90 degrees. Rule without a window: `tdat/CrystalSystem.H`; tests:
`crystal_system`, `apps_pbc_edit`. All of these are errors without a lattice,
except that `showlattice` also works on the box
of an MD frame, below). A CIF imported by a script has
its cell hidden, and a CIF that gets bonds has a centred box, so its atoms
are on no cell face until both are set. Test: `tests/apps/polyhedra_test.py`
(`--png DIR` photographs, with peeling forced on under Xvfb).

## Cloud of dots (#786)

An orbital or density in the 3-D view as dots whose number per volume follows
|psi|^2 (orbitals, coloured by the sign of psi) or |rho| (densities). Choose
**Cloud of dots** in the MOs or cube panel's right-click menu, or in Render >
Display Settings..., which also has the number of dots (1000 to 200 000,
default 20 000). Kept in `wxbuilder.ini` (`MO/Surface`, `Display/CloudDots`).
The same orbital gives the same dots each time. The isovalue does not matter;
ELF, LOL, NCI and ESP views stay surfaces. Scripts: `display surface cloud`,
`display dots <n>`; `mosurf <name>` reports `cloud_shown`, `cloud_positive`
and `cloud_negative` (dots per sign). Core: `DotCloud::sample`
(`include/tdat/DotCloud.H`, test `dot_cloud`); scene node:
`include/viz/DotCloudNode.H`.

## Select heteroatoms (#1244)

Builder `Edit > Select Heteroatoms (not protein)` selects every atom outside
standard amino-acid/nucleotide residues except the ligand `Select Ligand`
would pick (the largest non-water, non-ion, non-additive residue); with no
ligand it selects everything non-protein except water. Delete then removes
them. Script command in `ECCE_BUILDER_SCRIPT`: `select_hetero`.

## Add Hydrogen on a PDB structure (#1244)

`Edit > Select Ligand` is a submenu of the ligand candidates (non-polymer,
non-water residues, `BNZ 400 (6 atoms)`), the likely ligand first, additives
after it, single atoms and ions last; it is refilled when Edit opens. Script
commands: `ligands` (prints the entries), `ligand N` (select the Nth),
`select_ligand` (the first). The Vina box's Ligand atoms use the same rule.
Ligand choice skips crystallisation additives by residue name
(`SGFragment::residueClass`: GOL, EDO, HED, MPD, SO4, ...), so 181L's ligand is
BNZ and not the larger HED.

Builder `Build > Add Hydrogen` (and the toolbar button) only turned nubs into
hydrogens, so a structure imported from a PDB file (no nubs) got nothing. With
residues and no nubs it now runs the residue-template path (the Residue table's
Add Hydrogens) and the status line says `Added N hydrogens to M of K residues`,
naming the residues that got none (waters). Residues without a template
(ligands) get hydrogens from their geometry: bond orders from lengths
(aromatic ring C-C 1.32-1.46 A), then hydrogens in the ideal directions for C, N, O, S. A structure with neither nubs nor residues (heavy atoms from
XYZ or CIF) is filled from its geometry the same way, each bonded group on its
own (lone ions and water oxygens are left alone). Nubs on a drawn part of a
structure with residues are filled and every residue is filled too, in one
undo step (#1251). With nothing to fill it says `No hydrogens added`. Script commands in
`ECCE_BUILDER_SCRIPT`: `import FILE` (File > Import of FILE), `resatoms`
(atoms per residue name), `menu Build|Add Hydrogen`; see
`tests/apps/builder_import_pdb_test.py` (also the XYZ and the 181L plus
`add C Tetrahedral 40 40 40` cases). The script command `add ELEM SHAPE X Y Z`
on a structure with residues and no residue being edited first inserts a new
residue `UNK` at the end and edits it, as Insert in the GUI's residue prompt
does; an atom with no residue to go into is refused with a message.

A click in the 3-D view (selecting an atom, clearing the selection on empty
space, Edit > Select All) leaves the camera where it is, also with Auto
Center on; an import, an edit that puts atoms outside the view and View All
still fit the structure (#1260). Script commands in `ECCE_BUILDER_SCRIPT`:
`zoom F` (camera angle or height times F), `inview` (`BUILDER: inview
outside=0|1`), `camerastate` (position, focal distance, angle or height),
`pickatom N` and `emptyclick` (what a click on atom N, or on empty space in
Select mode, runs), `viewall`. Test: `tests/apps/builder_click_camera_test.py`.

Builder Edit menu: **Invert Selection** (Ctrl+R, formerly Reverse Selection).
After a structure opens and after every Edit > Select command the 3-D view
has the keyboard focus, so Delete and Ctrl+Z act at once. Script commands
`undo`, `redo`, `ctrlz` (the Ctrl+Z key hook) and `focus` (class of the
focused window); see `tests/apps/builder_delete_undo_test.py`. `menuenabled
<Menu>|<item>` logs `BUILDER: menuenabled ... top=0|1 item=0|1`, whether a
click could reach a menu-bar item (`menu` sends the item even when greyed).
`delkey` sends a Delete key press through the frame's key hook with the 3-D
view focused; `undolabel` logs `BUILDER: undolabel [<Edit > Undo label>]
enabled=0|1`; `drawnstyles` logs `BUILDER: drawn N of M`, the atoms whose display
style the 3-D view still has (an undone atom outside it is not drawn);
`drawn` logs the atoms handed to the display nodes by element,
`BUILDER: drawn <El>=n ... total=N of M`; `drawnbonds` logs the bonds handed
to them, `BUILDER: drawnbonds drawn=N of M`, where M is the fragment's own
bond count — a stored bond the scene never draws shows up only here.
`labelcolors` logs
`BUILDER: labelcolors r,g,b ...`, the residue label colour of the main colour
node and of each style's own one; all follow the Foreground colour (#1353).

A PDB opened directly (`ecce-builder FILE.pdb`, as the file manager's Open
With does) is editable. If it holds records ECCE does not write, File > Save
goes to Save As instead of overwriting it; under `ECCE_BUILDER_SCRIPT` that
logs `BUILDER: save goes to Save As` and opens no dialog
(`tests/apps/builder_pdb_open_test.py`).

The `save` command calls the Builder's save directly, past the disabled menu.
On a submitted or finished calculation it is refused and logs
`BUILDER: save refused, the calculation is read-only`: state, structure and
results stay as they are (#1138). `savemenu` follows the menu's enabled state.

On a Ready calculation, a save that keeps the same atoms in the same order
(same elements and count), the same charge and the same multiplicity keeps
it Ready: theory and runtype details stay as stored and the input file is
written again with the new coordinates, through the same `DeckWriter` the
Calculation Editor's Save uses (#1580). The log says `BUILDER: message:
Saved.  Only coordinates changed, ...`. Any other change (an atom added,
removed or replaced, the charge, or `mult`) makes it Created as before; the
message names the change and says the runtype details go back to their
defaults in the editor and that constraints and fragment definitions number
atoms. A deck edited by hand is not rewritten: the calculation becomes
Created and the editor asks. Test: `apps_builder_keep_ready`.

## Scripted total charge and multiplicity

`ECCE_CALCED_SCRIPT` and `ECCE_BUILDER_SCRIPT` accept `charge INTEGER` and
`mult INTEGER` for the total calculation state, separately from `fragment N
charge Q mult M`. Set charge first, then multiplicity: e.g. `charge -1`,
`mult 2` for an 11-electron water anion. Charge changes keep an allowed spin,
otherwise choose singlet/doublet by electron parity. Multiplicity must be
positive, match electron parity and be at most the electron count plus one.
Invalid syntax or unavailable/read-only fields log `FAIL`. CalcEd invokes
the Charge/Spin typed-field handlers; invalid spin logs `FAIL` and selects
the GUI default. Builder rejects invalid spin without changing it.

CalcEd: `button save` persists the fields and regenerates input. Builder:
spin is stored immediately, `save` persists the structure charge; then save
in CalcEd to regenerate input (a changed charge or spin makes the calculation
Created). The regression is in
`tests/apps/calced_script_solvation_test.py` (`apps_calced_script_solvation`).
See [Scripting and AI assistants](../help/src/scripting-and-ai.md).

## Titles in generated input

Input generators preserve spaces and punctuation in the structure's `.frag`
`title:` line. ECCE-QM writes this as `title <text>`; ORCA includes it as a
`#` comment (hashes in the title become spaces so they cannot close the comment).
NWChem's displayed `Title` comes from the `.param` `annotation`,
while its `Start` name comes from `.param` `title`. Keep those metadata fields
distinct when generating decks. CP2K project names and QE prefixes still use
their existing identifier filtering and 40-character limit. Regression test:
`ctest -R inputgen_titles`.

Every `ctest` run ends with a short list: failed, skipped with the reason, partly
skipped, passed with few of their checks run, slow. A skipped test is not a passed
one. A test script that ran none of its checks fails (`tests/guard`). To skip a
part, `print("SKIPPED part: reason")`; to skip all, print the reason and exit 77.
For a log of a run: `tests/summary.py LOG`. Time limits stretch on a busy machine;
`ECCE_TEST_PATIENCE=4` stretches them by hand.

## Input generator byte parity

`tests/dialogs/run_tests.py` checks dialog fixed-choice values by running
each generator twice in fresh directories: the choice and `__ecce_probe__`.
Byte-identical deck and stderr mean UNMAPPED. The default run includes
retired generators and Vina; `--code CODE -v` prints contexts and activation
settings. `KNOWN_UNMAPPED` exceptions must still reproduce or the test fails.
Run `srun -c 3 ctest --test-dir build-cmake -R '^dialogs$' --output-on-failure`.
`srun -c 2 nice python3 tests/dialogs/probe.py --proof --output verdicts.json`
compares those verdicts with original Perl fetched read-only using `git show`;
`--code CODE --key KEY --value VALUE` narrows a reproducer. The JSON contains
every context, dependent-control setting and disagreement. See
`tests/dialogs/README.md` for prerequisites, fixture sources and cache scope.

`ai.xtb`, `ai.crest`, `ai.mlp`, `ai.mopac`, `ai.orca`, `ai.ecceqm`, `ai.gromacs`
and `ai.cp2k` run with Python 3 through
their shebangs. They share `scripts/parsers/ai_common.py` for dictionary,
fragment and `##tag##` handling. Dictionary and template passthrough values
remain bytes, including non-UTF-8 data. `ECCE_AI_DEBUG=1` retains the dictionary
and per-tag diagnostics on stderr.

Run `ctest --test-dir build-cmake -R '^parsers_ai_(inputs|common)$' --output-on-failure`.
The input test reads `tests/parsers/fixtures/ai-inputs.json` and compares every
file, stdout, stderr and status with original-Perl answers in
`tests/parsers/expected/ai-inputs.json`. `--artifacts DIR` keeps the bytes in
fresh case directories. `--docksplit PATH` selects the built xTB split helper
(CTest supplies it). `--capture-perl DIR` writes answers using original
Perl scripts held in DIR; never capture answers from a Python port.

ECCE-QM parity is registered as `parsers_ai_ecceqm`; run
`ctest --test-dir build-cmake -R '^parsers_ai_ecceqm$' --output-on-failure`.
`tests/parsers/ai_ecceqm_test.py` replays the inputs in
`tests/parsers/fixtures/ai-ecceqm.json` against original-Perl answers in
`tests/parsers/expected/ai-ecceqm.json`, including constraints, counterpoise,
stored examples, non-UTF-8 values, diagnostics and failure status.
`--capture-perl DIR --golden FILE` captures answers from the original Perl;
`--artifacts DIR` keeps every file and stream in fresh case directories.

Each copied example calculation records the shipped `stored/stamp` as `ecce:exampleStamp` (format, hash and size of the output, and a number if the copy was stored anew from the same output). When an example set is topped up (File > Open Example Calculations, or the first start after `kExampleSetVersion` changes), a shipped example whose recorded stamp differs is replaced by the current stored copy, but only if it is still exactly what ECCE copied: never run, no changed or added file, method, structure or annotation, and with a stamp. Every other one is kept and named in the message; rename it and open the set again to get the new one. The new copy is completed as `<calc>-example-new` before it takes the place. The Organizer log says `example refreshed: <calc>`, `example not refreshed (<reason>)` or `example kept: <calc> (<reason>)` (#1434, #569). The same test removes the untouched copy of an example the new set no longer ships (listed in `data/client/examples/dropped-examples.txt` with the identity of the last release that shipped it, by `StoredCalcCopy::unchangedSinceCopied`: never run, and its recorded fingerprint or a whole line of `earlier-copies.txt`); the log says `example removed: <calc> (no longer shipped)`, a topic folder left empty goes too (`example topic removed: <folder>`), a copy that was run or changed stays with its folder (`example kept: <calc> (<reason>, no longer shipped)`). When an example is dropped, add its line there.

An installed example set has its `stored/` folders in one archive, `data/client/examples/<set>/stored.zip` (uncompressed zip, made by the build with `tools/examples/pack_stored.py EXAMPLES OUT`; #569); the source tree and code packs keep plain folders. A script that needs a stored calculation of an install reads the archive, e.g. with Python's `zipfile`; the outputs and inputs are plain files. An example missing from the archive is read from its folder. Test: `ctest -R stored_files`.

The shipped Docking examples are regenerated with `tools/examples/redo_docking.py run --build BUILD --out STAGE` (real Launch through the test harness; needs vina and a built tree) and `install --out STAGE` (merges the result and rewrites `stored/stamp`). Never run `tools/examples/preparse.py` on docking: its `stored/` copy is a launched run. `preparse.py` exits 1 without storing anything when the install it runs (`ECCE_TEST_HOME`, else /opt/ecce) is another version than the tree, or when an imported calculation's `createdWith` is not the tree's version.

ORCA Theory Details sets `ES.Theory.SCF.Relativistic` (None, ZORA, DKH2, X2C: a route keyword; the basis is never exchanged. The library has x2c-SVPall/TZVPall/TZVPPall and SARC-ZORA-TZVP/SARC-DKH-TZVP (heavy elements); ai.orca warns `[Relativistic]` when Hamiltonian and set by name do not match, and writes SARC/J or x2c/J when RI is on with the default auxiliary set; ZORA-def2/DKH-def2 are typed in the final edit) and EPR properties (`ES.Theory.EPR.Use`, `.GTensor`, `.Hyperfine`, `.Elements`: element symbols or empty for all nuclei, written as `%eprnmr` with `aiso, adip, aorb`). Test: `tests/orca_epr`.

ORCA excited states (`ES.Theory.TDDFT.Use` 1) are written only for RunType Energy: with any other run type ai.orca refuses (`Calculate excited states (Theory Details) is only for an Energy run with ORCA ...`), because ORCA would optimise or differentiate excited state IRoot; optimise first, then an Energy calculation of the result. The input checker gives BAD `excited` for a deck with `%tddft` and Opt/Freq/EnGrad/NEB/IRC/GOAT on the `!` line unless `%tddft` has `iroot N` (then UNSURE). `ES.Theory.SCF.Dispersion` is not written for B97-D3, wB97X-D3, wB97X-V, wB97M-V, B97M-V (their own dispersion; the dialog greys it, ai.orca notes `[Dispersion]`), nor for the -3c composites; the checker gives BAD `dispersion` for D3/D4 next to one of them. `ES.Theory.SCF.RIMode` None writes no RI keyword: ORCA then uses its own default (RIJCOSX for hybrids, RI-J for GGAs). Tests: `tddft_setup`, `orca_dispersion`, `verify`.

ORCA parity is registered as `parsers_ai_orca`; its corpus and Perl answers are
`tests/parsers/{fixtures,expected}/ai-orca.json`. Run
`ctest --test-dir build-cmake -R '^parsers_ai_(orca|cpfrag)$' --output-on-failure`.
`ai_orca_test.py --capture-perl DIR --golden FILE` captures original Perl
without overwriting the checked-in answer when FILE is supplied; `--artifacts
DIR` retains all bytes. `parsers_ai_cpfrag` checks `cpfrag.py` fragment plans
and ORCA/ECCE-QM deck expansion; its `--capture-perl FILE` names an original
`cpfrag.pl`.

CP2K forces are read from both CP2K block forms (`FORCES| Atomic forces` and, for 2023.1 and earlier, `ATOMIC FORCES in [a.u.]`) into `EGRADVEC`; `tests/parsers/cp2k_old_forces_test.py`.

GROMACS and CP2K parity is registered as `parsers_ai_gromacs` and
`parsers_ai_cp2k`. Run `ctest --test-dir build-cmake -R
'^parsers_ai_(gromacs|cp2k)$' --output-on-failure`.
`tests/parsers/ai_misc2_test.py --code gromacs` (or `--code cp2k`) replays the explicit
`fixtures/ai-<code>.json` corpus against SHA-256 answers in
`expected/ai-<code>.json`, captured from the original Perl. Every written file,
stdout, stderr and status is compared. `--capture-perl DIR --golden FILE`
captures original Perl answers; `--artifacts DIR` retains the bytes for `cmp`.
GROMACS includes XML models through `md.gmxtask`, including fixed-reference,
zero-rate umbrella windows. Its dictionary keeps embedded colons and `!`,
and its tags replace whole lines; these differences use the shared helper's
GROMACS dialect.

## Job submission generator byte parity

`scripts/gensub` is Python 3. Callers run it by path through its #! line
(Launch via Ecce::scriptCommand, Register Machines' job preview), never
with an explicit `perl`.
Run `srun -c 3 ctest --test-dir build-cmake -R '^gensub_parity$' --output-on-failure`.
`tests/parsers/gensub_parity_test.py` checks all three stages: configuration,
queues and shell helpers; Gaussian, NWChem, ORCA and ECCE-QM; GROMACS, MOPAC,
xTB, CREST, Vina and MLP; Quantum ESPRESSO, CP2K and GAMESS.
`gensub_stage_a.json`, `gensub_stage_b.json` and `gensub_stage_c.json` are byte
goldens captured from the frozen original `tests/parsers/gensub.original.pl`.
`--stage A|B|C|AB|ABC` selects the stages (default ABC); `--capture DIR`
retains both runs for byte comparison. `--record --stage C --golden FILE`
regenerates one stage from the frozen Perl, and also checks the Python;
recording fails if any case differs or the Perl blob changed.
No calculation or job is launched. The frozen Perl is the test oracle only.
A compute host needs `python3` 3.6 or newer OR Perl 5 (the Launcher's
"Verifying remote python or perl..." step). The job monitor runs as
`python3 eccejobmonitor`, else `perl eccejobmonitor.pl` (both are copied; the
choice is made in `eccejobstore`'s `initMon` and logged as "runs the job
monitor with ..."; `ECCE_MONITOR_INTERPRETER=perl` forces Perl, for tests).
`pythonPath` and `perlPath` in `CONFIG.<host>` are PATH directories for them.
The client, data server and Windows need no Perl.
The job scripts gensub writes need only python3 3.6+ or Perl on the compute
host: the ORCA IRC end-point step is `ecce_ircend.py` (Python 3, standard
library only) when the host has python3 3.6+, else `ecce_ircend.pl`; the
`%pal` strip is `grep`. Where that text differs from the Perl-era goldens,
`DIVERGENCES` in the test declares it; `tests/parsers/ircend_parity_test.py`
runs the Python step against the shipped Perl one (`IRC_PERL` in gensub).
Its cases include the launch records of the stored examples, all replayed on one
made-up machine name, so regenerating examples on another computer changes no
golden.

## The unit cell against a reference (#702)

**Properties > Geometry > Unit Cell** compares the final cell of a periodic
result with a step (0 = the input structure), a CIF file, another calculation
or typed values, and gives volume and energy per formula unit. The arithmetic
is wx-free in `include/tdat/CellCompare.H`: the number of atoms gives the ratio
of the cells, and the smaller lattice is turned into the setting of the larger
(primitive to conventional); no common setting leaves volume per formula unit
and density; another substance is refused, except the same host with another
content of Li, Na, K, Mg, Ca, Zn or Al (LiCoO2 against CoO2): one row, `Volume
per CoO2`, with the volume change in the `%` column (#181). `ECCE_BUILDER_SCRIPT`: `list Unit
Cell`, then `unitcell [step=N|cif=FILE|calc=URL|cell=5.43 or A,B,C,AL,BE,GA]
[z=N] [zref=N]` prints the panel's text between `BUILDER: unitcell` and
`unitcell end`. Tests: `cell_compare`, `apps_unit_cell`.

`STRESSVEC` (kbar, compression positive, one 3x3 tensor per step of `TEVEC`) is
written for Quantum ESPRESSO relaxations only; Geometry Step Plots shows it in
GPa, tension positive (`stepseries Stress xx`). ECCE-PW and CP2K have `PRESSVEC` per step instead.

## Reading final periodic stress

In the Builder, **Properties > Geometry > Stress Tensor** displays the
final QE or MLP `STRESS` (nine Cartesian components stored in kbar).
The display negates and symmetrises this tensor and converts to GPa:
tension positive, compression negative. QE prints compression positive;
MLP stores minus ASE stress. Pressure is `-trace(display)/3` and must match
stored `PRESSURE` (1 GPa = 10 kbar), allowing printed rounding.
The panel gives principal values, pressure, von Mises and maximum shear,
and normal stresses along unit cell vectors as shrink/expand words.
Blue arrows point away from the cell for tension; vermillion arrows point in
towards the cell face for compression. They lie outside the cell, starting at
the face crossed by each principal axis, with one common magnitude scale.
Use **Show in viewer** to hide them. This uses final stress and geometry;
CP2K ingestion and directional surfaces are not
implemented. See [Viewer panels](../help/src/viewer-panels.md).

A linear molecule (two atoms or more, no cell) opens seen from its side, its
axis across the screen, and a flat one (up to 200 atoms) from its face
(`faceFlatStructure`, `wxviz/LineView.H`; also Reset View and
the Organizer's small picture); only the camera turns, and not after `sethome`.
Script: `sethome`, `resetview`, `camerastate` (prints `back=` and `right=`);
test `tests/apps/viewer_lab_test.py line flat`.

GROMACS Verify, "Also check with GROMACS on MACHINE" (#371): `RemoteInputCheck`
(wx-free; `RemoteCheckRow` is its row in the window) runs the scripts of the launch
check (`gromacs.launchpp`, `gensub -k gromacs.remotecheck`) in a temporary folder
`ecce-verify-*` on the machine, off the GUI thread, and removes it; one left by a lost
connection goes at the first check there after a day. The login is the one Launch fills in
for the task. Limit
`ECCE_REMOTE_CHECK_TIMEOUT` (30 s). It never asks for a password. Test
`gromacs_verify_remote`.

The mouse wheel never changes a list or a number field (`wxgui/WheelScrolls.H`,
installed by `ewxApp` for every program, the Calculation Editor included, and by
`ecce-dialog` for the Details windows; test `wheel-fields`): in a scrolling panel
it scrolls the panel, over a slider too. A dropped-down list scrolls. The
exception, Rotation X/Y/Z, is marked with `wheelTurnsField`; a slider outside a
scrolling panel keeps the wheel.

Rotation X/Y/Z below the 3-D view turn about the screen's horizontal, vertical
and line of sight (Y and Z were exchanged up to 9.7.2); Enter or leaving the
field applies the number, and the fields follow a dragged view, Reset View and
the view a linear molecule opens with. Script: `rotationfields` prints number,
place and width of the three.

Every export dialog of the Viewer and Builder is an `ExportFileDialog`
(`wxgui/ExportFileDialog.H`; use it for a new one): it opens in the folder of the
last export (`EXPORT_DIR` in the global preferences), the first time in the
user's documents or home, with the name `<calculation>-<panel>.<type>`. Script:
`exportclick <folder|cancel> <start of the button's label>` presses the button
and logs `EXPORT dialog folder=... name=...`; test `viewer_lab_test.py export`.

With one atom selected the Builder/Viewer shows `El N  (x, y, z) Å  RES` at the
bottom left of the 3-D view; with two atoms the distance `El N - El M  d Å`
(#1236). Builder script `selectoverlay [N [M]]` (from 1; Builder and Viewer tabs and the scene script) selects those atoms and
prints `SELOVERLAY: <count> [<overlay text>]`; test
`tests/apps/atom_numbers_test.py`.

Build > Cut Cluster (#1033) turns a periodic structure into a non-periodic
cluster around the selected atoms. Builder script:
`cutcluster R [center N] [whole none|molecules|units] [cap none|H|OH]` (R in
Angstrom, N from 1; without `center` the selection is the centre). It prints one
`BUILDER: clusteratom EL X Y Z` line per atom and `BUILDER: cluster atoms=N
caps=M`; undo restores the periodic structure, with the repeated cells and the
selection that were shown in the Periodic Builder. The geometry is in the wx-free
`tdat/ClusterCut.H`; test `tests/apps/builder_cut_cluster_test.py`.

Build > Rotamers (#643) turns the OH, SH, NH2, OMe, CHO, COOH and similar end
groups of a molecule to 0/180 (flat neighbour) or 60/180/-60 degrees, optimises
at most 40 starts with xtb on this computer (GFN2-xTB, GFN-FF above 100 atoms)
or else with Clean's force field, and lists the different ones. Use it before a
DFT optimisation of a molecule built from SMILES. Builder script: `rotamers
[use N] [forcefield]` (default `use 1`, the lowest; `use 0` only lists). It
prints `BUILDER: rotamers starts=N optimised=M different=K method=...` and one
`BUILDER: rotamer E kJ/mol GROUP TORSION, ...` line each. The geometry is in the
wx-free `tdat/Rotamers.H`; tests: ctest `rotamers`,
`tests/apps/builder_rotamers_test.py`.

Build > Complete Shell with Water (#643) adds n waters to a bound or bare metal
ion: existing donors stay, O goes to the free positions (trans in an
octahedron; four donors in all give a tetrahedron), H points away. Builder
script: `watershell N [distance A] [ion I]` (I from 1; default the selected or
only metal, and a usual M-O distance). It prints `BUILDER: watershell ion=I
donors=D waters=N distance=A atoms=T`, with ` tight` if a water is too close to
another atom. The geometry is in the wx-free `tdat/WaterShell.H`; tests: ctest
`watershell`, `tests/apps/builder_rotamers_test.py`.

Build > Ligands round an Ion (#643) puts n copies of the one molecule drawn
beside a metal ion (of water when the ion is alone) round it from random starts,
donor towards the ion, optimises each with xtb (GFN2-xTB; GFN-FF above 100 atoms,
beyond a total charge of +-3, or with `gfnff`) and lists the different ones.
Builder script: `ligands N [donor I] [distance A] [ioncharge Q] [ligandcharge Q]
[starts N] [seed N] [gfnff] [use N]` (20 starts, seed 1, `use 1` = the lowest,
`use 0` only lists; I is the atom number in the drawing). It prints `BUILDER:
ligands ion=M donor=X count=N charge=Q starts=.. optimised=.. different=..
method=..` and one `BUILDER: ligands E kJ/mol 4 O at 1.88 A` line each, and sets
the total charge. Geometry: wx-free `tdat/IonStarts.H`; the xtb runs and the
window it shares with Rotamers: `src/apps/builder/StartsRun.H`; tests: ctest
`ionstarts` (`ionstarts_test --xtb /usr/bin/xtb` for the whole search).

Build > Ion Sites on a Cluster (#643) puts one ion at random places round the
drawn cluster, which stays rigid, lets it settle with GFN-FF (xtb) and lists the
sites that differ by symmetry: terminal, bridging, pocket (1, 2, 3 or more atoms
touched) or loose. Builder script: `ionsites ION [ioncharge Q] [clustercharge Q]
[starts N] [seed N] [use N|terminal|bridging|pocket|loose]` (100 starts, seed 1,
the cluster charge of the drawing; `use 1` = the lowest, a kind = its lowest,
`use 0` only lists). It adds the ion without bonds and sets the total charge.
Repeated after an undo it uses the last scan again, so one script can save a
structure per kind. It prints `BUILDER: ionsites ion=Na charge=1 cluster=-2
starts=.. settled=.. away=.. fused=.. failed=.. different=..` (fused: the ion
fell onto an atom, an error of the force field) and one `BUILDER: ionsite E
kJ/mol starts=N pocket: 3 O at 3.13 A` line each. The energies are for screening
only. Code: `tdat/IonStarts.H` (`scanSites`), `scanIonSites` in `StartsRun.H`;
tests: ctest `ionstarts`, `tests/apps/builder_rotamers_test.py`.

Build > Solvate (#1118) fills the periodic cell, or a rectangular cell of
the structure's extent plus a margin (structure centred), with a shipped
solvent box (`data/client/solvents/*.xyz`), on the client, for any code.
Builder script: `solvate [solvent NAME|FILE.xyz] [margin A] [scale S] [fill
box|shell|number] [thickness A] [count N] [seed N]` (defaults
water216, 10 A, 1.0, box, 5 A, 50, 1; `fill shell` puts whole molecules whose
nearest atom lies within `thickness` of a solute atom round the structure and
adds no cell, for a cluster in a quantum code; `fill number` inserts `count`
molecules at random orientation with `seed` (same seed, same result) into the
cell, or without one evenly through the `margin` shell round the structure,
and says "N of the M molecules fitted" in `note=` when not all do;
`SolvateCmd` parameters fill/thickness/count/seed, library `solvate::shell`,
`solvate::insert`; a solvent with a `/` is read as a file of the same
format as the shipped ones: first line "natoms atoms-per-molecule", second
the box edges in A; scale times the sum of vdW radii is the solute-solvent
cut-off). Solvents tip4p216 and tip5p216 carry virtual sites (atom types MW,
LP; O-M 0.15 A, O-L 0.70 A): used for nothing but the box file, never added as
atoms (`SolventBox::virt`). It prints `BUILDER: solvate molecules=N added=M atoms=T cell=A B C
density=D`; undo removes the solvent. Waters are HOH residues (OW, HW1, HW2),
and GROMACS Prepare skips `gmx solvate` for a structure whose box they fill
(`Solvent already present ...` in its output). A few crystal waters are kept
and the box is filled round them; a solvated file without a usable CRYST1 gets
a box drawn round its atoms and a WARNING. The geometry is wx-free in
`tdat/Solvate.H`; `solvate_cli SOLVENT.xyz SOLUTE.xyz|- MARGIN|"a b c"
[SCALE]` (build tree) writes the solvated XYZ to stdout. Tests: ctest
`solvate`, `tests/apps/builder_solvate_test.py`. The old Solvate window
(Condensed Reaction Study) opens only with Preferences > Advanced
"Separate Solvate window" (`ECCE_SOLVATE_WINDOW=1`); otherwise a Solvate
task opens in the Builder and a new Condensed Reaction Study gets no
Solvate task.

For isolated GUI checks, `ECCE_BUILDER_SCRIPT` accepts `list Stress Tensor`,
`stressinfo` (panel summary plus one `label N anchor=x,y,z` line per principal axis; anchors lie outside the cell), `vector STRESS` (the six rendered half-arrows),
and `viewer Stress Tensor` (toggle). `tests/apps/stress_tensor_test.py`
checks a hand-computed tensor and the tensile QE Al cell example;
`--unit-only` runs just the wx-free arithmetic, `--png DIR` keeps pictures
and logs for visual review. Run with a private installed tree and the
test harness as described below.

Tools > Geometry Constraints is a panel of the Builder's side column. Deleting an atom removes
its constraints; undo restores both. `ECCE_BUILDER_SCRIPT` drives it with `constraints show`,
`constraints text` (shown or not, and the text the panel displays),
`constraints select I J ..` (1-based atoms), `constraints press constrain|restrain|fix yes|no`,
`constraints scan <steps> <step> [yes]` (the selected 2-4 atoms, step in Angstrom for a
bond and degrees for an angle or torsion, steps 1-500, step not zero; the same code
as OK in Scan..., a refused line FAILs with the dialog's message; a trailing `yes` confirms a pair of
unbonded atoms, e.g. a hydrogen-bond O...O distance),
`constraints delete I J [K [L]]` (removes the constraint on exactly those atoms, as Remove does;
FAIL when there is none), `constraints list` and `constraints stored`; `save` writes `Parameters/GeomConstraintModel.gcst`.

Whether an optimisation held them: after a Geometry or GeoVib run, an import or a re-parse the job store compares
the last GEOMTRACE table with the stored constraints (0.01 Angstrom, 0.5 degrees, fixed atoms 0.01 Angstrom after
superposition). What was not held is in `ecce:runStatusReason` (the warning at the top of the Progress box, and in the Organizer's message area): the line
`Geometry Constraints not held:`, then one line per value, "C1-C11 was to be held at 2.200 Å; the final structure has 1.536 Å".
`ecce-check-props <folder>` prints them (`<calculation> <tab> not held <tab> <code> <tab> <line>`, exit 1), and the
Checks table (`ecce-si-export --checks`) has "held values not held" under `problems`. Never use such a result as the held
geometry. No line means held, except for a scan, a restraint, a run that ended early or did not converge, and a result read before this check
existed: `ecce-reparse` it first (Gaussian input of ECCE 9.7.1 and earlier let go of distances, angles and dihedrals).

`ECCE_BUILDER_SCRIPT` also accepts the Conformers-panel hooks `gtenselect
<rank>...`, `gtenfit`, `gtenthumbs`, `gtenpng <file>`, `gtencsv <file>`,
`gtenviewer on|off`, `gtensort <column> up|down` and `gtendistinct <rmsd>
[n|0] [window]` (open the panel with `ECCE_OPEN_PANEL=Conformers`), so one
script can set `background 1 1 1` and select conformers. `gtendistinct` is
the panel's **Select Distinct...** button: it runs `ecce-ensemble pick
--json` on the calculation, selects the picks' `energy_rank` rows and prints
`GTSTRESS: endistinct ranks=<r>... note=<n distinct of N; m merged within X Å>`. Output goes to stderr as `GTSTRESS: ...` lines; the same
commands work under `ECCE_VIEWER_SCENE`. Test: `tests/apps/ensemble_patterns_test.py`.

The **MOs** panel marks HOMO and LUMO (`motable`: `named HOMO <row>`), shows the
isovalue as a number in au (`isoText <number> <log10>`), and draws an orbital when its row is clicked or reached with the
arrow keys; the newest choice wins and there is no Compute button (the
**Surfaces** entry keeps it). **Show surface** unticked hides the surface, and
a click then only selects. Scene commands: `moclick <n>...` (rows clicked
without a pause), `mowait running|progress|done`, `moshow 0|1` (the box) and
`mosurf <name>` (writes the orbital drawn, the one selected, and whether the
surface is visible). `moselect` only selects. Test:
`tests/apps/mo_click_test.py`.

`surfmesh <name>` (Builder scene script, after an MOs-panel surface is drawn)
writes `<name>.txt`: per isosurface its threshold, vertex and triangle counts,
boundary edges (used by one triangle; 0 means closed), edges used by more than
two triangles and edges whose two triangles wind the same way, plus the grid
dimensions and step (A). Test: `tests/apps/surface_closed_test.py` (`--res N`
sets the grid points per axis, `--shot DIR` saves PNGs).

`paneorder`, `dropat <panel name> <pos>`, `dockfloating` (Builder scene
script): `paneorder` writes `paneorder.txt`, the shown docked panes of the
Properties column top to bottom, and `paneall.txt` (every pane: floating, shown, dock direction, layer, row, position); `dropat` docks a panel into that column at
dock position `<pos>` as a mouse drop would; `dockfloating` is the Dock
button. The Properties list stays first in the column whatever the drop.
Test: `tests/apps/mo_explore_workflow_test.py` (e).

`dropside <name> top|bottom|left|right ctrl|noctrl <panel name>` (Builder scene
script, #1215): the drop of a floating panel on that side with or without Ctrl;
writes `<name>.txt` as `docked=<0|1> floating=<0|1> dir=<n>`. A floating panel
docks without Ctrl only on the right; on top, left and bottom only with Ctrl
(and the drag preview shows only then); the Log also docks without Ctrl on its
own side (the bottom in the one-column layouts, #1579). Test: `tests/apps/dock_ctrl_test.py`.

Builder **View > Put Log Back** (#1579): docks a floating Log, or one docked
elsewhere, back in its place (folded at the bottom in the one-column layouts,
with the tools in Classic); nothing else moves. Script: `menu View|Put Log
Back`; `layout <name>` shows where the Log is. Test:
`tests/apps/builder_log_home_test.py`.

`panelpaints <name> <ms> <property>` (scene script, `ECCE_VIEWER_SCENE`,
#1263): clicks `<property>` in the Properties list and writes every paint of
a window inside the MOs/Surfaces panel for `<ms>` to `<name>.txt` (`paint
<class> <WxH then> now <WxH> shown 0|1`, then `panel <WxH> paints N`).
`tests/apps/props_switch_paint_test.py` checks that no hidden window or
superseded layout of that panel is painted.

Scene script, for structures with beads as well (#1202): `measure <i> <j>` puts
the distance label on two atoms (from 1); `atomlook <name>` writes per atom its
name, label, x y z, drawn radius and colour to `<name>.txt`; `povray <name>`
writes `<name>.pov` as File > Save does. `viewer-scenes <outdir> <script>
<file.mvm>` runs a script on a stored structure without the Builder. Test:
`tests/beads/beads_viewer_test.py` (`--time` for frame times of 5000 beads).

POV-Ray rendering (`src/util/genutil/PovrayProgram.C`): File > Save As with
type POV-Ray writes the `.pov` file; with **Display** ticked in the POV-Ray
options it is rendered to a PNG by an external POV-Ray, found from
`ECCE_POVRAY`, then Edit > Preferences > External programs > **POV-Ray**
(`Povray` in the global preferences), then `povray` on PATH (on macOS also
`/opt/homebrew/bin`, `/usr/local/bin`, `/opt/local/bin`). The Debian/Ubuntu
`ecce-client` package Recommends `povray`. Not found: the `.pov` is still saved
and a message says what to install (`sudo apt install povray` on Debian/Ubuntu)
and that File > Ray-traced Image (PNG)... needs no other program. POV-Ray for
Windows' `pvengine64.exe` is not looked for; give a command-line POV-Ray there.
Test: `povray_program` (`tests/util/povray_program_test.C`).

A GROMACS run whose particles are all Martini beads (masses 36, 45, 54, 72) is
stored and shown as beads (#1201): launch writes `ecce-structure.mvm`, marks the
.mdp `; ECCE-BEADS`, and the Viewer and Geometry Trace use the beads (radius
from sigma of the type, colour by type letters; frames are BEADTRACE in
Angstrom). Any other GROMACS run is unchanged. Test:
`tests/martini/beads_view_test.py`.

Files with beads (#1202): a `.gro` or `.pdb` whose residues are all Martini ones
(POPC, W, ... with bead atom names) or whose topology beside it (same name `.top`
or `.itp`, else `topol.top`; included files are read, `[atoms]` and `[ atoms ]` alike) lists masses 36, 45, 54, 72, opens as beads, never by
element from names like C1 or W. With the topology the bead types, sizes and bonds
come from it; without, from the names and there are no bonds. A message says which.
Any other `.gro`/`.pdb` is read as before. A LAMMPS data file (`.data`,
`.lmpdata`, `.lammps`) opens read only, one bead type per atom type, radius half
the mean bond. Code: `BeadFile::apply` and `readLammpsData` in
`src/tdat/chemistry/BeadFile.C`; test: `fragreaders`.

Martini 3 membranes (#1201, #1204) are made by scripts of the pack MARTINI, which
comes with ECCE, and by GROMACS Prepare, source *Coarse-grained (Martini 3)*. P is `$ECCE_HOME/data/client/packs/MARTINI/parsers`
(`packs/MARTINI/parsers` in the source tree).
`P/martini_bilayer.py --lipids POPC:45,CHOL:19 --out DIR` (number in each leaflet), or
`--upper` and `--lower` for two different leaflets; `--list` names the lipids (PC, PE, PG,
`CHOL`). `--random` starts from a random mixture; its steps are minimise, settle, assemble and relax (the last with
each side of the box free, Parrinello-Rahman). Counter-ions are added; `--salt` in mol/l, `--temperature` in K, `--ns`. DPPC needs
323 K to be fluid. `run.sh` in DIR runs the steps; `P/martini_membrane.py --dir DIR
--begin PS` gives area per lipid and thickness; cholesterol counts as a lipid.

Of a stored GROMACS run: `ecce-gmxanalysis CALC membrane [--begin PS] [--end PS] [--csv|--json]`
(#1205, #1208), Martini beads or all atoms. `begin` in ps, without it the averages leave out the first
third; `series` has the whole run, `summary` the averages with errors from five blocks: `area per lipid`
(nm², all lipids counted, sterols too; with unequal leaflets also one for each), `thickness` (Luzzati, nm;
missing without bulk water) and `distance between the phosphate groups`. `groups --json` lists it under
`offers` (`key`, `label`) when the run has two leaflets across z. It comes from the pack
(`parsers/martini.mdanalysis`; format in `docs/adding-a-code.md`). Panel: `gmxa analysis membrane`,
`gmxa set begin NS` (**ns** here), `gmxa run`, `gmxa set plot thickness`. Help page: `gromacs-membrane.md`.
Test: `tests/martini/analysis_test.py` (`martini_analysis`).

For GROMACS Prepare: `P/martini_source.py VALUES OUT`. VALUES has lines `name=value`:
`Lipid1`..`Lipid4` with `Share1`..`Share4` (%), `LipidsPerLeaflet` (64), `WaterPerLipid`
(15 beads, 4 molecules each), `Salt` (0.15), `Temperature` (310), `Seed` (1); `Leaflets=each
its own` with `LowerLipid1`.. and `LowerShare1`... `Start=random mixture` (default `ready bilayer`) puts twice
`LipidsPerLeaflet` lipids and the water at random in a cube, another mixture for each `Seed`, ignores `Leaflets`, and
asks for isotropic pressure, 0.1 ns of Equilibrate and 150 ns of Dynamics: the lipids assemble themselves, but not every
start ends in a bilayer, and `summary.txt` says so with the time to expect. By script `set pack:Start random`, `set pack:Seed 2`. It writes `conf.gro`, `topol.top` with its
includes, `index.ndx` and `summary.txt`. A Prepare whose recipe is `SOURCE=built`
(`echo SOURCE=built | md.gmxprep`) takes any complete system: put `conf.gro` in the run
directory as `conf.gmxmin`, `topol.top` as `topol.gmxmin`, and the other files under their
names. It adds no water and no ions and keeps the box.

The first lines of such a topology say how it must be run, for any force field:
`; ECCE-RUN <all|optimize|equilibrate|dynamics> <mdp name> = <value>`, `; ECCE-RUN source =
<force field>` and `; ECCE-RUN group <name> = mol:<molecule> ...`. Opening the Optimize,
Equilibrate or Dynamics editor takes them into its fields and stores them, as long as the
user has changed nothing (`<GmxTaken>` in the model is the mark; a new build is followed).
A launch does the same for a task whose editor was never opened, whichever way it is launched
(Launch, Launch Selected, `ecce-launch`, auto-run): the `.mdp` is written then, also over one that
holds ECCE's defaults, and the launch says so in one line. An `.mdp` edited by hand stays, and so does a task that ran.
By hand: `gmx_run_lines.py MODEL.xml topol.top NEW.xml` (MODEL with default
settings), then `md.gmxtask < NEW.xml`. Verify and Launch warn about other values
(`gmx_check.py`), never about run length, temperature or a shorter time step. Verify also reads a system
whose Prepare job has not run (`verify-checks`). `; ECCE-WATER W 4` says that one `W` stands for
four water molecules.
For a protein or a box, `md.gmxprep` writes these lines for the force fields with `use = yes` in
`scripts/parsers/gmx_force_fields.ini`: GROMOS (1.4 nm, `all-bonds`) and CHARMM36 (1.2 nm, force
switch from 1.0 nm, `DispCorr = no`). The other families are there with their sources, for information;
their runs keep 0.9 nm. For topologies that include a force field of the table, Verify and Launch warn only
when `rvdw` is off by more than 0.05 nm or CHARMM36 has no switch. In the model `<UseSHAKE>0` is
`constraints = none`, `<UseSHAKE>1` `h-bonds`, with `<AllBonds>1` `all-bonds`; by script (`ECCE_TEST_MDED`)
`bonds [none|h-bonds|all-bonds]` in the Optimize, Equilibrate and Dynamics editors. A `constraints` line in `GmxExtraMdp` wins.
Tests: `gromacs_run_lines`, `gromacs_force_field_settings`, `run_settings_at_launch`.
GROMACS run control (#1483): the Optimize, Equilibrate and Dynamics editors of a GROMACS task show a
**Run control** page (`scripts/codereg/gromacsruntype.dlg`, built from `md_runcontrol.dlgi` like LAMMPS's
and ECCE-MD's run types) instead of the Optimize/Dynamics and Files pages; NWChem's editors keep those.
Keys `ES.Runtype.GROMACS.*` in fs and bar (`Ensemble Temperature TimeStep Steps TempDamp Pressure PressDamp
Compressibility TemperatureRamp FinalTemperature HoldSteps AnnealStart Resume InitialTime RemoveCM
RemoveCMEvery ThermoEvery FrameEvery`; Optimize: `MaxSteps MinimizerStep ForceTolerance`). The page is a
view of the task model: `md.gmxtask --runcontrol-values MODEL.xml` prints a model's values in those keys,
`md.gmxtask --apply MODEL.xml VALUES OUT.xml` writes the `name=value` lines given into the model (ps, Pa);
the `.mdp` path itself is unchanged (test `gromacs_runcontrol_identity`). By script (`ECCE_TEST_MDED`):
`runcontrol` (`name=value|...`), `runcontrol-set NAME VALUE`. `gmx_check.py` refuses pressure coupling
without temperature coupling and an annealing that ends before it starts.
Prepare's editor by script (`ECCE_TEST_MDED`): `set source martini`, `set pack:Lipid2 CHOL`
(the first word is enough), `set pack:Share2 30`, `set pbuild go`, `save`, `frame 1366 768` (window size);
`fields` has `pack=`, `packvalues=`, `packtext=`. In the Dynamics editor `pairlist-set 20` types the pair list interval. A tool that replaces a task's structure sends
`ecce_url_property` with the name `structure`: a Viewer open on the task reads it again, unless it has
unsaved changes. A pack adds a source with `parsers/<name>.gmxsource`
(label, dialog, builder). Tests: `prepare_pack_source`, `gromacs_run_lines`.
Tests: `tests/martini/bilayer_test.py`, `gmx_test.py`, `prepare_test.py` (`martini_prepare`;
`--long POPC --out DIR` makes real runs and compares area and thickness with published ones).

Options > Show Water (#1201) draws or hides water; it never changes the
structure, and is kept per open structure, not as a preference. Water is a
residue named as water, or a bead without bonds of type W, SW, TW, WF or PW
(`LigandSelect::waterAtoms`, the one list). A bead system with more than half
water opens with it hidden, and a message says so. Scene script
(`ECCE_VIEWER_SCENE`): `water on|off|auto`; Builder script
(`ECCE_BUILDER_SCRIPT`): `showwater on|off|?`, which prints the number hidden.

`saveimage <path.png> <factor> [white]` (scene script, `ECCE_VIEWER_SCENE`)
is File > Save Image...: a PNG of the 3-D view at `factor` (1, 2, 4) times
its size, drawn with blended transparency (not the on-screen screen-door
mode), supersampled edges and line widths scaled with the factor; `white`
replaces the view's background; the corner texts are left out and atom
labels grow with the factor. It works under `ECCE_BUILDER_SCRIPT` too, where
`saveimagemenu <factor> <white|keep> <path>` runs File > Save Image... with
its dialogs answered. At factor 2 or 4 the shown orbital/density is recomputed
on a grid `factor` times finer in spacing (at most 160^3 points) for the render
only, then redrawn as before (log line `MOPANEL: fine grid NXxNYxNZ (screen
...)`). The MOs panel's own grid (orbitals, densities, ELF/LOL/NCI) is spaced
0.1 A, widened only to stay under 2 million points (300 000 when it is computed
by the per-atom walk: localised orbitals, no results.h5, `ECCE_SURFACE_PROPS=1`); the Define Grid dialog's
points per axis are a minimum (#1557). `gridfaces <name>` also writes `dim`
(points per axis) and `ms` (grid compute time of the last Compute, face-check
rounds included), `enclosed` (the share of the integral of field² over the grid
where |field| is at least the isovalue) and `norm` (that integral in bohr⁻³, about
1 for an orbital the box holds whole); `mogridspacing <A>` sets the spacing of
the next compute. An orbital (MO or localised MO) starts at the value of the
**Start at** list beside "Ignore |coef| <": "90 %" (default; the
isovalue whose surface encloses 90 % of the orbital's probability on the grid,
recomputed per orbital, so it does not depend on the spacing) or "0.05 au"
(fixed). Choosing one moves the drawn surface and holds for the next orbital;
scene command `mopreset 90|0.05`. A box that holds less than 95 % of the orbital logs
`MOPANEL: the grid box holds only N % of the orbital`. The total **Density**
starts at 0.9 x the smallest density at the midpoints of the drawn bonds (#1559;
from results.h5's orbitals when present, else the grid), so every bonded pair is
joined; with no bond drawn (one atom, He2 at 3 A) it starts at 0.05 au. Spin,
deformation and Fukui densities and ESP keep their fixed starts; read the value
with `gridfaces` (`iso`). A recompute of the same
surface (a grown box, Save Image) keeps the slider's value. `tests/apps/surface_smooth_test.py`
judges spacing and facets from it and `exportiso`, and compares the starting
isovalue at 0.1 and 0.2 A for both presets. Use it for documentation figures. The image is drawn from the viewer the
scene script itself drives, so `viewall`, `zoom` and `rotate` before it show
in the PNG with or without `ECCE_VIEWER_SCENE_HOLD` (#1090). `depthcue on|off` runs the Depth cueing toggle's handler (#1214); `ortho on|off`
switches the camera between orthographic and perspective (then frames the
scene), so a `saveimage` after it is an orthographic figure; `zoom <f>` scales
the height of an orthographic camera, and `camera` prints `type orthographic|perspective`.
`scale <px per A>` sets an absolute scale (screen pixels per Å, the same
in every picture of a series; `saveimage` factor N multiplies it by N): exact
everywhere for the orthographic camera, in the focal plane only for the
perspective one (it moves the camera along its axis); the shorter window side
counts (#1133). Test:
`tests/apps/saveimage_test.py`.

`raytrace <path.png> [W H | 1x..4x] [plain|glossy|soft|publication] [draft|good|best] [white] [gradient] [shadows] [ao] [outline] [noshadow] [noao] [fog|nofog] [nofit] [cancel]`
(Builder script, `ECCE_BUILDER_SCRIPT`; a scene script hands it over) is File >
Ray-traced Image (PNG)... with its dialog answered: ECCE's own ray tracer
(`src/util/genutil/RayTracer.C`; no POV-Ray or any other program) draws the
view in the viewer's camera (perspective or orthographic). Atoms and bonds are
exact spheres and cylinders in the styles, radii and colours on show (atom
opacity too), read from the ChemDisplay nodes; surfaces, polyhedra, arrows and
cell-image spheres come from the scene graph (`src/wxviz/viewer/RayTraceScene.C`),
lines (cell edges, mesh surfaces) as thin cylinders in their plain colour.
Looks (the dialog's Look choice; the word sets the look first, the other words
change it): `glossy` (the default) shades as POV-Ray draws ECCE's own .pov export
(PovrayCmd): one white point light about an Angstrom behind the camera, atoms and bonds
with its plastic finish (ambient 0.4, diffuse 0.8, phong 1 of size 40: white
highlights, the colours as the view has them, pure white hydrogens), transparent
surfaces with its glassy finish (ambient 0.8, diffuse 0.7, specular 0.5 of roughness
0.05, what lies behind shows through unfiltered), hard shadows, no outlines, no fog;
`plain` is lit as the viewer is, no shadows, occlusion or fog (a sharp copy of the
view); `soft` is glossy with soft shadows (`shadows`: part of the light comes 45
degrees up and 35 to the left, as an area light) and ambient occlusion (`ao`);
`publication` is soft with outlines and best quality. `fog` adds depth cueing.
The picture is fitted to the structure (4 % margin each side; the eye and direction
of view stay, the picture window narrows or widens) unless `nofit` (the dialog's Fill
the picture with the structure), which keeps the view's framing.
Transparent surfaces cast no shadow and darken nothing, as in the view. Jittered
supersampling with 1, 16 or 25 samples a pixel for draft, good, best; `outline`
draws smooth black lines centred where the depth jumps (2.5 px at 1200 x 900, wider in
step with larger pictures). The far wall of a transparent surface (its normals facing
away) is not drawn, so the tint is not doubled.
Without W H the size is twice the view's (`1x`..`4x` for another multiple; the
longer side held to 3200 px), as the dialog offers; the background is the view's
unless `white` (the dialog starts with White background on); `gradient` (the dialog's
Light grey gradient background) fades it from white at the top to a light grey. Solid surfaces (isosurface
lobes) show only their front faces, as GL culls them; lobe colours come from
their own packed vertex colours. Multiple bonds are drawn as the view draws them
(ChemDisplay::getBondPieces), atom labels and SoText2 text as a 2-D overlay.
Rendering runs on worker threads; after half a second a progress dialog offers
Cancel; `cancel` presses it once the first row is done (log
`BUILDER: raytrace cancelled`, nothing written). Not drawn: bond labels,
residue styles (ribbons, tubes), the selection highlight. A picture
larger than the view recomputes the shown orbital/density on a finer grid first,
as Save Image does. Log line: `BUILDER: raytrace WxH LOOK QUALITY: N primitives, S
samples a pixel, T threads, X s`. The picture does not depend on the number of
threads (random numbers come from the pixel). File > Save As... offers the same
as the type "Ray-traced image (*.png)", and the Trajectory panel's Output > Format
has "Ray-traced PNG" (one PNG a frame, `<prefix><step:05>.png`, the glossy look at Good quality, the
viewer's background, the view's framing for every frame; not scriptable, no test). Tests: `raytrace_unit` (the renderer on
scenes with known pixels) and `tests/apps/raytrace_test.py` (the water example);
`tests/apps/raytrace_look.py` (not a ctest test) draws ibuprofen space-filling, turned
ball-and-stick and with its opaque surface, the water HOMO and tilted benzene, glossy
(`<name>-ours.png`), soft and publication at 1200 x 900, beside the viewer's picture and a POV-Ray export (`<name>-pov.pov`), to
judge by eye; with `ECCE_RAYTRACE_DUMP=<dir>` every ray-traced picture also
writes its scene there (`raytrace::readScene`), to tune the look outside ECCE.

Layer Builder (`ECCE_BUILDER_SCRIPT`): `pbclayer <field> <value>` sets a field (layers, spacing, shifta, shiftb, ion1/ion2/ion3 with ion1n, ion1q, ion1min and likewise 2 and 3, water, watermin, seed); `pbcpress layers` presses Build Layers. Three ion rows. Test: `tests/apps/pbc_layers_test.py`.

**Polymer crystals (#694).** Builder > Tools > Polymer Crystal: a repeat unit in
fractional coordinates becomes a crystal with whole chains, or one chain with H
on both ends. Input: a ready-made file (`data/client/polymers/*.txt`; a new file
there appears in the list), typed text, a text file or CIF, or (empty text) the
structure in the window with its cell. Text: `cell a b c alpha beta gamma` (Å,
degrees), `spacegroup NAME` or one `symmetry x,y,z` line per operation (all of
them; needed for non-standard settings such as Pnam), then `ELEMENT x y z`
(`1/4` is read), `#` comments. Script (`ECCE_BUILDER_SCRIPT`):
`polymer choose NAME`, `polymer file PATH`, `polymer text LINE;LINE;...`,
`polymer crystal NA NB NC`, `polymer oligomer N`, `polymer info` (prints the
report as `POLYMER: ...`: number and direction of the endless chains, bonds
through the cell faces, density, shortest H bond, warnings). A bond through the
outer cell face is counted, not drawn: a Fragment has no bonds to images. The
oligomer is cut at a bond that opens the chain, never in a ring, at a C-C bond if
there is one. **From torsions**: draw one repeat unit (no cell), select the
two end H (or leave exactly two Nubs), then `polymer torsions T1 T2 ... [density=D]
[units=N] [chains=1|2|anti]`, e.g. `select 7 8`, `polymer torsions 180 density=1.0
chains=2`. One torsion (degrees) per backbone bond outside a ring, the bond to the
next unit last, from the end atom with the lower number; a shorter list is
repeated, a k times longer one makes k units the repeating one. Values not given
stay as they are in the panel; `units=0` finds the number of units along c (up to
15). Closure changes torsions by at most 5 and angles by at most 3 degrees (three
times that when `units` is given), the least change first; the report gives the
helix (units/turns), c, the rise, the largest changes and the cell. The bond to the
next unit gets a standard length, sp3 C at the ends at least 112.5 degrees (CF2
116). Setting angles and shifts come from a contact and H-bond search, not from
an energy method: optimize before using energies. With a cell in the window the
last drawn unit is used again. The report lists each kind of H bond with its angle
and the cell it leads to. Code: `src/tdat/chemistry/PolymerChain.C`,
`src/tdat/chemistry/PolymerCrystal.C` (no wx), `src/viz/sgcommands/PolymerCmd.C`,
`src/apps/builder/PolymerPanel.C`. Tests: `polymer_crystal`, `polymer_chain`,
`apps_polymer_panel`.

Builder opens (File > Open, Add Structure from File, `importfile PATH`, `ecce FILE`) **SDF/MOL (V2000), MOL2 and PDBQT** natively (`DockReader::readSdf/readMol2/readPdbqt`, first record only; bond orders from the file, MOL2 `ar` and SDF order 4 are aromatic = 1.5; PDBQT bonds are perceived; MOL2/PDBQT partial charges are kept) and, when `obabel` is found (`$ECCE_OBABEL`, then `PATH`), every other format `obabel -L formats read` lists (`.cml`, `.smi`, ...) and V3000 molfiles, by running `obabel -osdf -l 1` as a subprocess (nothing linked, GPL). 0D input (SMILES) is rerun with `--gen3d`. The file dialog has an extra "Other formats (Open Babel)" entry only with obabel. Without obabel a V3000 file fails with an error naming Open Babel. One shared code path: `DockFragmentIO` (tdat), used by `FragUtil::load` (Add Structure) and `StructFileCalculation` (Open). `tests/dock/structure_formats.py`: ctest `structure_formats_native|oracle|bridge` (the last two skip, 77, without obabel). Dumper: `dockread_dump FILE TYPE`.
Builder File > Export Structure... writes `.gro` or `.pdb` with residues and the cell (`.xyz` without); Builder script `savegro PATH` / `savepdb PATH` (prints `BUILDER: savegro: done`). Atoms without a residue are written as HOH (water, OW/HW1/HW2) or as a residue named by the element (a lone ion). Test: ctest `fragreaders`.
GROMACS Prepare, source **Box of molecules** (#543): one or two kinds (`BoxKIND1`, `BoxKIND2`: `lj`,
`water`, `salt`, `mol`, `none`) packed at random in a cube at launch (#1548: `gmx_box.pack()`, molecules
whole at random orientations, atoms of two molecules at least the sum of their radii apart, 0.4 σ for
`lj`, 0.075 nm otherwise; seed fixed, so the same keys give the same box). The recipe carries the
coordinates (`PLACED=`, `GRO=0`) and the job runs no `gmx insert-molecules`; above 100 000 atoms, and for
recipes written before 9.8, the job still packs with it (`MOL=` lines). `BoxAMOUNT` `numbers` (`BoxN1`, `BoxN2`) or `fraction` (`BoxN1` in all, `BoxX2` of the second);
`BoxSIZEBY` `density` (`BoxRHO`, g/cm³) or `edge` (`BoxEDGE`, nm); `BoxATOM1` = name, σ (nm), ε (kJ/mol),
mass. Keys and checks: `scripts/parsers/gmx_box.py FILE` (KEY=value lines without `Box`) prints the box or
what is wrong. If the molecules do not all fit, the box keeps what fits (a kind stops at its first molecule
with no room), the recipe gets `WARN=` and real counts, and Launch shows it as `ECCE-LAUNCH-WARNING` (the
user decides; headless: `LAUNCHJOB_WARNING`). Run
Optimize next. Tests: `gromacs_box_of_molecules`, `gromacs_box_pack`, `gromacs_box_pack_grompp`.
Crystals: `BoxKIND1=ice` (ice Ih, disordered protons, no net dipole, 0.92 g/cm³) or `crystal` (NaCl, or KCl with the
positive ion `K`), size `BoxCELLS` = "a b c" unit cells; then `BoxKIND2`, the amounts and the density don't count. `BoxGAP`
(nm, default 1.0) is the water on every side of the salt crystal, from `gmx solvate`; 0 = none. Waters it places between the ions are taken out again (the output gives the number). For any kind `BoxVACUUM` (nm) lengthens
the box along z: a slab. Use constant volume, no dispersion correction, and a vacuum of at least twice the slab's thickness; not `ewald-geometry = 3dc`, at which grompp warns without walls
(ECCE does not set these; the check of the later runs, `slab_checks` in `gmx_check.py`, warns where one is missing; it knows the slab by the line `; ECCE-SLAB thickness T vacuum V` in the topology, and in older ones by a gap of 2 nm or more). The box with its vacuum: 999 nm at most. Water model `tip4pice` (TIP4P/Ice) exists for this source only; ECCE writes its topology.
Coordinates: `scripts/parsers/gmx_crystal.py`. Test: `gromacs_crystals` (no GROMACS).

GROMACS Prepare, capped chain ends (#1508): nothing to set. ACE at the start and NME/NAC/CT3/NMA or NH2 at the
end of a chain are found by residue name and left uncharged (`pdb2gmx -ter`, answer "None"); residue and atom names
are changed to the force field's. `gromacs.gmxlog` has a line `ECCE-PREPARE capped end ACE 1 chain A` for each cap.
Free ends keep the charged default; GROMOS has no methylamide.

GROMACS Prepare, atom names at free chain ends (#1509): nothing to set. O1/O2, OT1/OT2, OT, OC1/OC2 and O'/O'' of a
chain's last residue become O/OXT; with `IGNH=0` also HT1-3 and HN1-3 of the first residue become H1-3. Only standard
protein residues, never a ligand. `gromacs.gmxlog` has `ECCE-PREPARE chain end LYS 8 chain A: O1 -> O, O2 -> OXT`.
With `IGNH=0` a terminal HXT or HO still stops pdb2gmx: remove it. Test: `gromacs_free_ends`.

GROMACS Prepare, what it settles in the file: nothing to set. Look for `ECCE-PREPARE WARNING:` in `gromacs.gmxlog` and tell the
user; Verify shows the same text before the run. Where residues are missing (C-N over 0.25 nm) the chain is ended with free,
charged ends instead of the bond pdb2gmx would make; building the loop or capping the ends is up to the user. A chain cut by the
wall of its cell (CRYST1) is put together, with a ligand bonded to it. Strands of DNA and RNA are treated the same way
(O3' to P; the phosphate after a gap is left out) and get 5' and 3' ends with CHARMM too (`-ter` is answered); OPLS-AA and GROMOS
have no nucleotides. A CYS or LYS bonded to a ligand gets its usual state and a warning. HIS, ASP, GLU, LYS and
CYS keep the state the file's hydrogens give them, also with `IGNH=1` (`ECCE-PREPARE HIS 6 chain A: protonated ...`). Test: `gromacs_protein_file`.
One alternate location is used per residue (`ECCE-PREPARE alternate locations: A is used ...`). Warnings also for several models
(only the first is used), a disulfide between chains with `MERGE=0`, and a Cys or His within 0.30 nm of a metal ion.
`residues=` in the `ECCE-PREPARE system` line counts all chains but the waters.

GROMACS Prepare, crystal waters: nothing to set, never strip them. A file with too little water to fill its box gets the box of
the recipe, filled round its waters; ions replace added water only. `gromacs.gmxlog` has `Water molecules: 53 kept from the file,
9812 added.` A full box keeps its cell (`The structure is solvated already: N water molecules, density D g/mL in its cell.`).
In 9.6.0 to 9.7.1 any water in the file meant no solvent: a Prepare from a crystal structure that completed there may have an
almost empty box; check `waters=` in its `ECCE-PREPARE system` line. Test: `gromacs_crystal_water`.

GROMACS Prepare, Mineral source, **Mineral from: the Builder** (#1140): the Builder's whole structure (mineral, water, ions; e.g. a Layer Builder stack) is typed as it is by `minff_topology.py system STRUCTURE.gro -o DIR [--variant|--mineral|--angle-k|--water|--ion-set]` (MIN, then ion molecules, SOL last; summary in `minff.json`: `waters`, `ions`, `total_charge`). Editor hook `set mstruct builder|cell` (then `set mbuild 1`); `summary` shows `mstruct=`. The job adds no water layer and runs genion only for a non-zero total charge. Test: ctest `minff_prepare` (case "system-na", "system-charged").

Mineral topologies need no numpy and no atomipy: `scripts/ecce_minerals.py` assigns types, charges, bonds and angles with Python's standard library (only a `.cif` needs gemmi; `ECCE_ATOMIPY_PYTHON` is gone, `ECCE_MINFF_DIR` stays). `min.itp` from `minff_topology.py build` of ECCE 9.7.1 or older is wrong if its atom 1 is bonded to nothing (an interlayer K, Na, Cs or Ca listed first): every angle, and the O-H bonds, are one atom off. Sign with MINFF: the comment of an angle names the ion as the middle atom (`Ob-K-Op`); with ClayFF: a line of `[ bonds ]` joins two atoms that are not an O and an H, or there are fewer lines than H atoms. Build it again; types and charges were right.

Clean assigns bond orders from element and neighbour count. When an atom is
still short of valence it tries one lone pair from a bonded N, O or S, and keeps
that only if fewer atoms stay open: CO and isocyanides R-N#C get a triple bond
(note: `uses a lone pair, C1-/O2+`); a radical such as CH3 stays flagged. Ions
(CN-, NO+) are unchanged, the graph carries no charge (#1292).

## Opt+Freq: results of the optimised structure while the frequencies run (#602)

For ORCA, ECCE-QM, NWChem and Gaussian 16 an Opt+Freq calculation delivers the
optimised structure's orbitals, charges and energies when the frequency stage
starts, not at the end of the job (Gaussian: not `MO` and `ORBENG`, read from `fort.7` at the end). A script
that reads results of a Running calculation can therefore read `MO`, `TE` and
charges before `FREQ`; the stored results at the end are unchanged. A parse
descriptor entry opts in with `Release=<regex>`. Help: "Opt+Freq: what appears
when". In the Viewer the first orbitals of a running calculation make it show
the last geometry step, once per run.

## Rigid scans (#818)

A scan constraint on an **Energy** run is a rigid scan: one energy per
structure, the coordinate stepped, the far side of it moved as a rigid body,
nothing relaxed. A code opts in with `<ScanRuntypes>Energy</ScanRuntypes>` in
its `.edml` (ECCE-QM, ORCA and Gaussian 16 do). ORCA and Gaussian 16 get one job per
structure (`$new_job`, `--Link1--`), each reading the orbitals of the one before; their
outputs are read by `orca.rigidscan` and `gaussian-16.rigidscan`. The results use the same keys (SCANCOORD,
SCANENERGY, SCANGEOM) and the panel opens as `ECCE_OPEN_PANEL=Rigid Scan`;
the `scan*` script commands act on either. Engine input: a `scan` block with
`runtype energy`. Test: `tests/qm/rigid_scan_test.py`.

## Compare relaxed scans in the Builder

Open **Relaxed Scan** (`ECCE_OPEN_PANEL=Relaxed Scan`) and use
`ECCE_BUILDER_SCRIPT` commands:

- `scancompare URL_OR_PATH...` replaces the comparison selection with stored
  calculations anywhere in the project hierarchy, including data-server URLs.
  Sibling short names remain accepted. `scancompare none` clears it;
  bare `scancompare` lists sibling names as a convenience. The GUI's
  **Compare...** calculation browser adds one calculation at a time.
- `scanzero lowest|largest|first` chooses each curve's reference energy.
  Default `lowest`; `largest` is the energy at the largest sampled coordinate,
  not an extrapolation. `first` means stored first point, even after joining.
- `scanxaxis coordinate|step` chooses the plot's x axis: the scanned coordinate
  (default) or the step number, which is the table row. Selection, table and
  playback are in step order either way.
- `scanjoin on|off` merges matching first-point geometries (same atom order
  and elements, pair distances within 1e-4 Å), first coordinates (1e-5) and
  first energies (1e-6 hartree). Missing structures or unmatched starts stay
  separate. One common start is kept; other overlaps are retained. Verify the
  method, state, basis and scanned atoms before joining.
- `scanlayout overlay|multiples` chooses overlaid curves or a vertical panel
  per resulting curve with separate y scales and a common x range.
- A dihedral that passes 180 degrees is shown from -180 to 180 in the order of
  the angle: plot, table and CSV (`point` stays the scan step). `scanxaxis step`
  gives the calculated order and the angles as stored.
- `scancsv PATH [kcal|hartree]` exports every resulting curve as a labelled CSV block
  (source URLs, absolute hartree and relative kJ/mol, or the unit named).
- `scanpng PATH [WIDTH HEIGHT]` exports the combined layout on white. Minimum
  width 200 and height 160 per resulting panel; for multiples use e.g.
  `scanpng curves.png 1000 1200`. Morse-fit samples appear in PNG only.

In the panel these controls, the energy unit, Fit Morse, Counterpoise single
points and Export are under **Options ▸** (closed by default, remembered; the
IRC Path panel folds Energy unit and Export the same way, #1232). The commands
above work whether it is open or closed. For any panel with this fold (`PANEL` =
`Relaxed Scan`, `IRC Path` or `Diffraction`):

- `paneoptions open|close|state PANEL` opens, closes or only reports; it prints
  `open=0|1` and the value of each control inside. Open and close are remembered.
- `paneoptions layout W H PANEL` lays the panel out at that size and prints the
  controls shown and `cut=[...]`, those cut off. Test:
  `tests/apps/scan_options_fold_test.py`.

`scanmorse on|off [window]` still fits only the active scan. Structure clicks,
table and playback refer to the active calculation. Test:
`tests/apps/scan_compare_test.py`, with isolated stored fixtures copied from
an existing scan example. Put `background 1 1 1` before screenshots.

### Charges: one entry, a choice of method (#1554)

The Properties list (list + detail layout) has one row **Orbitals/Charges**
for every atomic charge set; the panels keep their names (`Mulliken Charges`,
`Löwdin Charges`, `CHELPG / ESP-Fitted Charges`, `Natural (NPA) Charges,
computed by ECCE`, `Partial Charges`, ...) and are the methods of a
**Method** choice at the top of the panel. Panels sharing a row carry
`<entry>Charges</entry>` in PropertyPanelDescriptor.xml. Builder script:
`list Charges` opens the method shown last (else the first the calculation
has); `list <panel name>` still opens that method; `method` prints
`BUILDER: method SHOWN|CHOICE|...` for the shown panel and `method <panel
name>` chooses one. Bond orders and spin moments moved to the group
**Population analysis**.

### Bond orders (#576)

Properties > Population analysis > Bond Orders is the property `BONDORDER`: one row per
atom pair (`C1-O2`, atoms from 1), columns "Distance (Å)" (three decimals) and
"Order" (Mayer bond order, two decimals; the stored property keeps four), pairs
above 0.1, final geometry. The table is read-only. ECCE-QM and ECCE-SE (`begin bond_orders mayer` in
their output; ECCE-SE's from the GFN2-xTB density, as xTB's `wbo`) and ORCA always print them; Gaussian 16 when "Do Mayer BO" is
ticked in Theory Details. Calculations stored earlier get it when their output
is parsed again. The box "Show on the bonds in the Viewer" (off when the panel
opens) writes each order on its bond with two decimals; a number that would
cover an atom or another number is left out until the view is turned or zoomed,
and none is drawn on a structure whose distances are not those of the table.
Builder script: `viewer Bond Orders` ticks and unticks the box, `bondnumbers`
prints what the last redraw wrote (`1-2 1.46 at X,Y`, pixels from the lower left).
`gridstate Bond Orders` (any panel name) prints the panel's first table as
drawn: `gridcol N width= need= label=`, `gridrow N a|b|c` and
`gridlook editable= editor= selected= cursorbox=`.

### Which scan/IRC point a panel's data belongs to (#1231)

Circular dichroism (chiral molecules): `EXCIROTLEN` and `EXCIROTVEL` hold the
rotatory strengths of the excited states in the length and the velocity form
(10^-40 cgs, one per state, from ORCA and Gaussian 16 TD-DFT; nothing to
request). `VIBROT` holds those of the normal modes (10^-44 cgs), from a
Gaussian 16 frequency run with the "VCD (circular dichroism)" run-type option
(`ES.Runtype.Vibration.ComputeVCD`, `Freq=VCD`). The UV/Vis panel draws ECD
below the absorption and has a Compare list; the vibrational panel draws VCD.
Builder script: `uvvis form velocity|length`, `uvvis compare NAME|none`, `uvvis state`; a
compared calculation without the chosen form is left out of the ECD spectrum, with a note.
Two mirror-image molecules give opposite curves.

Optical rotation (#878): `OPTROT` holds the specific rotation [alpha] in
deg*mL/(dm*g), a table with one row per wavelength (`589.3nm`, or `static`),
from Gaussian 16 `Polar=OptRot`. Ask for it with
`ES.Runtype.Polar.OptRot=1` in a Polarizability run with
`ES.Runtype.Polar.Method="Analytic Polariz. + Hyperpol."` (RHF, UHF, R/UDFT,
R/UMP2): the input gets `Polar(OptRot) CPHF=RdFreq` and a `589.3nm` section
after the geometry (before the SCRF=Read section). With a numerical method the
option is forced off. The "Optical Rotation" panel (Electric properties) shows
the wavelength as its first column.
Psi4 (pack): theory `RCC2` (category `CC`), run type `Property`, with
`ES.Runtype.Polar.OptRot=1` (the default there),
`ES.Runtype.Polar.OptRotWavelengths="589.3 355"` (nm, spaces or commas) and
`ES.Runtype.Polar.OptRotGauge` = `Length and modified velocity` (default),
`Length` or `Modified velocity`; the input gets `gauge both|length|velocity`,
`omega [589.3, 355, nm]` and `properties('cc2', properties=['rotation'])`.
NWChem: run type `Property`, RHF or RDFT, `ES.Runtype.Polar.OptRot=1`,
`ES.Runtype.Polar.OptRotWavelength=589.3` (nm, one per run) and
`ES.Runtype.Polar.OptRotGauge` = `Length (GIAO)` (default), `Length` or
`Modified velocity`; the property block gets `response 1 <omega in au>` and
`orbeta` (+ `giao`) or `velocity`, and [alpha] = 1.343e-4 beta nu^2 / M is
computed from NWChem's beta (stdout). The columns name the gauge:
`[alpha](length)`, `[alpha](length,GIAO)`, `[alpha](MVG)` (modified velocity
gauge); length without GIAOs depends on the origin.

Vibration-rotation constants (#1530): `VIBALPHA` holds the alpha matrix of a
Gaussian 16 anharmonic frequency run, one row per normal mode (Q1, Q2, ...),
one column per rotational axis, in cm-1; the "Vibration-Rotation Constants"
panel (Vibrational spectra) shows it. `ES.Runtype.Vibration.VibRot`
(`Freq=VibRot`, with Anharmonic) asks for the full analysis.

NWChem Car-Parrinello forces (#1530): `TGRADCPVEC` holds the forces of every
step; no panel lists it. The forces of the last step are also stored as
`EGRADVEC`, so the Energy Gradient panel shows them.

On a relaxed scan or an IRC, a panel with the data of one structure (charges,
moments, Energies, ⟨S²⟩, vibrations, thermochemistry, UV/Vis, NMR/EPR, density
of states) starts with a line such as `Point 5 of 5 (last point); not stored
for the other points. Selected: point 2 of 5.` Energies adds the selected
point's total energy. ORCA IRC data is the transition state's; other codes
leave that of the end computed last (no number when both ends have the same
energy). Orbital panels follow the selection where orbitals are stored per
point. A hollow diamond on the curve marks the point of the one-point data.
Builder script: `pointnotes` logs `pointnote <panel> = <line>` for each open
panel and `pathmarks selected=<i> properties=<i>` (0-based plot points, -1
none). Never pair such a panel's value with another point's energy or
structure. Test: `tests/apps/path_point_notes_test.py`.

### Playback Repeat (#1229)

The Relaxed Scan, IRC Path and Geometry Trace panels have **Repeat: off /
from the start / back and forth** next to the play buttons: what **Play**
does at the last point. Back and forth is the default for scans and IRC
paths, from the start for the Geometry Trace. Builder script:
`scanplayopt repeat off|start|backforth` and `ircplayopt repeat ...`
(`loop on|off` still works: on = backforth); `... order <ticks>` logs the
points that many ticks of play show, and the reply carries `repeat=<word>`.
`gtrepeat [off|start|backforth]` sets the Geometry Trace choice and logs
`GTSTRESS: repeat=<word> frames=<n> order: ...` (two passes). Test:
`tests/apps/irc_panel_test.py`.

Playback drawing (#570): while any playback control (Geometry Trace,
Trajectory, scan, IRC, vibrations) plays and the system has more than 1000
atoms, ChemDisplay draws spheres and cylinders as batches with fewer facets
and Gouraud lighting; `PlaybackControl` reports each tick through
`playbackmotion::report` (`wxgui/PlaybackMotion.H`), the viewers redraw in full
0.5 s after the last one, and picture export holds `ChemDisplay::FullQuality`.
Builder scene: `gtplay <ms> [delay]`, `gtmark <name>` (a marker in the
`ECCE_FRAME_TIMING` file). Test: `tests/apps/traj_playback_timing_test.py`
(playing frame at most half the time of one at rest).

Turning by hand (#420): the same drawing is used while the mouse, the wheel or
a pinch moves the view of a system with more than 1000 atoms. Above 5000 atoms,
atoms under 4 pixels in radius are dots and bonds under 2 pixels are lines.
Nothing is left out. The full drawing comes back 0.4 s after the last movement,
once the button is up. Scene command: `handturn <name> <frames>` (writes what
was sent to GL). Test: `tests/apps/builder_turn_large_test.py`.

New step and New join take over the source's method (#1499): theory,
`ES.Theory.*` settings and basis set, same code only, not force fields; not
`TDDFT`, `EPR` or guess keys, and no charge options (NBO, ESP, ...) for a
search, scan or IRC. `workflowstep ... nomethod` leaves it out; `workflowinfo`
prints it as `method=B3LYP,_6-31G*,...`. A join is ready when reactant and
product are Complete; its guess needs only a structure and is not launched by
Launch Ready Steps. Test: `workflow_test.py --method-only`.
Add from SMILES into an empty Builder turns the camera, not the atoms, to the
face of a flat molecule (`faceFlatStructure`; test `apps_builder_smiles`).
A step made by hand that was never saved in the Calculation Editor (state
Created, the code's first run type, usually Energy) is launched like any other;
the question before the launch names it with its run type and can leave it out,
auto-run names it in its message. Recipe steps and joins are not named. The hook
`workflowstate` prints `untouched=RUNTYPE` for such a step.
The numbers of measured distances and angles stay inside the view when their
place is just outside it; `measurelabels` also prints the size of the view and
each measure's atom numbers and value. `manipulator sphere|wheel` puts the
rotation sphere or bond wheel on the selected atoms.
Displace... (`vibdisplace`) makes a GeoVib run where the code has one.
Off a transition state (`SearchFor` Transition State) along its only imaginary
mode, or along all of them, the new run has `SearchFor` Minimum.

IRC Path, several steps joined (#1147; halves of one IRC in either order, #1499): `ircadd <calculation> [gap]` does
"Add next step..." (a name beside the open one, a path or a URL; `gap`
accepts a step whose end meets neither end of the path) and logs
`ircadd ok|failed steps=<n> marks=<point:name; ...>: <message>`.
`ircpath` logs `steps=` and `marks=` as well. `ircpng <file> [W H]` writes
the plot as a picture (`ircpng ok|failed`). `ircremove` is "Remove last step"
(logs `ircremove ok|failed steps=<n> marks=...`). Test: `tests/apps/irc_join_test.py`.

### The frames of a running GROMACS, LAMMPS or ECCE-MD job (#752)

While the job runs, its script adds new frames to `ecce-live-traj.txt` in the
run directory (every K-th of the planned run, about 100 frames and 20 MB at
most; 10 MB for LAMMPS and ECCE-MD), and GEOMTRACE, LATTICEVEC and FRAMETIME grow in the calculation about once
a minute. At the end `ecce-parse-traj.txt` replaces them. Read a trajectory for
analysis only after the job has ended. A terminated job keeps the frames it had
sent; a rerun starts empty. `ECCE_LIVE_SECONDS` in the job's environment is the
interval at which the LAMMPS and ECCE-MD job scripts look for new frames
(default 30). Beads (BEADTRACE) come the same way. Tests:
`tests/parsers/live_frames_md_test.py`, `tests/launch/live_store_test.py`.

### The box of an MD run in Geometry Trace (#1181)

A run whose structure has no cell but whose results have LATTICEVEC (GROMACS,
LAMMPS and ECCE-MD store one per frame) shows that box, frame by frame, with
the unit cell's lines, from (0,0,0). The structure gets no lattice: nothing is
replicated, folded, wrapped or saved. **Show Lattice** in the Periodic Builder
(`pbc showlattice on|off`) hides it. Viewer scene: `gtinview` logs
`GTSTRESS: framebox shown=0|1 <low corner> to <high corner>` when there is one.
Tests: `tests/md/box_test.py`, `tests/viz/frame_box_test.C`.

Wrapped by default (#1562): the Geometry Trace draws the atoms of a periodic
MD run (ECCE-MD, GROMACS, LAMMPS) inside the cell, a molecule whole by its
centre; the stored frames stay unwrapped, as MSD and diffusion need them. The
toolbar's **Show unwrapped** draws the stored positions. Builder scene:
`gtunwrapped on|off`; `gtinview` logs `GTSTRESS: outsidecell=<atoms outside the
cell or box>`. Test: `tests/apps/md_trace_wrapped_test.py`.

## Checking the Basis Set Tool

There is no separate window any more (#1145): `start Basistool URL`, the
calculation's Basis Set button and the editor's basis button open the
Calculation Editor at its basis panel (the start message carries
`actiontopic=basis`), and the Organizer's Tools menu has no Basis Set Tool
item. An editor in a window (Windowed layout, or opened in a window) has no
Set-up tab: the button opens the same panel in a frame "Basis Set: <calculation>"
that belongs to that editor (one per editor, size remembered); `setup basis`
then answers `area=basis frame=shown title=... ` and takes `filter`, `pick`,
`all`, `clear` and `about`.
`setup basis plot EL SET [; SET2] [; s|p|d|f] [; R] [; together]` (#1199; button **Plot
functions...**) opens the radial functions of element EL (any symbol) in one or two library
sets (`current` = the calculation's own) and answers `plot=` with the shells of each set and
what the larger one adds (polarisation, diffuse). Default r²R(r)², every shell normalised to
1; `R` plots R(r), a letter shows one kind of shell, `together` draws both sets in one plot.
No run is needed. Core without a window: `include/dsm/BasisRadial.H` (ctest `gbsradial`).

`tests/apps/basis_tool_size_test.py` (ctest `apps_basis_tool_size`) checks
content sizing, selection-row growth and saved geometry on a private
1366×768 display. `--png DIR` saves a screenshot. Use the installed-tree
`ECCE_TEST_HOME` and `ECCE_TEST_WRAPPERS` variables as for the app suite.
The isolated `ECCE_TEST_BASISTOOL=<file>` hook reads appended commands:
`info` reports frame, grid and periodic-table geometry; `resize x y w h`
sets frame geometry; `rows N` replaces the test grid's rows without changing
the calculation; `changed` prints `BASISTOOL: changed=0|1`, whether the
tool holds an unsaved change; `close` closes normally and saves the window settings.

## Fragment definitions and ORCA counterpoise export

Builder script (`ECCE_BUILDER_SCRIPT`) commands:

| Hook | Meaning |
|---|---|
| `fragments` | Print per-fragment atoms, charge and multiplicity; initialise connected-molecule defaults when unassigned |
| `fragments auto` | Reset to connected molecules, numbered from 1 by first atom; neutral defaults, multiplicity from electron parity |
| `fragment N atoms LIST` | Move listed 1-based atoms into fragment N; spaces, commas and ranges such as `1-3` accepted |
| `fragment N charge Q mult M` | Set one fragment's state (negative M: unpaired electrons spin down, for the starting guess below); the output ends in `invalid: Fragment charges sum to ...` until the charges add up to the structure's |
| `counterpoise orca FOLDER [MULT [ROUTE...]]` | Write `complex.inp` and `fragment-N.inp`, partner atoms as ORCA `Symbol:` ghosts; default route `HF def2-SVP` |

MULT is the complex multiplicity (default calculation multiplicity, else
electron parity). The monomer inputs use each fragment's state. Use an empty
destination. The exporter validates charge sums and electron/multiplicity
consistency. Automatic neutral states on a charged structure are pending:
for total-charge +1 Na⁺···H₂O, explicitly set the Na fragment to `charge 1
mult 1`. An ion pair takes one command per ion (`fragment 1 charge 1 mult 1`,
`fragment 2 charge -1 mult 1`): the charge sum is checked where the fragments are
used (export, counterpoise runs, `scan cpsingle`) and when they are stored on a
finished calculation, not after each command. A rejected command leaves the
existing state intact.
`save` persists fragment assignments/states in the MVM structure; XYZ loses
them. On a finished calculation (a relaxed scan, before `scan cpsingle`) `save`
stores the definitions only, in `ecce:fragmentDefinitions` of the calculation:
state, structure file and results are not touched, and any other save is still
refused (#1108). These fragment/export hooks only write inputs. The Counterpoise Energy
option and Relaxed Scan action below run calculations and collect energies. See [Scripting help](../help/src/scripting-and-ai.md#fragments-and-orca-counterpoise-inputs).

## Starting guess from fragments (ORCA, Gaussian 16; #252)

SetupParams key `ES.Theory.SCF.FragmentGuess: 1`, theory UHF or UDFT, structure
with two or more fragments. Builder script, for a copper(II) dimer:
`fragment 1 charge -1 mult 2`, `fragment 2 charge -1 mult -2`, `save`
(-2: one unpaired electron, spin down). The calculation's own charge and
multiplicity are the state asked for and should be the sums over the fragments
(here -2 and 1); a mismatch only gives a note in Verify.
ORCA gets the high-spin multiplicity on the `* xyz` line with `FlipSpin` (atoms
of the spin-down fragments) and `FinalMs`; Gaussian 16 gets `Guess=(Fragment=N)`,
`NoSymm`, `(Fragment=n)` tags and signed fragment states. Left out with a
warning: counterpoise, orbitals read from another calculation, QST, ORCA NEB-TS
and IRC, and in Gaussian 16 an atom in no fragment.

By hand, fragments are made in the Builder's panel **Tools > Fragments**.
`ECCE_BUILDER_SCRIPT` works its controls: `fragmentpanel show|hide`, `new` (a
fragment of the selected atoms, after `select 1 3 4`), `charge N Q`, `mult N M`
(M positive), `down N 0|1`, `atoms N` (selects them), `remove N`. The change
comes after the command, so `wait 500` before `fragmentpanel state`, which
prints one line: `BUILDER: fragmentpanel shown=1 new=0 editable=1 [1: 4 atoms
charge -1 mult 2 down=1] cut=0 text=...` (`down=`: the tick can be used, `mult`
negative: it is set; `cut=`: pixels missing in width; `text=`: what does not add
up). A greyed control or a value not offered gives `FAIL`. Both this and
`fragment N ...` are undone with `undo`, except in a finished calculation, where
the panel is read-only and `fragment` changes the definitions only.

The tick in Theory Details shows when the environment
variable `ECCE_FRAGMENTS` is 2 or more; the Calculation Editor sets it.

Check the result: `SPINMOM` (Mulliken spin per atom, up minus down; panel
**Mulliken Spin Moments**) has opposite signs on the two ions, and `S2`
(panel **⟨S²⟩**; Gaussian: before annihilation) is near 1 for one electron on each, not
0 (closed shell). ORCA and Gaussian 16 store both for every unrestricted run
that prints them; calculations finished before this have `SPINMOM` only after
an import of their output.

## Properties list click diagnostics (#965)

`ECCE_DEBUG_PANELS=1` makes the Properties list print, on each mouse-down,
`[PANELS] list click y=.. hit=<row> rowh=.. scrollpos=.. viewstart_y=..` on
stderr (event y, the row HitTest gives, row height, vertical scroll). One
real click that selects the wrong row gives the numbers to compare.

## Close diagnostics (#1291)

Every quit decision appends one timestamped line to `~/.ECCE/close.log`
(`$ECCE_REALUSERHOME/.ECCE`; always on until the cause of #1291 is known;
not printed on the terminal): `route=host` (the window's close, with `can_veto=`, `shutdown=`,
`handler=`) and `route=finishQuit` (`deferred-tool-closing`, `quit-via-retry-timer`: a tool tab's close was under way) and
`route=confirmAndQuit` (every quit route: File > Quit, Ctrl-Q,
`menu exit`, the close handler; `quit_confirmed=`, `asking=`), each with
`tab="<tab in front>"` and `outcome=` (`asked-and-accepted`, `refused`,
`vetoed`, `quit-without-asking(...)`). A close that quits without the
question shows which condition skipped it.

## Isolated GUI tests

Builder hook `key text cut|copy|paste|undo|selectall` fills an editable
single-line field with `abc`, focuses it, selects its text, and sends the
frame's shortcut command. It prefers the focused field, then the first
visible enabled field; if none exists, it opens the Symmetry panel and
uses its first text field. `key viewer selectall` focuses the 3-D view instead.
See [Scripting help](../help/src/scripting-and-ai.md#builder-shortcut-checks).

Run GUI checks through `tests/` with an isolated HOME and test data.
The `apps_*` tests drive the install in `ECCE_TEST_HOME` (default
`/opt/ecce`), not the build tree. Each prints `install under test: <path>,
built from <commit>`, and SKIPs (77) with both commits named when the
install's `data/client/config/BuildId` (written at every build, installed
beside `Version`) is not this tree's `git rev-parse HEAD`; install this tree
first (`ctesti` on an offload host does) or set `ECCE_TEST_ANY_BUILD=1`
(#1317).
Ports come from `isolate.freePort()`, which reserves each one for the
test process with a lock file in `~/.cache/ecce-test-ports` (#1316), so
parallel `ctest -j` tests never share one.
The shared Xvfb harness chooses a free display from `:90` through `:999`,
checking both sockets and lock files; `ECCE_TEST_XDISPLAYS=a-b` restricts
that range. Explicit `--display` numbers and ranges must start at `:10`
or higher. Keep the tests' existing `:0` safety guards.
Run the display-allocation regression with
`nice python3 tests/apps/xdisplay_test.py`; no ECCE install is
needed, and the live-server check skips when Xvfb is unavailable.

The `create` driver of `tests/launch` (`launchjob create ...`, `Session.create(..., extra=())`)
stores the Calculation Editor's setup when given `code=<JCode>`,
`theory=<category>:<name>` and `runtype=<name>` (for example
`theory=SE:GFN2-xTB runtype=Geometry`), with detail values from
`gui=<settings file>`. Without a stored theory `ecce-series` and
`ecce-ensemble pick --create` refuse the calculation as a template.
`tests/launch/series_setup_test.py` is the example.

## What ECCE is

ECCE (Extensible Computational Chemistry Environment) is a desktop
application for setting up, running and analysing computational chemistry
calculations. It builds the input for a code, submits the job to the
computer it runs on, follows it, parses the output, and stores everything
with the calculation. It does not contain most of the codes: ORCA, Gaussian,
NWChem, Quantum ESPRESSO and the others are installed on the machine where
they run. ECCE-QM, a small Hartree-Fock and DFT program, is built in.

Your user works in ECCE's windows. You work on the same stored data and
through the command-line tools in "Commands". You cannot click in the windows.

### The programs

| Program | What it is | How it starts |
|---|---|---|
| Organizer | The main window: the tree of projects and calculations, the project table, the Run Mgmt menu (launch, terminate, reconnect, re-parse) and the Tools menu. | `ecce` (it opens the Organizer directly) |
| Builder | Builds and edits a structure; the Viewer panels show results (orbitals, spectra, trajectories, properties). | From a calculation in the Organizer |
| Calculation Editor | Sets up the calculation: theory, basis set, run type, details; writes and checks the input. | From a calculation in the Organizer |
| Launcher | Chooses machine, queue, cores, wall time and allocation profile, and submits. Its Machine settings row shows Local Submission or Remote Submission for the current calculation and machine. | Opened from the Organizer for several calculations; for one calculation the Organizer's Launch button (hook `launchbutton URL`) opens its editor tab with the Launch panel (same as the editor's Launch... button), the Launcher tab only without tabs or without a set-up area |
| Register Machines | Registers compute machines: codes, job script, queues. | **Tools > Register Machines...**, or `ecce -machine` |
| Machine Browser | Runs a few status queries on a registered machine over ECCE's login, and shows whether a login has worked: the check mark means it did, the text area says `Login worked` with the date, `Settings saved, not tested yet` or `Last login failed` with the reason (kept in `~/.ECCE/logins/`, never a password). This computer (`localhost`, or the machine's own host name) says `This computer: no login needed`, its queries run directly, and **Setup Remote Access...** is grey. | From the Organizer or Launcher |

A calculation with no code (a structure holder for docking, an import: empty `ecce:application`) shows the same overview as any calculation, with the Builder button, and no longer the raw Namespace/Name/Value property table. That table (still shown for other resources) hides server properties that have no namespace.

One program is the default (#1067): unless `ECCE_ONE_PROCESS=0` is in the
environment of `ecce` (the old route, every window its own program), the Builder, the Calculation Editor, the
Basis Set Tool, the MD editors, the Periodic Table, the Machine Browser and
Register Machines open as windows of the Organizer's process instead (the
Periodic Table as a tab when the layout gives it one, `pertable` in the
window layout rows, #1213; the Machine Browser and Register Machines as
plain windows, not tabs); job programs and the other
tools stay separate. Off by default. Quitting the Organizer (or the
session's `ecce_quit`) then closes those windows first (with `ECCE_ONE_PROCESS=0` the Organizer's Quit also ends the separate tools on Windows and macOS, where Quit ends the application; on Linux they stay open and keep the session), each asking about
its own unsaved changes; Cancel in one of them cancels the Quit. Test hooks
(`ECCE_TEST_ORGANIZER`): `inprocess` (pid, open Builder/Calculation Editor/MD Energy/Basis Set
Tool/MD Prepare windows),
`closetools`, `importfile FILE-OR-FOLDER [PROJECT-URL]` (Import as Calculation on a local or `sftp://` file, or on a run folder holding a `submit__<name>` script: the output named like the job is taken, else the newest recognised one, and the annotation says which and names the others), `gatewayquit` (the session's `ecce_quit`), `close` (the title-bar X: on
every platform it opens the Quit question, and the Organizer ends only after
`answer`), and `answer cancel|no` for a tool's save question. The command
file is read and closed before a command runs, so a script can append to it
while a command's dialog is open, also on Windows (#1609).

File text viewer (#1084): double-click a document in the Organizer's folder
list or tree, or right-click **View**. The EDSI reader probes the first 8 KiB
for NULs and loads the last 64 KiB; it never downloads the whole file for
viewing. **Load more** prepends 64 KiB, **Find next** searches loaded text,
and **Follow** polls the tail every three seconds (also handles truncation).
Binary files show size and extension. **Open in editor** downloads a separate
`.txt` copy and calls the system default application; changes are local to
that copy. Text viewing currently refuses sizes above the signed-int EDSI
range limit (2 GiB); the editor download is still available.

Organizer thumbnails (#1238): selecting a calculation with a structure requests
`Parameters/Thumbnail.jpeg` if it is missing or unreadable, once per URL per
session. The structure itself determines eligibility, including periodic
structures without formula metadata. VizThumbnail publishes `ecce_url_property`
with `name=thumbnail` after storing each image, so the selected button updates
without reselecting. Rendering and thumbnail styling are unchanged.
`ECCE_NO_VIZIMAGES` disables generation. stderr always records unreadable
images and render failures; `ECCE_TIMING=1` also records `Organizer: thumbnail
requested|displayed <URL>`, `Organizer: no structure for thumbnail <URL>` and
`VizThumbnailApp: thumbnail stored <URL>`. Open Editors ignore the
`name=thumbnail` message, so it never triggers their auto-save.

Organizer details pane Theory line (#1560): it names the reference, not
the category: `RDFT`/`RODFT`/`UDFT · <functional>`, `RHF`/`ROHF`/`UHF`.
For ECCE-QM (stored `DFT/DFT`, `SCF/HF`) the reference comes from the spin
multiplicity and `ES.Theory.ECCEQM.Unrestricted` (with ai.ecceqm's singlet
exceptions: TD-DFT stays restricted, broken symmetry is unrestricted), and
the tooltip gives the keyword (RKS/ROKS/UKS); a stored `X/X` reads `X`,
anything else is unchanged. The `ECCE_TEST_ORGANIZER` hook `summary <url>`
adds `TheoryTip=<tooltip|<none>>`. Test: `tests/apps/summary_test.py`.

Organizer details pane timing (#1237): selecting a calculation fills the
pane and lays it out first; the progress backfill and the thumbnail follow
from the event loop. `ECCE_DIAG=1` prints the start-up marker `Organizer:
window shown`, the desk-panel repair line (`ORGANIZER: desk panel ...`), the
OpenGL line `[GL] ...` and `Organizer: example kept: <calc> (<why>)`;
`tests/apps/apps.py` sets it for every app it runs. `ECCE_TIMING=1` (or `ECCE_DIAG=1`) prints one stderr line per refresh,
`ORGANIZER: refresh <name> total=… props=… launch=… backfill=… thumb=…` (ms);
without either it prints nothing. The `ECCE_TEST_ORGANIZER`
hook `refreshtimes` answers the last such line plus `formula=[<pane text>]`
(`tests/apps/refresh_timing_test.py`).

A hook argument is split on white space, so write a space in a file URL as `%20` (#1596): `launchselected file://~L/ML/Calculation%20sites/host`. `%20` is decoded only in `file:` URLs given to a hook; a file name that really holds the characters `%20` is written `%2520`.

The hook `launchselected` answers `ok ` and then one `name: result` per row joined by `|` (`submitted`, `failed: ...`, `skipped: reason`). When every row was skipped (nothing was started) it answers `none launched: ` and the same rows, never `ok` (#1599). Site-screening calculations (`ecce-site-screen make`, Screen Adsorption Sites) store the parent's launch settings, so `launchselected <folder URLs>` starts them without `on=`.

Isolated `ECCE_TEST_ORGANIZER` hooks: `view <url>` opens a window;
`view-status`, `view-more`, `view-follow on|off`, `view-find <text>`,
`view-text <output path>` (displayed text in UTF-8), and `view-close` operate on that
window. Replies include `size`, `start`, `bytes`, cumulative `read`, `lines`,
`binary=0|1`, `follow=0|1` and `readonly=1`. Find adds `found` or `not found`.
Tests: `tests/apps/organizer_file_view_test.py` for the window and Follow;
`tests/filedsi/range_test.py` for actual local read byte counts and the exact
SSH-side range/stat scripts (no login needed). Both run through `srun`.

`treeimage <url>` (`ECCE_TEST_ORGANIZER`) answers `bg=0|1 ink=none|ssh|server`:
rows below an SSH-folder or ECCE-server root have no background colour, and
their folder icons are drawn in the root's ink (green or maroon);
`tests/apps/server_roots_test.py` checks the server case.

Remote DAV server roots: right-click offers **My Projects**, checkable
server-managed group choices, and **See All Users**. The authenticated
`ecce-user-groups` CGI returns the current user's group names, access policy,
and member usernames from the data server TUI's private account database.
`My Projects` and checked groups add only those users' home folders directly;
`See All Users` restores the normal server root listing. The DAV server still
authorizes each folder request, so a membership does not grant file access.

Server and SSH-folder roots (`ECCE_TEST_ORGANIZER`): `server rootpos NAME`
answers the screen position `x y` of that root's label, for a real
right-click with xdotool; `ECCE_TEST_POPUP_LOG=<file>` appends the labels of
every context menu the Organizer pops up (`;`-separated, `-` for a
separator).  A connected root offers `Disconnect;Remove from list;-;` and
then its folder's items (#1221).  `ECCE_SSH_TIMING=1` writes
`ecce-ssh-timing <ms> [tid] <step>` lines to stderr for each ssh process and
each step of a login, to find where a slow connection waits (#1220).
Lines from the start scripts, the gateway and the Organizer (`ecce: starts`,
`ecce-organizer: broker start done`, `gateway: broker connected`,
`organizer: window shown`, ...) show the start itself; all count
milliseconds from the start of `ecce`, which passes its clock on in
`ECCE_SSH_TIMING_START` (microseconds since 1970, set by the scripts, not by
you). On Windows each program counts from its own first line (#1300).
SSH folders marked to connect at start log in on a worker thread as soon as the
window is shown, before the login dialogs of added ECCE servers (#1272, #1300): `server roots` lists them as `NAME (SSH)
(connecting...)` until the login returns (their context menu shows a greyed
`Connecting...`), folders on one host share one login, and a refused or
cancelled login is not asked again for the host's next folder.  Connect from
the Servers menu or the root's menu waits behind a cancellable "Connecting
to HOST..." dialog while the window keeps answering.
The worker also lists the folder, so the root appears without another round
trip on the window's thread; the root says `(connecting...)` meanwhile (#1303,
`tests/apps/ssh_connect_async_test.py`). `server connectlater NAME` connects as
the root's menu does, after the command has returned; `server connectcancel`
presses Cancel in its dialog.
Selecting an `sftp://` node lists it on a worker thread too (#1220): the
node reads `NAME (loading...)`, an expand is refused until the result is
applied, and after about 1 s a panel with a pulsing gauge and Cancel appears
above the feedback area. Selecting elsewhere or Cancel drops the result; an
existing login is used and no password is asked. Hooks: `listing` answers
`idle` or `loading URL`, then `bar=0|1 applied=N`; `listingcancel` presses
Cancel.

`ECCE_STALL_LOG=<file> ecce` finds out why a window does not answer: each
pause over 0.3 s is appended with the time, the program, its length and the
calls it was in (`organizer+0x1234` where the program has no names; no calls
on Windows). Organizer test commands `terminatejob URL` and `checkonmachine
URL` run Terminate and Check Job on Machine without a question.
Importing a large output (over a second) shows "Reading <file>..." with Cancel;
a cancelled import leaves no calculation (test `apps_large_result_stalls`).

Start feedback (#1071, `ECCE_TEST_ORGANIZER`): `start TOOL [URL]` shows a busy
cursor, "Opening the <tool> for <calculation>..." in the status line, a "Starting
the <tool>..." window after 1.5 s, "is still starting" after 30 s and "has not
started" after 30 s without a sign of life or when the tool has ended (the
gateway sends `ecce_tool_alive` every 5 s, `alive=0` at the end); a
second `start` of the same tool and URL meanwhile is dropped, and the status line
then reads "The <tool> for <calculation> is already opening, so this second
request is not needed." `toolstate` answers
`state=starting|up|timed out|none status="..." busy=0|1 window=shown|none
launches=N`. The tool sends `ecce_tool_up` when its invoke is handled;
`ECCE_TEST_TOOL_DELAY=<ms>` holds that signal back for a slow-start test.

Live objects (#1136, `ECCE_TEST_ORGANIZER`, one-program mode): `livecount`
answers `Builder=N CalcEd=N CommandManager=N PropertyPanel=N SGContainer=N
SGContainerManager=N SGViewer=N WxLauncher=N` (classes never made are left out).
After every tool tab is closed the counts return to their values before the
first tab; `tests/apps/monolith_campaign_test.py H` checks that and the RSS.

Paints (#1210, `ECCE_TEST_ORGANIZER`, one-program mode): `paintlog on` starts a
fresh log of every paint of a window in the main window; `paintlog` answers
`paints=N seq=Class@WxH*count,...` in order (repeats merged), or `off`. Use it
to see what reaches the screen while a tab opens or closes;
`tests/apps/one_process_test.py --1210-only` runs it for a Viewer tab.
The reply also carries `blank=N` (paints while the notebook had no shown
page; each such paint is preceded by a `blank:sel=N/pages=N/shown=none|hidden`
entry saying what the notebook showed), each entry a `+<ms>ms` stamp, and
`mark:*` entries from `ToolTabs::release()` (#1349). `paintlog on pixels`
also reads the main window's client area back from the X server at each
mark and when the log is read: the reply ends with
`px=<mark>:b<black>/d<flat>;...;end:b<black>/d<flat>`, per mille of black
pixels and of the most common colour (a frame drawn while frozen is black, a
blank one is one colour). `tests/apps/tab_close_blank_test.py` closes an
inactive Viewer tab, the selected one and the last tool tab, and checks that
none paints or shows a blank or black frame and that the tab bar is drawn
before the closed tool is reparented.

Greyed main window (#1268, `ECCE_TEST_ORGANIZER`): `greywatch on` starts
counting the times the main window is found disabled (a wxSafeYield or a
modal loop greys it whole when tools are tabs); `greywatch` answers the
count, or `off`. `tests/apps/one_process_test.py --launcher-only` checks
that opening the editor leaves it at 0.

The tabbed part of `one_process_test.py` (`ECCE_TABS_ONLY=1`) runs as six
ctests, `apps_organizer_one_process_tabs1`..`6`, each under 30 min;
`ECCE_TABS_PART=N` runs group N alone and each step prints `time <step> N s`.

Calculation panel and its tree item (#1431, `ECCE_TEST_ORGANIZER`): `dropitem <calculation URL>` deletes that calculation's tree item, as a tree reload or a move does, and leaves the panel shown as it is; it answers `ok, panel <calculation URL>`. A panel keeps what it needs by value and drops its item in `nodeDeleted()`; `tests/apps/context_panel_item_test.py` (ctest `apps_context_panel_item`).

Desk (#1237, `ECCE_TEST_ORGANIZER`): `desk` answers `desk WxH shown=0|1
splitter=WxH sel=<tool-tab notebook selection or none> pages=N alloc=WxH
px=b<black>/d<top colour> node=<URL the desk shows> chain=<classes up to the top level, "(hidden)" after a
hidden one>`; `alloc` is the desk's GTK allocation and `px` the per mille of
black pixels and of the most common colour in the desk as the X server shows it
(a desk that drew nothing is one colour, d near 1000). While a tool tab is on top
the desk is rightly hidden (shown=0, sel = that tab). Once the last tool tab has
closed it must say sel=0, shown=1, pages=1 and no hidden window;
`tests/apps/refresh_after_viewer_test.py` (ctest `apps_refresh_after_viewer`,
opens real Viewer and Editor tabs) checks that. After a minimize and restore
(#1339) the desk must be drawn again: `tests/apps/desk_restore_test.py` (ctest
`apps_desk_restore`) minimizes by unmapping the main window from a second X
client, as a window manager does (Xvfb has none, so `Iconize` does nothing
there), and `mainwindow` then says `iconized=1`.

Release round (#1279): `tests/releaseround/run_round.py [--only W1,...]
[--keep] [--allow-missing-codes]` runs the release workflow scripts W1-W6 headlessly through the
hooks above (an isolated HOME and data folder, one fresh Organizer per
workflow) and prints one `W1.3 PASS|FAIL|MANUAL|SKIP <evidence>` line per
step, then a summary naming the host, platform and commit. Exit 0 only when
every numbered step of each workflow run was reported and none failed: a step
the runner never reached is a FAIL, and so is a round that checked nothing
(no install, no Xvfb, the Organizer did not start); there is no skip code.
A code the round launches and that is not on PATH (`vina` for W2, `pw.x` for
W3) is also a FAIL: those steps report SKIP, which counts as reported, so
without the check a round could pass having docked nothing.
`--allow-missing-codes` turns that into a SKIP for a deliberately partial
round.
ctest `releaseround` (label `long`, so `-LE long` leaves it out); for a release,
run the script itself or check that ctest ran 1 test; offload `ctest`/`ctesti` fail (non-zero) when `-R` matches no test (`--no-tests=error`, #1301); stopping the `run-offload.sh` wrapper (TERM/INT/HUP) kills that job's process group on the host and frees its slot, never by tool name (#1302), and a slot held by a dead pid is reclaimed; a *lost* ssh no longer throws the run away: the wrapper reconnects and follows the job's log to its exit status, and the host cancels the job only after `RECONNECT_WINDOW` (900 s) with no client; wait for an offload job by running `run-offload.sh` itself in the background, never with `pgrep -f "run-offload.sh ..."`, which matches the polling shell itself and waits for ever; offload: `run-offload.sh <sha> apptest
tests/releaseround/run_round.py`. Steps without a hook (a drag, the
pointer over a menu, a Slurm submit) are listed as MANUAL;
`tests/releaseround/README.md` maps each step to its hook.

**Second start and file types (#1069)**, one-program mode only: a second `ecce`
for the same user, data folder and server (`ECCE_REALUSERHOME`,
`ECCE_LOCAL_DATA`, `ECCE_SERVER_SESSION`/`ECCE_REMOTE_SERVER`) raises the
running window and exits with "ECCE is already running for this user".
`ecce FILE.xyz` (also .pdb .cif .mvm .car .gro; file managers on Windows and Linux, and Finder on macOS: Open with ECCE; .mvm opens in ECCE by default, the others only offer it; a double-click on ECCE.app while it runs raises its window)
opens the file in a Builder tab of the running copy, or of the one being
started. Files are also opened (one Builder each) when the tabbed mode is off. A Quit during the exit does not leave a listener behind: a start then opens a new window. In a tool's tab, File > Quit reads Quit ECCE and quits the whole program. The check needs a private run folder (`$XDG_RUNTIME_DIR/ecce-one`, `$TMPDIR/ecce-one` on macOS, else `/tmp/ecce-one-UID`); if it is not yours with mode 0700 the check is off. `ECCE_MULTIPLE_INSTANCES=1` switches the check off. `ecce` itself asks the running copy first (`$ECCE_HOME/libexec/ecce-one-instance [FILE ...]`, exit 0: handed over, 1: none running), so a second start starts no gateway and asks for no password, under `-remote` and in local mode (the user's own data server or a local data folder) alike; with ECCE_LOCAL_DATA unset, `ecce` gives the client the folder `ecce-localdata` prints, as the Organizer gets it. Test hook
`raised` (Organizer command file): how many second starts reached the window.

In one-program mode (the default) the Viewer (`CalculationViewer`) is an in-process
Builder tab as well; `start TOOL URL` twice for one calculation reuses the
tool's tab (`inprocess` reports `Viewer=N`); `start Builder URL` for a
run (read-only) calculation opens or selects its Viewer tab instead
(`InProcessTools::alias`, #1254); closing a tool's tab never
asks to quit the Organizer (`ToolTabs::closingTool`). Input is blocked
during tool start and job submit by `InputBlock` (swallows mouse and key
events, nothing disabled; the separate-window path keeps `wxWindowDisabler`).
Checked by `ECCE_1088_ONLY=1 tests/apps/one_process_test.py`.

In one-program mode (the default): **Edit > Preferences > Windows
and tabs** chooses which tools open as tabs of the Organizer's window (the
Organizer is the first tab and cannot be closed). Presets **Normal**,
**Small**, **Windowed** (separate windows; stored and scripted as `wide`, `windowed` also accepted; default: Normal); **Customize...** sets
each tool's row (Builder / Viewer, Calculation Editor, Basis Set Tool, MD
editors, MD Prepare) to Tab or Window, which makes the layout Custom. Under
Normal the Calculation Editor's tab is the Set-up tab: a detail area right
of the editor shows the Theory or Runtype Details (codes with a `.dlg`
description; others open the Python dialog's window) or, with no detail
chosen, the input file (after an unsaved change, a dry run of the generator
with the editor's settings,
500 ms after the last change; the calculation is not written). MOPAC now has
both `.dlg` descriptions for this area, and so has every other code, the
retired ones (Gaussian 98/03/09, GAMESS-UK) included. In layouts with
separate Details windows, the native dialog is used wherever a `.dlg` exists, and
`ECCE_PYTHON_DIALOGS=1` (Preferences > Advanced, or the old
`ECCE_NATIVE_DIALOGS=0`) selects the Python dialogs for one release. They need wxPython (Linux:
`python3-wxgtk4.0`, only suggested by the packages); without it, and always on
Windows and macOS, the `.dlg` window opens all the same. A code pack whose
window exists in Python only says so in a message there. They use the same
settings keys and units as the Python dialogs. A `.dlg` may `include file=X.dlgi` a shared fragment, looked for next to it and then in `$ECCE_HOME/scripts/codereg` (a pack's dialog finds the core's fragments there): `md_runcontrol.dlgi` is the MD run control LAMMPS and ECCE-MD share (stages, production, ramps, output, restart, own lines; #1483). A `text` or `float` line takes `width=N` (the field in px; CP2K's per-element table), and a `note` wider than both the settings and 660 px wraps at the wider of the two, so no Details dialog outgrows a laptop screen (ctest `details_width`, limit 1000 px). In ECCE-MD's Runtype Details the stage rows now fold away while their stage is off, as in LAMMPS. The window
is widened to 1100 px within the work area. Hook `setup info|theory|runtype|basis|launch|launch info|launch go|launch button|launch get WHAT|launch notify machreg|launch notify state STATE|results|results viewer|input|output|output editor|duplicate [geometry|orbitals]|rerun [yes|cancel]|terminate [yes|cancel]|fold|unfold|save|preview|text|width N|set KEY VALUE|find TEXT` on the
active Set-up tab (`area=input|theory|runtype title=... folded=0|1
controls=N ligandpick=N marked=<button> chargespin=shown|hidden symmetry=shown|hidden overlaps=N more="none|+N hidden"`, where `folded=1` means the Set-up area's content is folded away to its ◀/▶ button (`fold`/`unfold`; the editor column never folds and keeps its width; opening any set-up view unfolds it), `chargespin` says whether the editor shows Charge, Spin Mult. and Open Shells (hidden for a code whose .edml has `<ChargeAndSpin>false</ChargeAndSpin>`, Vina), `symmetry` the same for Symmetry and Use symmetry (`<Symmetry>false</Symmetry>`, Vina), `overlaps` counts shown controls of the editor's column whose rectangles intersect (0 is right) and `more` is the code bar's hidden-codes button; `width N` resizes the Organizer's window to N px; `preview` prints `shown=<len:fnv> file=<len:fnv>`; `text` prints the note above the preview, ` || `, and the preview itself with newlines as `|`
(the standalone CalcEd's ECCE_TEST_CALCED and ECCE_CALCED_SCRIPT command files both take `setup WHAT` and `watch`; `watch start` samples the Theory/Runtype choices and Details buttons and the preview note every 10 ms, and `watch` reports `theory=offN/onM runtype=... theory-details=... runtype-details=... notes=K |note1 |note2 ...`, what a user saw change, e.g. while `details runtype` opens);
A CalcEd script `detail KEY VALUE` is pinned (#1366): the run type or theory dialog's own batch of defaults, which arrives asynchronously after `runtype`, no longer replaces it, so the order of `runtype` and `detail` does not matter and the deck carries your value. When a dialog value is refused for that reason the editor's log says `GUIValues: the dialog sent KEY=X but the scripted value Y is kept`; a later `runtype` change clears the pin.

`results` reports `results=shown|hidden state=<state> editlaunch=enabled|disabled actions=terminate|duplicate,rerun` (the Results box under the editor's buttons, shown once the calculation is submitted: the Viewer icon at the left, Terminate... while the job is submitted, running or waiting, Duplicate and Reset for Rerun... once it has ended; the editor's Launch... is off from then on, and the Launch panel is not offered again); `results viewer` presses the Viewer icon (opens the calculation's Viewer tab). The right panel has an Input file | Output file switch: `input` and `output` select it (`area=input|output lines=N following=0|1 editor=1`; after the launch it opens on the output without a command, at the end, reloading every 5 s while the job runs), `output editor` is Open in editor for the file shown. `duplicate`, `duplicate geometry` (Duplicate with Final Geometry), `duplicate orbitals` (Duplicate with Final Orbitals), `rerun yes|cancel` and `terminate yes|cancel` do what the Results box buttons do through the Organizer's handlers, answering its confirm dialog with yes or cancel; a duplicate returns the new calculation's URL and opens it in a new editor tab. `tabs dots` prints `index:state:<runstate>` for a calculation's Editor and Viewer tabs (the run-state icon) and `index:role:#rrggbb` for the other tabs; `launch get WHAT` reads the embedded Launcher panel (`machines`, `machine`, `state`, ...; `greyed` is how many times the editor's window was disabled during the last launch, 0 when the log lines go out without greying it); `launch notify machreg|state STATE` publishes the broker notice the panel follows (machine registration changed; the calculation's state, read from its stored metadata);
`set` edits a field of the embedded dialog as a user would, `find` says
whether the preview contains TEXT, `basis` shows the basis panel
(`area=basis list=N of M picked=<set> covered=H,O uncovered=<elements>
use=on|off assigned=All_atoms:_<set>`; `basis filter TEXT` narrows the library
list, `basis pick NAME` chooses a set, `basis all` is Use for all atoms:
assigns it to the whole system and saves, as the Basis Set Tool's Add to Table
plus save would; the panel uses the Basis Set Tool's library and `GBSAssign`;
the describe line also has `assign=on|off checked=<elements> ecpoffer=<ecp>:<elements>|-
msg=<last message>`; `basis assign NAME [@ O,H|H1] [; NAME2 [@ H]]...` assigns an orbital set to the
listed elements (default all; the library name is lower case, e.g. `def2-tzvp`),
replacing what they had, and saves (an element with no set yet takes the assigned one, `msg=<El>_took_<set>_for_now.`; if the set covers none, the call is refused with `msg=Also_choose_a_basis_set_for_...`); `basis ecp NAME
[@ I]` adds an ECP from the library's ECP list, `basis ecp` alone adds the
matching ECP the panel offered after an ECP orbital set (`no ECP offered`
otherwise), `basis fit NAME [@ O]` adds a charge or exchange fitting set
(names with spaces, e.g. `Ahlrichs Coulomb Fitting`; it needs an orbital set on
the element first); the stored assignment reads `O: def2-tzvp + ECP
<name> + charge fit <name>` per element in `assigned=`),
several `;`-separated sets are applied as one step (`basis assign def2-tzvp @ O ; def2-svp @ H`; an element left without a set takes the set last used with `basis all`, else the assigned one); a target may be an atom name such as `H1`, which makes the basis per-atom, the element's group kept for the other atoms (`assigned=` lists `H: ...|H1: ...`). NWChem, Gaussian 16 and ORCA inputs give the set to that atom only (Gaussian 16 then runs with `NoSymm`); for NWChem an element of which only some atoms have an ECP is refused (`Atom Br5 (number 5 in the atom list) has a basis set without a core potential while other Br atoms have one; ...`), ORCA and Gaussian 16 take it; other codes write no input, nor is one written when the name fits no atom or several; a single-atom set is stored with the atom's index and element (`<Group Tag Index Element>` in the basis file), and when the calculation is opened or the molecule changed, a set whose atom is gone or now another element is dropped, never given to another atom, with a note in the editor's feedback (`The basis set of atom H1 was dropped: ...`; old files without the index are matched by name, a note when several atoms fit); other elements added to the molecule keep a per-atom basis; the help page is `help/src/basis-sets.md`; `basis atoms H1,H2` fills the Atoms box the buttons use instead of the checked elements (empty clears it); `basis aug NAME [@ O]` adds an augmenting (polarization/diffuse/Rydberg) set; `basis contractions EL` prints `contractions EL: s=9/3 p=4/2 ...` (primitives/contracted per shell of EL's sets), `basis contractions EL ROW uncontract|delete|keep` first sets row ROW (0 = the first contracted function in the Edit contractions... dialog's list for EL) and saves, as the dialog does (`no contraction row N`, `row N has no contraction` if refused), `basis coefficients` prints `coefficients=<text>` (the Show exponents and coefficients text as the editor's code lists it, line ends shown as `|`; `no basis set` if none); `basis remove ecp|fit|aug [EL,H1]` takes the ECP, fitting or augmenting sets off the named elements or atoms (none: all) and saves (`nothing to remove` if there are none); `basis clear` removes the whole basis and saves (`nothing to clear` if empty); `basis about` prints `about=<description and reference of the picked set, line ends shown as |>` (`no description` if the library has none); the panel has the same as Remove buttons, Clear all and a folded **About this set**; `basis tight|diffuse EL SHELL N` appends N tight or diffuse functions to shell SHELL (0 = first) of EL's set (`not possible` if refused); picking an ECP (`basis pick def2-tzvp-ecp`) lists in `covered=` only the elements it has a core for, the rest (all-electron) in `uncovered=`, and `assign=off` when none has a core; `fit=shown|hidden` in the describe line says whether fitting sets are listed (only with an ORCA RI approximation or a DFT-fitting code such as NWChem; otherwise `basis fit` answers `no such basis set`); `basis ecp Def2-ECP` adds ORCA's ECP only to elements it has a core for,
`launch` (the Launch... button) shows the Launcher's panel (`area=launch machine=<name> launch=enabled|disabled label=Launch|Launch_anyway`; pre-launch warnings appear in the panel and the button becomes Launch anyway: warn, never block), `launch info` reads it, `launch go` clicks Launch (`Launch is off`, `no Launcher panel` otherwise; `launch button` runs the editor's own Launch button, which with the panel open also clicks the panel's Launch; `launch info` adds `clipped=N`, controls reaching past the area's right edge), `width N` sets the window's width,
`info` adds `window= virtual= dry=0|1
theorysum= runtypesum=` (the editor's summary lines); `no set-up area` under Small, `not a set-up tab` when the active tab is
not an editor). Stored in `~/.ECCE/EcceGlobal` as `WindowsAndTabs.Layout`
(`normal|small|wide|custom`) and, for Custom, `WindowsAndTabs.<key>`
(`tab|window`, keys `builder calced mdeditors mdprepare launcher`). A tool
opened after a change follows it; the tab strip itself is made when the
Organizer starts, so going from Windowed to tabs needs a restart (a fresh install is Normal). The window's
menu bar is the active tab's. One calculation right-clicked in the project table
has the tree's menu: Duplicate, Duplicate with Final Geometry, Duplicate with
Final Orbitals, Follow-up Calculations > (Fukui Calculations (N±1) or Screen
Adsorption Sites (MACE)...), Run Control > (Launch..., Reconnect..., Terminate,
Reset for Rerun, Re-Parse Outputs, Shell in Run Directory), Workflow > (Make
Workflow..., Move into NAME), Open the Original and Site Screening Results where
they apply, Move or Copy > (Cut, Copy, Paste, Move to..., Copy to...), Rename,
Delete: at most ten entries, never a submenu inside a submenu. Several
calculations have Compare Energies..., New Calculations in Another Code..., Run
Control > (Launch Selected..., Reconnect Selected..., Terminate Selected...,
Re-Parse Outputs), Workflow > (Make Workflow from Selected..., Move Selected into
NAME), Move or Copy and Delete. A study task has Duplicate, Run Control >
(Launch..., Reconnect..., Terminate Calculation..., Re-Parse Outputs, Shell in
Calculation Run Directory...), Move or Copy, Rename, Delete. A file has View,
Import as Calculation..., Download File..., Move or Copy, Rename, Delete. A
project or folder has New..., Import as Calculation..., Compare Energies...,
Paste, Move or Copy, Rename, Delete. Edit starts with Duplicate,
Duplicate with Final Geometry and Duplicate with Final Orbitals. The Organizer test
hooks `treecontextmenu URL`, `tablecontextmenu URL...` and `tablecontextclick
URL PATH` use these paths with ">" between a submenu and its item ("Run
Control>Launch...") and "~" before a disabled path; `menulabels URL` uses "/". File > New > Project with a project or calculation
selected asks **Where**: inside that project (chosen) or in the top folder.
Right-click on a tab: **Open in Window** (this
time) and **Always open in a window** (also sets that tool's row to Window);
the tool's **Window > Move to Tabs** puts it back. With
`ECCE_ONE_PROCESS=0` every tool opens in a window whatever the setting. Test
hooks: `tabs` (tabs, `*` = active, tools in windows, the menu bar's menus;
`tabs dots` also appends what each tab draws as `dots=0:role:#3060B0 1:state:running ...`, after looking the states up; `tabs drawn` gives it as last painted), `statenotice URL STATE` (sends the notice a job's state change sends),
`launcher machine|pick NAME|launch|get WHAT` (the Launcher script's commands on the active Launcher tab; `get machines` lists the machine choice), `builderinfo` (the active Builder or Viewer tab: `atoms=N inscene=0|1 lattice=0|1 note='...' title=...`, the atoms its scene draws, whether the structure has a cell and the last line of its message log, e.g. `There is no structure to show: none is stored for <calculation>.`; `not a Builder tab` otherwise), `tab N` (selects tab N by code), `tabclick N` (presses tab N's caption with mouse events, as a click does; answers `selected=<i>`; during a launch the tab bar and the other tabs stay usable, only the launching tab is blocked, and its Close is refused until the launch ends), `towindow N`, `totabs <title part>`, `mainwindow` (the main window: `host=MainFrame organizer=hidden ... iconized=0|1 xid=0x...` (its X window), or `host=none`
when the Organizer is its own window), `menu exit|about|preferences|minimize|<id>` and `hostclose` (a menu command, or the window
manager's close, on the main window; queued, answer the questions with `answer`; Quit, Preferences and About always reach the Organizer, also from a tool tab; a logged error never opens a modal box: a tool tab's goes to its log panel, others to a non-modal box on the main window, and with `ECCE_TEST_ORGANIZER` every log message is also on stderr), `windowmenu [N]` (the **Window** menu every bar has while hosted, `0:Organizer* 1:Viewer`; N chooses that entry and switches the tab; the main window's title then reads "ECCE Organizer <ver> - <tab>"; on macOS this menu has its own Minimize (Cmd-M; hook `menu minimize`) but no Zoom item or window list, since wx's automatic Window menu is off in one-program mode; `ECCE_DEBUG_MENUS=1` logs every menu-bar swap on stderr), `tabtips` (each tab's tooltip, `0:|1:(HOME)/proj/calc – Viewer|`; the Organizer's is empty; the label itself is `calc – Viewer`, see `tablabels`), `tablabels` (each tab's label as drawn, `0:Organizer|1:calc – Viewer|`; two calculations of one name show the folder that differs, `calc (proj) – Viewer`, two windows of one tool on one calculation a number; `tabs` lists the tools only), `nexttab` / `prevtab` (Window > Next Tab / Previous Tab, wrapping; answers the selected index), `tabkey next|prev|pgdn|pgup` (Ctrl+Tab, Ctrl+Shift+Tab, Ctrl+PgDn, Ctrl+PgUp as the key hook gets them; answers the selected index; steps less than 400 ms after the previous one only move a pending target, selected 150 ms after the last, #1267), `tabsteps N` (N Next Tab steps in a row; answers `selected=<i> selects=<tabs drawn>`), `windowitems` (every Window menu item in order: `Next Tab[Ctrl+PgDn]|Previous Tab[Ctrl+PgUp]|-|` on Linux (Ctrl+Tab on Windows, Cmd+Shift+] on macOS) then `Organizer|Viewer – (HOME)/proj/calc*|`, `-` a separator, `*` the active tab; starting a Builder, Viewer, Calculation Editor or Launcher for a calculation that already has that tool's tab selects that tab instead of opening another), `orgwindow prefs|find|props URL` then `orgwindowinfo` (the Organizer's modeless windows sit on the main window: `transient=host inside=1 mapped=1`), `layout show|normal|small|wide|windowed|KEY=tab|window`
(prints `preset=... rows=builder:tab,...`), `tabmenu N` (the tab's
right-click items), `alwayswindow N`, and `prefs windows show|preset NAME|row KEY tab|window [PNG]|snap PNG`
(the Preferences page and its Customize table, as clicks). A tab's
dialogs open centred over the Organizer's window: `dialog` opens a test
message box over the active tool tab and closes it 1.5 s later;
`dialoginfo` then reports whether it was transient for the Organizer,
shown and inside its window, its and the window's rectangles, and whether
the focus came back (`focus=set`). While a modal wx dialog is open (the
.xyz **Units Prompt Dialog**, a tool's save question), `dialoginfo` instead
answers `modal title=<title> buttons=<label>|<label>` for the innermost one
(its shown buttons only), also while another command waits on that dialog;
`answer ok|cancel|no` closes it. Native dialogs (a `wxMessageDialog` /
`wxMessageBox`, file and folder choosers) are not wx windows on GTK, macOS or
Windows: `dialoginfo` does not see them and `answer` cannot close them. Only
one command can be waiting inside a dialog at a time; a second blocking
command stops the hook until the first returns.
Popup menus and floating panes of a tab: `popup` pops a menu over the
active tool tab and closes it after 1 s; `popupinfo` reports `parent=page
shown mapped inside near`. `float` floats the first docked pane of
the active Builder tab; `floatinfo` reports whether its frame is shown and
transient for the Organizer's window.

The commands (`ecce-launch`, `ecce-series`, ...) are separate and are the
way an assistant acts on ECCE. A calculation can be given to them as its URL or as
a path inside the data folder (local data mode); the path is compared as a
path, so a Windows path (`C:\Users\...\ECCE-local\...`) works the same way
(#1285, `LocalData::toUrl`). The help pages (**Help > ECCE Help**, `help/src/*.md`)
describe every window; `help/src/index.md` lists them.
The Organizer's menus and Preferences, item by item, are on the help pages
`organizer-menubar` (menu bar, toolbar, Preferences) and `organizer-menus`
(right-click menus).

### Data servers (Preferences > Data)

Choose the PEM certificate in the **Add Server** or **Edit Server** dialog,
beside the HTTPS address. ECCE stores the pin for that server's origin in the
user's preferences; without a pin, the system certificate store and host-name
check apply. The same dialog has an optional **Username** field for the account
on that server. It is saved with the server entry and included when exporting
or importing a JSON configuration profile; connecting still prompts for that
account's password. Profiles do not include passwords. The Organizer hook
`prefs data cert PEM [PNG]` loads a certificate for the first listed HTTPS
server and reports `loaded:<installed pin path>` or an error. Select an HTTPS
ECCE server and choose **Change Password** to set a new password; the dialog
checks the current password through the server's TLS-authenticated endpoint
and updates this session's cached credential after success. The button is
disabled without a selected HTTPS ECCE server.
An ECCE server address must be `https://`, except plain `http://` to this
computer (`localhost` or `127.0.0.1`, with an optional port; no user part, no IPv6): that is how the deprecated
per-user data server (`http://localhost:8096`) is added as a tree to copy its
projects out (`help/src/per-user-data-server.md`, #1455).
`tests/apps/prefs_data_test.py` (ctest `apps_prefs_data`) covers the data server
dialog, username persistence, button enablement, and valid or invalid
certificate files.

### Portable configuration profiles and server administration

Preferences > General has **Save Configuration...** and **Load Configuration...**.
Before Load writes anything, a window lists each machine with its host and
front end, each data server with its address and whether a certificate comes
with it, and (folded) all commands and set-up lines. A machine or server you
already have whose address or certificate would change needs its own tick;
without it that entry stays as it is. A file cannot describe the computer ECCE
runs on, and machine names and hosts must be plain names or addresses: such a
machine is left out and named with the reason, the rest is saved or loaded.
So is a data server that others can't use: plain `http://` (a central server set
up without TLS) or one on this computer. Those clients run `ecce-remote-setup`.
Everything is checked before the first file is written. Merge keeps queues and
codes the file does not name. Save leaves out, and names, settings with a user
name, a project or what looks like a password or key; the user name on the data
servers is saved only when ticked. Read a file before you give it to others.
The JSON `ecce-configuration` format writes version 4 and reads versions 1-4.
Version 1 supplies code overrides for existing machines; versions 2-4 include
machine registrations, queues and allowed settings. Version 3 and later
require a data-server `username` string (empty is allowed). Version 2 may
also supply that hint. Machine vendor, model and processor descriptors are
not part of profiles (`processmachine` fills `Unspecified` columns). Code entries support `program`, `modules`, `setup`, `command`
and `environment` (`NAME value` per line). Passwords, private keys and compute
account credentials must stay out of profiles. Load asks for Merge (add what
the file has) or Replace (also remove other ECCE data servers and settings of
the file's machines that the file lacks); servers start disconnected.

Revision 4 (9.8, `version` still 3) carries everything Register Machines sets:
`moreSettings` for a machine and for a code (name/value), GPU fields and default
values of a queue, and `runDirectory`, a pattern such as `/proj/PROJECT/USER/ecce`.
After Merge or Replace a window asks per machine for user name, project
(account) and run directory, with the pattern filled in; the answers go to
`~/.ECCE/MachPrefs` (fields 1, 6 and 4). An unanswered user name is stored
empty, never as the local one. The Launcher then names the empty fields, and
launching without the window (`ecce-rerun`, Launch Selected) refuses with "no user name
for MACHINE" or "no run directory stored". There is no command that loads a
file; `sharedconfig -answers` (built, not installed) does it for tests.

`ecce-server-tui` (part of the `ecce-server` package since 9.7.0; upgrading removes the old separate package) runs as the account
owning the data server. It opens the Textual interface, or a numbered menu
when Textual is unavailable. It controls server status/start/stop and TLS,
manages users/password resets, groups/user types, shared resource catalogs,
and client profiles, including profile delivery. Server control offers TLS
certificate generation, which enables TLS automatically and restarts a
running data server, and loading a certificate/key pair to enable TLS; the
data-server catalog editor can attach a public certificate pin to a client
profile. Its private metadata is in
`$ECCE_REALUSERHOME/.ECCE/dataserver/admin`; use a temporary home for tests.
Apache file sharing is generated from this metadata into the private
`$ECCE_REALUSERHOME/.ECCE/dataserver/groups` AuthGroupFile and each managed
user's `.htaccess`; group membership stays in `accounts.json` as the source
of truth. Direct user shares remain explicit `Require user` rules.
The TUI reads profile versions 1–4 and writes version 4 for full definitions;
legacy version-1 overrides retain their version and cannot be combined with
full machine definitions. Profiles can carry public TLS certificates and
alphanumeric data-server usernames, never passwords or private keys.

The TUI delegates packaged data-server command execution to
`packaging/dataserver/tui/ecce_server_tui/services.py` (`ServerCommands`).
The Textual and numbered interfaces use the same `ServerTUI.commands` adapter;
new interfaces should call service adapters rather than launch commands from
presentation code. CMake installs this Python package as a directory, so a
new module ships with the server package without a compiled ECCE target.
The `AdminService` in the same module backs Textual summaries and the
loopback-bound `ecce-server-web`, protected by a per-launch bearer token. The
web API supports user creation with group/profile assignments, user
email/group/direct-profile updates, group creation/profile/file-access
updates, data-server/compute-resource catalog create/edit, and client profile
creation with shared catalog attachments and job creation code selection. It
can also set a selected user's new password and email the login and resolved
client profile. That operation needs a local sendmail-compatible mailer; when
none is available, the dashboard shows optional Postfix setup instructions
without making Postfix an RPM dependency. Compute-resource editors expose code
and queue selectors with their machine-registration fields, and retain the
JSON editors for direct entry. Vendor, model and processor descriptors are no
longer requested when registering a compute resource. Group changes regenerate
Apache's group file and managed `.htaccess` rules. Never return or log
submitted passwords, expose profile bodies, password hashes, or TLS private
keys there.

Calling the dashboard API from a script (`ecce_server_tui/web.py`): send
`Authorization: Bearer <token>` (the fragment of the printed link) and
`Host: 127.0.0.1:<port>`; `localhost` is refused with 403. On Linux the
connection must come from the dashboard's own Unix user (checked through
`/proc/net/tcp` on accept); others are closed without an answer. POST bodies
are `application/json` objects of at most 32 KiB (300 KiB for the bulk user import, `/api/users/bulk`). Every `/api` error,
401/403/404/405/413/415/400/500, has a JSON body `{"error": "..."}`; a 500
names the operation and the cause, with the traceback on the dashboard's
stderr. `/api/status` answers 200 with `ok: false` when
`ecce-dataserver-status` fails, and a profile that cannot be read is listed
with a non-empty `error`. A request must arrive within 15 s; at most 16 are
handled at once. For a headless server: `ssh -L <port>:127.0.0.1:<port>`,
the same port on both sides. The forwarded connection belongs to the Unix
account you log in as, so either log in as the data server account or start
`ecce-server-web --allow-user NAME` (repeatable or comma-separated; the data
server account is always accepted; an unknown name exits 2) for the account
that tunnels, as on a central server. Every allowed account can use the
dashboard if it gets the token (help: server-administration).
The TUI and the dashboard share `admin/.lock`; a save based on an older
reading of accounts.json, the catalog or a profile file (sha256 `_revision`) is
refused with a 400 "changed meanwhile", and a lock busy for more than about
5 s gives "Another administrator ... is saving a change" (400 on a POST, 500
on a GET): reload and retry. Usernames `ecceadm` and `bulk` are reserved.
A bulk import checks every row (reserved names, case-insensitive duplicates, groups, profiles) before it
creates any account. Email addresses must be one plain addr-spec; sendmail is
run as `sendmail -oi -- ADDRESS`.

Server commands added with the TUI:

- `ecce-dataserver-cert-generate [--force]` creates a self-signed certificate
  and key under `.ECCE/tls`; `--force` replaces an existing pair. It does not
  enable TLS. Activate with `ecce-remote-setup --server --tls` or the TUI.
- `ecce-dataserver-deluser USER --yes [--delete-data]` revokes an account;
  stored calculations remain unless `--delete-data` is given.

Non-interactive interoperability check:
`python3 tests/util/profile_interop_test.py build-cmake/json_configuration_profile_test`.
It uses temporary files, tests both loaders and the TUI store, and exercises
rejection paths. The C++ test's `--rewrite INPUT OUTPUT` mode loads with the
client loader and saves with its writer.
See `help/src/server-administration.md` for the administrator workflow.

### Seeds: what a course shows (#953)

A seed is an id of 4 characters and a check character (`XXXX-X`, Crockford
base32; case and O/I/L look-alikes do not matter) naming an entry that says
which groups a course shows; menu items, Properties panels and File > New
codes of the other groups are hidden. Hiding never blocks: calculations of
hidden codes open, scripts and `ecce-*` commands are unaffected.

- Groups: `data/client/config/seeds.txt` (keys never change). Shipped seeds:
  `data/client/config/seed-table.txt`, append only; `0001-2` is Lab 1
  (ECCE-QM, orbitals, MO diagram, charges, vibrations; remote machines
  hidden). Local seeds begin with Z: `~/.ECCE/seeds/*.seed` and the
  directories of `ECCE_SEED_PATH` (colon-separated; a data server's seeds
  folder can be mounted or copied there).
- In use: `$ECCE_SEED`, else EcceGlobal `Seed` (Edit > Preferences >
  General > Seed; **Show everything** clears it). A configuration file may
  carry `"seed": "<id>"`.
- `tools/seed.py id XXXX | check ID... | inspect ID | next [--local] |
  verify`: same rules and tables as ECCE.
- Organizer > Tools > **Seed Editor...** writes a local Z seed and shows its
  id; **Open a Seed...** shows any seed.
- Test hooks (`ECCE_TEST_ORGANIZER`): `prefs seed type ID|clear|state|profile
  PATH`, `seededitor name X|about X|tick KEY on|off|items A|B|save|open
  ID|state`. Builder script: `menustate LABEL` reports `hidden=0|1`.
- On GTK a hidden menu item is hidden, not removed; on Windows and macOS it
  is removed when the window opens.

### Which codes are offered (Preferences > Codes, #1049)

Codes unticked in **Edit > Preferences > Codes** are hidden from making new
calculations (File > New, right-click New, New Calculations in Another Code, the
workflow new-step buttons, the Calculation Editor code bar); existing
calculations of them are unaffected. The setting is `Codes.Shown` in
`~/.ECCE/EcceGlobal` (a string list starting with the marker `chosen`; absent =
default: ECCE's own programs (`RefMachine::bundledCode`: ECCE-QM, -SE, -MD,
-PW, MLP) and hand-installed packs, or `Shown:` in
`$ECCE_HOME/siteconfig/Codes`); `Codes.Offered` holds the codes that had a row
then, so a code added later follows the default. Hand-installed = the pack in use
comes from the user or system layer (`Ecce::handInstalledCodes`, the manifest's
`codes`), not `data/client/packs`: a shipped pack with a `<CodeEntry>` (MOPAC,
Vina, LAMMPS, ORCA...) is hidden until ticked, an installed newer copy of it is
offered. `Codes.HandInstalled` (marker `packs`) holds the hand-installed codes at
the last save: one installed since is ticked, one removed since is unticked (also
when the user ticked it while it was installed), an untick of an installed one
is kept. Packs are read at start, so the change shows in the next session.
Test: `apps_packs_handinstalled`. `CodeChoice::upgradeOnce` (Organizer and
Builder start, once: `Codes.Upgraded`) stores a choice for a user of 9.4-9.7
(`Organizer.ExampleSet` set in `~/.ECCE/Organizer`) with none and no site list:
the default (hand-installed packs included) plus each code of `Codes.Of970` in
`data/client/config/CodeUpgrade` registered on a machine, as 9.7.0 offered
unasked. It saves through `setShown`, so `Codes.HandInstalled` is written too
and a pack installed by hand after the upgrade is still ticked at once. Test:
`apps_upgrade_97`. Every hiding list ends with
`To activate more codes, go to Edit > Preferences...` (editor bar `+N hidden`). Test hooks (Organizer
`ECCE_TEST_ORGANIZER`): `prefs codes list|all|registered|page [hiddenfirst]|
tick NAME on|off`; `tests/apps/code_choice_test.py`. One filter:
`CodeChoice` (`include/dsm/CodeChoice.H`). The page groups the codes under a
heading each (#1556), alphabetical by shown name within a group: Molecular
quantum chemistry, Semi-empirical and tight binding, Periodic (solids and
surfaces), Molecular dynamics, Machine-learned potentials, Conformer search,
Docking, a category only a pack brings, Older versions (retired packs), Other
(no category); with `page hiddenfirst` hidden codes come first under Hidden.
`prefs codes page-state` prints `#Heading,` before each group's rows.

### The life of a calculation

A calculation has a run state (help page `run-states`):

1. **Created**: it exists but has no input file.
2. **Ready**: the input file exists and it can be launched. A failed launch
   leaves it Ready with the reason in the run log.
3. **Submitted**: the job is in the queue of the compute machine.
4. **Running**: the job runs and ECCE follows its output. **Running?** and
   **Waiting for Login** mean ECCE has lost the connection to the job, which
   may still be running; Run Mgmt > Reconnect Selected (or `ecce-reconnect`)
   takes it up again.
5. **Completed** (the code finished normally, not necessarily with a right
   result), **Imported** (read from an output made elsewhere), **Incomplete**
   (ended without a complete result; the reason names the cause; "Results
   could not be saved in the calculation" means the job may be fine: free disk
   space or fix the permission, then `ecce-reconnect`, not a new run),
   **Killed** (cancelled by a user), **Monitor Error**, **System Error**.

In `.ecce-meta` the state is `state`; the reason for an ended job is
`runStatusReason`. A job that has ended while the state stays `Running` could
not be written: the job store tries for 60 s (`ECCE_STORE_RETRY_SECONDS`), keeps
its log `eccejobstore.log` in the temporary folder's `jobs/`, and
`ecce-reconnect` or the next session start reads the job again.

For remote data-server calculations, the Organizer refreshes the selected
calculation's state, progress, and contact properties every 10 seconds, and
also checks active calculations in the displayed folder. The stored progress
(`ecce:progress`) is text, a line per stage: `irc point=3/12 direction=forward`,
`freq kind=numerical point=5/9`, `load running=yes` (a potential being loaded),
`samples point=4/30`; an IRC's limit is per direction. Status changes appear
without restarting ECCE. The poll uses cached DAV credentials and does not
open a login dialog; reconnecting the client resumes polling from the saved
server state.

### Projects, studies and workflows

- A **project** is a folder. Calculations live in a project, optionally in
  subfolders. File > New > Project... makes one.
- A **study** is a project-like folder whose members are tasks with
  dependencies: GROMACS and NWChem MD studies (Prepare, Optimize, Equilibrate,
  Dynamics); a task starts from the one before it and is launched after that
  one has completed.
- A **workflow** (steps may be MLP (MACE) too; the geometry link carries the
  cell of a periodic structure) draws calculations that start from the geometry of an earlier
  one as a tree, with **Launch Ready Steps** (help page `workflows`). A
  **recipe** is a workflow template for a kind of study (`recipes`,
  `writing-a-recipe`). Recipe `fragment-analysis` has the variants `orca`, `qm`
  (ECCE-QM) and `g16`; keep `ES.Theory.UseSymmetry` 0 in the `g16` steps, or
  `ecce-fragorb` refuses the turned fragments. Only `orca` chooses the d
  occupation of a lone metal atom. Open-shell fragments must be ROHF/RODFT for
  a closed-shell complex (Gaussian-16 has the theory RODFT, run type Energy).
  GROMACS runs made from files and LAMMPS calculations are workflow steps
  (#1193). A GROMACS step is made only from a GROMACS step (`workflowstep WF
  gromacs_md_run NAME SOURCE` in the Organizer test hook): the copy keeps the
  topology and settings and starts from the source's final frame, box and
  velocities included, also when the source finishes later; if it cannot (a run
  from a ready `.tpr`), the step stays Created and `workflowstate WF STEP` says
  why. `delete URL` is Edit > Delete answered Yes: it gives the question asked.
  A workflow step is deleted alone; a task of a GROMACS study takes the tasks
  after it along, and the question names them. From another
  code or no source it answers `error:` with a sentence naming the topology.
  A step of another code takes a GROMACS step's last structure; with
  `cluster=N,R` (`workflowstep WF xtb_es NAME SOURCE cluster=1,4`) it takes only
  the whole molecules with an atom within R Angstrom of atom N (from 1), cut
  with the run's box (`GromacsCalc::clusterFragment`, which uses
  `tdat/ClusterCut.H`); a source that is not an MD step (GROMACS, or a code whose `<CodeEntry>` has
  `mdTrajectory="true"`, LAMMPS today) is refused. A LAMMPS source gives the last
  GEOMTRACE frame and the last LATTICEVEC box (`MdTrace::lastFrame`). The
  New step dialog offers the same choice ("Whole last frame" / "Cluster round
  atom N within R Angstrom") only for an MD source (GROMACS or LAMMPS) and a non-MD new step,
  with the atom and molecule count when the source has run and a warning above
  300 atoms (never a block); a step with a cluster shows "cluster round atom N,
  R Å" in its box tooltip. Hook: `workflowdialogcluster WF TYPE SOURCE N R`
  answers `ok shown=1|0 carry=N,R info=...`. Between two GROMACS
  steps the .gro carries positions and velocities; the thermostat state (.cpt)
  does not travel. Tests: `tests/apps/workflow_gromacs_test.py`,
  `gromacs_cluster_test`. The inputs and commands of the water example
  (equilibration, production, cluster, xTB) are in
  `tools/examples/gromacs-cluster/`.

Read-only workflow folders can be opened in the Organizer to view their
stored steps and links. Opening does not rewrite step indices; use a writable
copy to change or run the workflow.

### Where the data is, and deployment modes

- **Local data**: the folder printed by `ecce-localdata`
  (`~/.ECCE-local`). Settings and the machine registry are in `~/.ECCE`.
- **Data server**: calculations stored on a server that several users reach
  (`ecce -remote`); see "Data server" below.

There are three deployment modes (GETTING_STARTED.md, "Deployment modes"),
decided by the site's configuration in this order: a shared system broker
(`siteconfig/SharedBroker`), then `ecce -remote`, otherwise local.

1. **Local**: one user, ECCE's own broker for each session, no network
   port. The session's broker file is `~/.ECCE/broker_<key>` (the key comes
   from `ECCE_SESSION_ID`). On Linux and macOS the broker is the program
   `$ECCE_HOME/libexec/eccebroker`, started by `ecce-gateway-start`; it
   listens on a Unix socket in `~/.ECCE` (file: `user=local`,
   `socket=<path>`; no login, the 0700 directory keeps other users out).
   On Windows it is built into the Organizer, on 127.0.0.1 at a free port
   (`user=`, `password=`, `host=`, `port=`). A command reads that file
   (the key's host part is `%COMPUTERNAME%` there, so a command run from any
   Command Prompt finds the session ECCE started). The
   broker stays up while any ECCE program (the gateway, Builder, a job
   store) is connected and ends 10 s after the last one leaves
   (`ECCE_BROKER_LINGER` on Linux and macOS), removing the file;
   `ecce-gateway-stop` removing the file also ends it. `ecce-gateway-status`
   names it. `ECCE_BROKER=mosquitto` set before `ecce` runs the per-user
   mosquitto instead (installed separately).
2. **Central server**: a data server and broker on one machine; users connect
   as clients with `ecce -remote` (the teaching set-up, also the original
   PNNL set-up).
3. **Shared broker**: one system service (`ecce-broker.service`) on an
   application server. `ecce` asks for the user's login once at each start,
   also with a local data folder; the commands then use that session's login.

The mode changes who may connect, not how you use the commands.

## What ECCE can do

The codes ECCE knows are the `.edml` files in `data/client/cap/` of the
source (`data/client/config/ResourceDescriptor.xml` lists which calculation
types a project may hold). Run types come from `scripts/codereg/<code>runtype.py`; the Calculation
Editor's Run Type list is the authority for what one version offers. Codes
marked (experimental) are newer and less tested.

| Code | Run types (as offered) | Typical use | Help page |
|---|---|---|---|
| ECCE-QM (built in, `localhost`, no setup) | Energy, Gradient, Geometry, Vibration, GeoVib, Opt-TS, TS from two ends, IRC, Refine Ensemble (Energy / Geometry); relaxed scans through Geometry Constraints | HF, MP2 (energies only) and DFT (SVWN, PBE, r2SCAN, TPSS, B3LYP, PBE0, TPSSh, CAM-B3LYP, wB97X, LC-wPBE) on molecules of a few tens of atoms; localised orbitals, MO diagram | `ecce-qm`, `ecce-qm-files` |
| ECCE-SE (built in, `localhost`, no setup) | Energy, Geometry, Vibration (H to Kr), GeoVib, Conformer Search, Protonation Sites, Tautomers, Solvation Shell, Transition State (Two Ends), IRC | GFN2-xTB, H to Rn: pre-optimisation, conformers, quick TS searches before a DFT refinement, 50 to 200 atoms; implicit solvent (electrostatics only, no d or f block); held coordinates and scans; no orbital pictures | `ecce-se` |
| ORCA | Energy, Geometry (minimum or TS), Vibration, GeoVib, IRC, Conformer Search (GOAT) | DFT, composite methods, post-HF | `orca-composite-methods`, `running-codes-on-linux` |
| Gaussian 16 | Energy, Gradient (`ES.Runtype.Gradient.Method` = `Finite Difference`, `.FiniteStepSize` in Å, 0.01 if absent), Geometry (minimum or TS), Vibration, GeoVib | Molecular QM; licensed, installed by the site | `running-codes-on-linux` |
| NWChem | Energy, Geometry, GeoVib, Property; plane-wave PSPW and BAND | Molecular QM; MD through NWChemMD studies | `calculation-steps`, `other-first-calculations` |
| MOPAC | Energy, Geometry, GeoVib, Vibration | Semi-empirical | `running-codes-on-linux` |
| xTB | Energy, Geometry, GeoVib, Molecular Dynamics, Conformer Search, Docking | GFN2-xTB, GFN1-xTB, GFN-FF | `xtb` |
| CREST | Conformer Search, Solvation Shell, Protonation Sites, Tautomers | Conformer ensembles (needs `xtb`) | `crest` |
| Quantum ESPRESSO (experimental) | Energy (also bands along a path and a density of states: `ES.Runtype.PW.Dos`, `.DosGrid` as `n1 n2 n3` (empty: twice the SCF's), `.DosWidth` in eV, 0: tetrahedra; no spin), Geometry, vc-relax (`ES.Runtype.PW.OptimizeCell` = 1, `.PressureConv` in kbar, 0.5 if absent), Dynamics | Periodic plane-wave DFT | `qe-first-calculation`, `qe-choosing-settings` |
| CP2K (experimental) | Energy, Geometry | Periodic and large DFT | `cp2k-scf`, `cp2k-basis-potential` |
| GROMACS (experimental) | Prepare, Minimisation, Equilibrate, Dynamics (a study); MD Analysis, umbrella sampling | Biomolecular and condensed-phase MD | `gromacs-first-calculation`, `gromacs-prepare`, `gromacs-md-settings`, `md-analysis`, `umbrella-sampling` |
| MLP, MACE (experimental; ECCE-ML built in on `localhost`) | Energy, Geometry, Vibration, Molecular Dynamics | Screening and relaxation of periodic cells and molecules | `mlp` |
| Vina | Receptor and Ligand docking | AutoDock Vina poses and scores | `vina` |

Quantum ESPRESSO: `verifyinput -c QuantumESPRESSO` (rules in `scripts/parsers/qe_check.py`, a file of the
QuantumESPRESSO pack) marks each known keyword line GOOD and reports BAD for a keyword in the wrong namelist, a
wrong value type, `nat`/`ntyp` against the cards, an atom without a species line, no `ecutwfc`, smearing without
`degauss`, no or empty `K_POINTS`, `CELL_PARAMETERS` against `ibrav`, relax/md without `&IONS` (vc-* also `&CELL`);
UNSURE for an unknown keyword, `ecutwfc` under 10 Ry, `ecutrho` < 4 x `ecutwfc`, spin without
`starting_magnetization`, `ecutwfc` below 0.65 x the recommended cutoff (by the SSSP 1.3 table in `qe_sssp.py` and by the head of the .UPF file, if both exist), a grid number times
cell length below 12.5 Å (only metals and smearing: 21 Å), 4.5 to 8 Å of empty space along an axis (these two need `CELL_PARAMETERS`
in angstrom or bohr). The band-structure part after `! ecce-bands` is checked as its own input. Test cases
`qe-*.qein` in `tests/verify`.

Recommended k-points and cutoff (#349; Quantum ESPRESSO, k-points also ECCE-PW): new calculations have
`ES.Theory.PW.KPointScheme` = `Automatic (from the cell)` (else `Monkhorst-Pack grid`, `Gamma point only`): grid number
times distance between lattice planes at least 20 Å, 36 Å with smearing or tetrahedra, 1 across empty space, Gamma for a
molecule in a box (`scripts/parsers/pw_grid.py`). `ES.Theory.PW.RecommendedCutoff` = 1 (Quantum ESPRESSO only) takes the
highest cutoff recommended for the elements. Numbers set by a script win: with either switch on, `KPointsNk1..3` other
than 4 4 4, an offset other than 0, or `EcutWfc` other than 30 are used as given. To get exactly 4 4 4 or 30 Ry, set
the scheme to `Monkhorst-Pack grid` or `RecommendedCutoff` to 0. The Quantum ESPRESSO
dialog shows a recommendation in grey only while the number in the field is another one; it never changes a typed number.
The hints describe the last generated input: after a change of the cell they follow the next save. For another code:
`ai.<code> hint [KEY]: text` and `hint [KEY-value]: numbers`, and `compare=` of a `filenote` (`docs/claude/codereg/dlg-grammar.md`).

NWChem: `verifyinput -c NWChem` reports BAD `ecp` ("wrong effective core potential from an older ECCE") for a deck
whose ECP is a library potential stored one l too high (LANL2TZ, LANL08, modified LANL2DZ, def2-*-ecp up to 9.7.0,
#1487). Choose the basis set again and save; results of such a calculation are wrong. A missing `ul` line alone is
no sign of it: the Stuttgart potentials rightly have none.

`data/client/cap/` also holds older codes (Gaussian 98, 03 and 09, GAMESS-UK,
MOLCAS, NWChemMD, MetaDyn); do not expect new features for them.

ECCE-SE (#1520): `theory=SE:GFN2-xTB`, `ecce-se FILE.sein > FILE.seout`, or
`ecce-se FILE.xyz [--chrg N] [--uhf N] [--solvent NAME] [--epsilon X] [--opt [tight]] [--hess] [--conf [KJ/MOL]] [--starts N] [--xyz OUT.xyz]`
(`--uhf`: unpaired electrons). Threads: `OMP_NUM_THREADS`. Exit status 0 done,
1 refused or failed, 2 ended without converging: the output then has
`not_converged geometry`, or `not_converged charges` and no final energy.
Never compare its total energies with DFT ones (valence electrons only); don't
use it to choose a spin state. Keys: `ES.Runtype.ECCESE.Convergence`
(`Normal`, `Tight`), `ES.Runtype.ECCESE.MaxSteps`,
`ES.Theory.SCF.ElectronicTemperature` (K), `ES.Theory.ECCESE.Solvent` (`None`,
`Water`, ..., `Custom` as in ECCE-QM) and `ES.Theory.ECCESE.Epsilon`; in the input
`solvent`, `epsilon`, `cavity_scale`, `cavity_points`. The energy difference to the gas
phase is electrostatic only (`EPCM` is the polarisation energy, not that difference).
Every run ends with the Mayer bond orders of the final structure (`BONDORDER`, the
Bond Orders panel; ctest `eccese_bond_orders`).

Builder Refine (#1616): the **Refine** button beside Clean runs a quick optimisation
of the Builder's structure, in the background. Charge: the open calculation's; without
one, the charge that follows the atoms still there (`Fragment::ownCharge`): each
structure read with a `charge:` line (a Structure Library `.mvm`, opened, imported or
put in with Add Structure) counts while all its atoms are there, plus the formal
charges of the other atoms (from SMILES); partial charges never count. A partly deleted
ion's charge is left out and the line says so (`(charge 0; the charge −2 of a partly
deleted ion was left out)`). Unpaired electrons: the calculation's multiplicity, else
the lowest the electron count allows. The `applied` line names the charge:
`Refined with GFN2-xTB (charge −2).` The Builder stays usable while it runs (the button
reads Stop meanwhile); it applies
the result as one Edit > Undo step. It is refused for a periodic structure, open
bonds or dummies, and elements the optimiser has no parameters for (ECCE-SE: above
Rn), and asks first above 300 atoms. If the structure is edited while it runs, the
result is not applied. Which program runs is declared by a code pack, not by ECCE:
the `<CodeEntry>` of its resource.xml has `quickOptimiser="ecce-se {xyz} --opt --chrg
{charge} --uhf {uhf} --xyz {out}"` (the words `{xyz}` `{out}` `{charge}` `{uhf}` are
replaced; the first word is a program in `$ECCE_HOME/bin`), `quickOptimiserName`
(shown in the tooltip) and `quickOptimiserMaxZ` (0: no limit). No installed pack
with one: the button is disabled. Script: `refine` (waits, then prints
`BUILDER: refine applied|refused|failed|cancelled|discarded MESSAGE`), `refinestate`
(`enabled=` and `tip=`), `refinecancel`.

ECCE-SE transition states (#1547): ECCE-QM's TS search, IRC, held coordinates and
scan on GFN2-xTB, with ECCE-QM's input words and output blocks (`ts_path`,
`irc_table`, `irc_geometry`, `scan_table`, `scan_geometry`, `ts_note`/`ts_warning`).
A TS from one structure is `runtype="Geometry"` (or GeoVib) with
`ES.Runtype.GeomOpt.SearchFor=Transition State` (input `runtype ts`; frequencies
always follow), plus `ES.Runtype.TS.Mode` and `ES.Runtype.TS.Follow` (`bond 1 5`);
`runtype="Transition State (Two Ends)"` takes the product picked as for ECCE-QM
(`ES.Runtype.TS.Images`, 9); `runtype="IRC"` with `ES.Runtype.IRC.MaximumStepsValue`
(0, automatic: each direction runs to a minimum, at most (5 + atoms)/step points;
a small gradient on a still-falling soft tail is finished by an optimisation whose minimum is the last point;
a number is the ceiling; the output has `irc_end forward|backward minimum|ceiling|stopped`),
`.StepSize`, `.Direction`. Held coordinates come from the Builder (Geometry), a scan
from a marked coordinate (Geometry relaxed, Energy rigid). Hessian from gradients
at every TS step up to 40 atoms (`ts_hessian_every` in the input). Exit status 1
when the stationary point has not exactly one imaginary frequency. Diels-Alder
butadiene + ethene: C-C 2.32 A, -394 cm-1 (B3LYP-D3BJ/def2-TZVP 2.24 A, -531 cm-1).
From two ends without a guess, ECCE-SE holds the bonds made or broken at values
stepped from each end towards the other, relaxes the rest (the `# path:` line names
them and the end), and starts from the top of the lower of the two paths; ends that
differ in conformation too are fine. A reacting pair more than 3.5 times its covalent
length apart at either end gives `ts_warning the ends are too far apart`: give
conformers with the reacting atoms about 3 to 3.5 A apart, or a guess. Claisen, allyl
vinyl ether from the chair-nearest conformers: chair, C1-C6 1.94 A, O3-C4 1.59 A,
-494 cm-1, 21 kcal/mol above that reactant.

ECCE-SE conformer search (#1535): `runtype="Conformer Search"`, keys
`ES.Runtype.ECCESE.ConformerWindow` (kJ/mol, 25) and
`ES.Runtype.ECCESE.ConformerStarts` (200); input words `conf_window`,
`conf_starts`, `conf_seed`. Rotations about acyclic single bonds, and the
puckering of saturated 5- to 12-membered rings (#1587: chair inverted, envelopes,
twists, boats; for rings of 8 and more every atom up or down, so cyclooctane gives
boat-chair, crown and others; `conformer_ring_shapes N` in the output); planar, fused and
bridged rings and the places of several molecules stay as given (a `#` line says so). Results:
`Props/GEOMTRACE` and `Props/CONFREL` (kcal/mol), lowest first, as for CREST; the
charges and `TE` belong to the lowest. The output's `conformer_table` has kJ/mol,
`mirror_images` (2: a pair counted as one) and populations. Read
`conformer_sampling` before calling a list complete: `random` means that not all
combinations were tried. `--xyz` writes all conformers.

ECCE-SE host and guest (#1587): a Conformer Search with
`ES.Runtype.HostGuest.Analyse` 1 (dialog box Host and Guest) makes `ai.eccese`
split the structure with `ecce-docksplit` (`ES.Runtype.Docking.LigandAtoms`, empty =
the smallest molecule; `ES.Runtype.Docking.LigandCharge`, 0) and write the input
words `guest_atoms 7-9` (1-based ranges such as `1-5,9`) and `guest_charge 0`; they
are valid only with `runtype conformers`. After the search the host (the rest of the
charge, all unpaired electrons) and the guest (closed shell) of the best conformer are
relaxed apart with the same method and solvent; a single atom gets its energy only.
The output has a `host_guest` block (`host|guest <ranges> <charge> <hartree>`) and
every conformer header `eint_kcal` and `depth_angstrom`, which the parser gives as
`Props/HGEINT` (kcal/mol) and `Props/HGDEPTH` (Angstrom, as for CREST); the Builder's
Conformers panel shows E int and Guest. Without the words the output is unchanged.
Test: `eccese_host_guest`.

ECCE-SE protonation sites (#1585): `runtype="Protonation Sites"` (input
`runtype protonate`, or `ecce-se FILE.xyz --protonate [KJ/MOL]`), key
`ES.Runtype.ECCESE.ProtonationWindow` (kJ/mol, 120; input word `prot_window`).
A proton goes on each N, O, S, P with a lone pair and each C of a pi system (one
per atom; equal sites by symmetry count once), every structure is optimised with
charge + 1, and those whose bonds changed beyond the new X-H or that lie above
the window are dropped. The calculation's charge is the one before protonation;
the structures (proton = last atom) and the results (`TE`, `MULLIKEN`) carry
charge + 1, and the import gives the new charge. Results as for the conformer
search: `Props/GEOMTRACE` and `Props/CONFREL` (kcal/mol), lowest first; the
output's `protonation_sites` block names the atom that took the proton for each
rank, then (fourth column, comma-separated) all atoms whose sites the symmetry
makes equal to it, counted once. protonation_candidates = conformer_duplicates +
conformer_above_window + conformer_bonds_changed + conformer_not_converged +
conformers_found. Test: `eccese_protonation`.

ECCE-SE tautomers (#1586): `runtype="Tautomers"` (input `runtype tautomerize`, or
`ecce-se FILE.xyz --tautomerize [KJ/MOL]`), key `ES.Runtype.ECCESE.TautomerWindow`
(kJ/mol, 120; input word `taut_window`), as `--tautomerize` of CREST. A proton goes
on each site as for protonation sites, then a hydrogen atom comes off each N, O or
S of those cations; a structure is kept if it has the heavy-atom bonds and the
charge of the molecule and a hydrogen atom on another atom than in the input
(the input form is listed too), and lies within the window. The atoms keep the
order of the input. Results as for the conformer search (`Props/GEOMTRACE`,
`Props/CONFREL`), lowest first; the output's `tautomers` block gives, for each
rank, the atom that lost the hydrogen atom and the atom that took it (`0 0`: the
form that was given). Forms that the symmetry makes equal count once.
tautomer_candidates = conformer_duplicates + conformer_above_window +
conformer_bonds_changed + conformer_not_converged + tautomer_unmoved (no hydrogen
atom moved) + conformers_found. Test: `eccese_tautomers`.

ECCE-SE solvation shell (#1588): `runtype="Solvation Shell"` (input `runtype
solvate`, or `ecce-se FILE.xyz --solvate [N] [--shell-solvent NAME]`), keys
`ES.Runtype.ECCESE.ShellSolvent` (Water, Methanol, Acetonitrile; input word
`shell_solvent`, not `solvent`, which is the implicit model) and
`ES.Runtype.ECCESE.ShellCount` (10; `nsolv`). The solute is optimised, then each
solvent molecule goes on the best of ten seeded random placements (`conf_seed`),
rough then tight optimisation of the whole cluster; a placement in which a
molecule's bonds changed is dropped. The final structure (solute first, then the
solvent molecules), `TE` and `MULLIKEN` are those of the cluster. Output:
`shell_step k energy binding` (kJ/mol against the previous cluster and a free
solvent molecule), the `solvation_shell` table, `shell_mean_binding` and the
cluster as `begin conformer 1`, stored as a one-structure `Props/GEOMTRACE` and
`Props/CONFREL` (0), which the Viewer shows. Tests: `eccese_solvation_shell`,
`launch_eccese`.

ECCE-QM speed and diagnosis (#1473; environment variables of `ecce-qm`, for
tests only): `ECCE_QM_TIMING=1` prints the wall time of each part to stderr,
`ECCE_QM_SIMD=base` uses the grid loops without AVX2, `ECCE_QM_FULL_GRID=1` keeps
the full DFT grid in every SCF cycle. If a number looks wrong, run it once with
the last two: the results must agree. `ecce-qm -v` names the loops and the grid
of each cycle; the output has `threads N`, and `hessian_note` when a frequency
run had to use finite differences.

ECCE-QM excited states (#454): add `excited_states N` (and `excited_spin
singlet|triplet|both`) to a `.qm` input and run `ecce-qm FILE`: CIS with `hf`,
TDA with every DFT method, no solvent. An open shell needs `u` in front
of the method (`ub3lyp`): one list of states, `excited_spin` ignored, orbitals
as `3b`, <S^2> as last column.
`excited_method full` (default `tda`) gives TD-HF or TD-DFT with the
de-excitations; an `excited_states_note` and no states mean an unstable ground
state. Read the
blocks `excited_states` and `excited_transitions`, or the tensors
`excitation_energy`, `oscillator_strength`, ... of `results.h5`
(`help/src/ecce-qm-files.md`). In a calculation the settings are
`ES.Theory.TDDFT.Use` (0/1), `ES.Theory.TDDFT.NStates` (per spin, 10) and
`ES.Theory.TDDFT.Spin` (`Singlets`, `Triplets`, `Singlets and triplets`), the keys
ORCA and Gaussian-16 use, and `ES.Theory.ECCEQM.ExcitedMethod`
(`Tamm-Dancoff (TDA, CIS)`, `Full (TD-DFT, TD-HF)`). An open shell also needs
`ES.Theory.ECCEQM.Unrestricted` 1; its states carry `S2=...` (TDA) or
`unrestricted` (full) as EXCISYM. The results are the properties EXCIENERGY (eV), EXCIOSC,
EXCISYM and EXCITRANS, shown in the UV/Vis Spectrum panel. The deck leaves the states
out for a restricted open shell, a solvent, IVO orbitals and IRC,
and for the fragments of a counterpoise run.

ECCE-QM lines up orbitals of equal energy and occupation with the molecule's symmetry
axes at the end of a converged run (#1495, no option; rule: docs/qm/README.md), so
their coefficients are the same from run to run and do not depend on the orientation.

ECCE-QM second SCF start (#1476): from atomic densities, a run that ends with a
small gap (below 0.40 Eh with Hartree-Fock, 0.05 + 0.3 x the fraction of exact exchange with DFT) is
started again with HOMO and LUMO turned by 45 degrees, and the lower energy is
kept. Output line `second_start gap ... Eh; a solution ... Eh (... kJ/mol) lower was
found and kept`, or `...; no lower solution found`, or `not made: ...` for a run from given orbitals; the first
is also in the run log. No line: the gap was wide. Only the first geometry of an
optimisation, scan, IRC or frequency run is checked; a run with stored orbitals
keeps their state. For a scan of a small-gap molecule, compare its last point with a
single point started from atoms. `ECCE_QM_SECOND_START=off` switches it off (`all`:
at any gap), for tests only.

ECCE-QM stability check (#1546): a converged SCF of a molecule with an atom beyond
Ar (closed shell or unrestricted, started from atoms) is checked for a lower
solution nearby and followed downhill to it. Output line `scf_stability lowest
orbital Hessian eigenvalue X Eh` (negative with `no lower solution reached`: look at
the state yourself) or `scf_stability a solution X Eh lower was found and kept; ...`.
A restricted open shell that ends far above an energy it passed says
`converged no` with a `convergence_note`: use the unrestricted method.
`ECCE_QM_STABILITY=off` switches the check off, `on` adds light molecules, for tests only.
When the ADIIS start beyond Ar ends unconverged, far above the second start's
solution, or on a saddle point, ECCE-QM also runs the start without ADIIS and keeps
the lower solution (verbose: `start without ADIIS: E = ...`); the cycles count both.
`ECCE_QM_NO_ADIIS=1` starts without ADIIS, for tests only.

ECCE-QM single atom (#797): every occupation of the valence shell is started and
the lowest kept, up to Kr. Output lines `atom_configuration 1s2 2s2 2p4` and
`atom_configurations_compared N`; `iterations` counts the final runs only. Set the
ground-state multiplicity yourself. A transition metal takes up to 15 s (def2-SVP)
or 30 s (def2-TZVP) on one thread. `ECCE_QM_ATOM_STATES=off` gives the ordinary SCF, for tests only.

**ECCE-QM meta-GGAs** (#1570): `method r2scan`, `tpss` (meta-GGAs) or `tpssh`
(meta-hybrid, 10 % exact exchange) in a `.qm` deck, with the prefix `u` or `ro` as for
the others (`ur2scan`; a bare leading `r` is part of `r2scan`, `rr2scan` is
restricted). Energy, gradient, optimisation and scans; frequencies by finite
differences of the gradient (6N runs, slow); 150 radial grid points instead of 99
unless the deck has a `grid` line; `dispersion d3bj` and
`density_fitting true` work; `excited_states` stops the run. Theory Details offers
`ES.Theory.DFT.XCFunctionals` = `r2SCAN`, `TPSS`, `TPSSh` and greys the excited-state
controls; `ai.ecceqm` drops a stale excited-state tick, `verifyinput` flags
`excited_states`, and `ECCE-QM.expt` reads the name back.

**ECCE-QM MP2** (#1570): `method mp2` (or `rmp2`; `ump2`, or `mp2` with
multiplicity above 1, for an open shell; `romp2` is refused) in a `.qm` deck, energies only:
every runtype but `energy`, `scan`, solvent, `dispersion d3bj`, `virtuals ivo`,
`excited_states`, `polarizability` and `raman` stop the run before the SCF. Frozen core is
the default (`frozen_core false` correlates all electrons); `mp2_density_fitting auto`
uses RI-MP2 for cc-pVDZ, cc-pVTZ, aug-cc-pVDZ, def2-SVP and def2-TZVP and exact integrals
otherwise (`true` makes a missing set an error, `false` always exact). A script sets
`Category` = `MP2`, `Theory` = `MP2`, `RunType` = `Energy`, and optionally
`ES.Theory.ECCEQM.MP2AllElectrons` = 1 (writes `frozen_core false`) and
`ES.Theory.ECCEQM.MP2Fitting` = 0 (writes `mp2_density_fitting false`); `ai.ecceqm` drops
a stale D3, solvent, IVO or excited-state setting and refuses another run type. Output
lines: `method mp2`, `mp2_frozen_core true|false <n>`, `mp2_density_fitting`,
`energy_scf` (Hartree-Fock), `energy_total` (the MP2 total), `energy_mp2_correlation`,
`energy_mp2`; the importer restores both settings and the properties `CORRELTN` and `EMP2`
are stored. `verifyinput` flags each refused keyword and `romp2` with an open shell.

**ECCE-QM exchange and correlation apart** (#1570): every converged ECCE-QM run
prints, after `energy_xc`, `energy_x_dft` and `energy_c_dft` (DFT only: the functional's
exchange and correlation parts at the weights it uses, so 0.75 PBE exchange for PBE0;
they add up to `energy_xc`; none for wB97X, which libxc evaluates whole) and
`energy_exchange_exact` (always, HF included: the Hartree-Fock exchange of the final
occupied orbitals at weight 1 over the full 1/r; fitted when `density_fitting true`).
`energy_exchange_hf` and `energy_xc` are unchanged. Stored as the properties `EXDFT`,
`ECDFT` and `EXEXACT` (Energies panel, Components). No input keyword; nothing to set
in a script. For one electron (H atom) the exact values are E_x = -`energy_coulomb`
and E_c = 0, so `energy_x_dft + energy_coulomb` is the functional's self-interaction
error in exchange.

**ECCE-QM range-separated hybrids**: `method cam-b3lyp`, `wb97x` or `lc-wpbe` in
a `.qm` deck (prefix `u` or `ro` as for the others). Energy, gradient, optimisation
and scans; frequencies and Raman by finite differences (slow). Memory is twice
that of B3LYP. `density_fitting true` and `dispersion d3bj` stop
the run with a message. `lc-wpbe` is libxc's `HYB_GGA_XC_LC_WPBE_WHS`; other
programs may mean the older form, a few mEh away. Theory Details offers the three
(`ES.Theory.DFT.XCFunctionals` = `CAM-B3LYP`, `wB97X`, `LC-wPBE`) and greys density
fitting and D3(BJ) for them; `ai.ecceqm` drops a stale tick, the input
checker (`verifyinput`) warns on the two, and `ECCE-QM.expt` reads the name back.
ORCA's list also has `wB97X` and `LC-BLYP`.

ECCE-QM's SCF step by step (#1199, teaching): setting `ES.Theory.ECCEQM.Trace` (0/1,
default 0; "Keep every SCF step (teaching)" in Theory Details), deck keyword `trace
true`; numbers unchanged. Properties of the last SCF: `SCFSTEPS` (hartree; a row per
step: one-electron, Coulomb, exact exchange, XC, nuclear, solvent, dispersion, total,
change, largest gradient; the first seven add up to the total), `SCFLEVELS` (hartree;
step by orbital, up to five occupied and four empty) with `SCFLEVELOCC`, and
`SCFLEVELSBETA`, `SCFLEVELOCCBETA` if unrestricted. `results.h5`: `tensors/scf_step_energy`,
`scf_step_orbital_energy`, and up to 30 basis functions `scf_step_orbital`. Panel **SCF
Process** (Properties, Orbitals; no code name); Builder script command
`scfstep <n>|play|stop|state` goes to a step, starts or stops Play, and prints the text.
`SCFEQUATIONS` (text, sentences separated by ` | `) holds the equations of the run and
the composition of its functional, all numbers from libxc (output lines `method`,
`exact_exchange`, `part <weight> <libxc id> <kind> <name>` in `scf_trace`); the panel
shows it under **Equations**, `scfstep equations [off]` opens (closes) and prints it.

ECCE-QM density fitting (#1472): setting `ES.Theory.ECCEQM.DensityFitting` (0/1,
default 0; "Density fitting" in Theory Details), deck keyword `density_fitting
true`, output line `density_fitting <set>` (and `density_fitting_note` when another
SCF solution is possible: check with an exact run; never fit stretched bonds). For the basis sets STO-3G, 3-21G, 6-31G,
6-31G*, 6-31+G*, 6-311G*, cc-pVDZ, aug-cc-pVDZ, cc-pVTZ, def2-SVP and def2-TZVP;
others stop with a message. Fitted total energies are other numbers than
exact ones: use one choice for all calculations of a reaction, scan or
counterpoise series, and compare the setting before subtracting energies. No
setting means exact.

ECCE-QM broken-symmetry singlets (#1198): setting `ES.Theory.ECCEQM.BrokenSymmetry`
(0/1, default 0; "Broken-symmetry singlet" in Theory Details, multiplicity 1 only),
deck keyword `guess_mix true` (with an unrestricted method). Output lines
`broken_symmetry <note>` (kept / none found lower / not converged), `broken_symmetry_note`
(a closed-shell optimisation that ends where a lower one exists), `s_squared` and
`s_squared_ideal`. One HOMO/LUMO pair only. Test: `qm_broken_symmetry`, `qm_broken_symmetry_deck`.

ECCE-QM effective core potentials: a `.qm` input whose `basis` comes from the
library (no `basis_data`) uses the set's own ECP, e.g. def2-SVP on I, Ag, Pt.
With `basis_data`, add a block `ecp` ... `end`: `core I 28`, then `potential
local` and `potential s|p|d|f`, each followed by `power exponent coefficient`
rows (difference potentials, as in the library's `.POT` files). The output then
has `begin core_potentials`. Every runtype works, `frequency`, `optfreq`, `ts`
(also from `reactant`/`product`), `irc` and `raman` included; the Hessian is
analytic where it is without an ECP, isotope masses reach radon.
`density_fitting` and `solvent` stop for elements beyond Kr (no fitting set, no
cavity radius), and the library has no def2 potentials for Ce to Lu. The
Calculation Editor writes the block for every basis set with an ECP, and the
input check reads it. Importing a run with `basis custom` leaves the
potentials out and says so. Format: `help/src/ecce-qm-files.md`.

ECCE-QM and relativistic basis sets: ECCE-QM has no relativistic Hamiltonian,
so `ai.ecceqm` refuses a set contracted for one (by name: x2c-*, *ZORA*,
*DKH*, *-DK, SARC*; not ANO-RCC, which works for light elements) with `ai.ecceqm warning [basis <name>]`; the Input
Checker marks the basis line and Launch stops. The deck is still written. A
mix of sets (`basis custom`) is not judged. Test: `ecceqm_relativistic_basis`.

ECCE-QM ghost centres (counterpoise): in a `.qmin` geometry block a fifth
column `ghost` after the coordinates (` O 2.91 0.0 0.0 ghost`) makes that atom
a ghost: the element's basis functions, no nucleus, no electrons. Single-point
`runtype energy` only; gradients, optimisation, frequencies, solvent, `charges`
and polarizability are refused with a message. The output's `begin atoms` block
ends such rows with `ghost`.

Counterpoise calculation (ECCE-QM and ORCA, Energy runs, structure with 2 or
more fragments): SetupParams keys `ES.Runtype.Counterpoise` (1 = on) and
`ES.Runtype.CounterpoiseOwn` (1 = also each monomer in its own basis). Fragments
come from the Builder hooks (`fragments auto`, `fragment N atoms|charge|mult`)
and are stored in the `.frag` file (`fragment_states`, `atom_fragment_list`).
`ai.ecceqm`/`ai.orca` append the monomer decks to the one input file after
`# ecce-run fragment-N[-own]` lines; `gensub` splits them off, runs them after
the complex in the same folder and appends a `begin counterpoise` energy block
to the output. Properties (Hartree, Energies panel group Counterpoise):
`EINTCP` = E_AB(AB) - sum E_X(AB), `EINTRAW` = E_AB(AB) - sum E_X(X),
`EBSSE` = EINTCP - EINTRAW (positive), and the string `CPTABLE` with kJ/mol and
kcal/mol. The raw energy and BSSE exist only with the own-basis runs.
NWChem (#178): the same `ES.Runtype.Counterpoise` key makes `ai.nwchem` write a
native `bsse` block before the `task` line (`mon fragN <atoms>`, `charge`,
`mult` per fragment; atom lists continue with `\`), one deck, no `# ecce-run`
split; NWChem runs both bases itself, so `CounterpoiseOwn` is ignored. The
geometry is written `noautosym`; NWPW is refused. Every basis block (not ECP)
gets a `bq<tag>` copy of each entry (`atom_basis.ghostBasis`); without it NWChem
stops with "gridrtunc: no basis on ghost atom?". Confirmed by a real NWChem 7.2.3
run (water dimer, B3LYP/def2-SVP). `nwchem.thermo` (File=nwch.nwout) emits
EINTCP/EINTRAW/EBSSE/CPTABLE from the complex and per-monomer own/ghost
energies, not from NWChem's "BSSE error" line, which holds only the first
monomer's term. Tests: `tests/launch/nwchem_counterpoise_test.py`,
`tests/parsers/nwchem_bsse_parse_test.py`.
**ORCA conformer search.** Run type `Conformer Search (GOAT)`: HF, DFT, the
composites, and category SE with `GFN2-xTB` or `GFN-FF` (offered for this run type
only; no basis set; needs `xtb` on the compute machine).
`ES.Runtype.Conformers.EnergyWindowKJ` is the window in kJ/mol (25; written as
`%goat MaxEn` in kcal/mol), `ES.Runtype.Conformers.Entropy` = 1 writes
`GOAT-ENTROPY`. The result is an ensemble like CREST's: `GEOMTRACE` and `CONFREL`
(kcal/mol) with one value per conformer, the lowest one last; `TE` is the energy
of the lowest. `ecce-ensemble pick` and "From the best conformers" rank by
`CONFREL`, not by position. Use a fast method: a search is hundreds of
optimisations. Help page: `orca-composite-methods`.

**ORCA composite methods.** `ES.Theory.DFT.XCFunctionals` = `HF-3c`, `B97-3c`,
`PBEh-3c`, `r2SCAN-3c` or `wB97X-3c` (category DFT) needs no basis set for any run
type; the calculation is Ready without one and a stored one is not written to the
input. A code names such methods in its `.edml`: `<OwnBasisCategory>`,
`<OwnBasisKey>` (the theory detail) and `<OwnBasisMethods>` (separated by spaces).

The Relaxed Scan panel supports ECCE-QM and ORCA stored scans:
`scan cpsingle [launch]` creates one sibling Energy calculation for all stored
geometries; `launch` requests submission through the Organizer with the copied
scan machine settings. The GUI action includes the launch request. A second
call refuses and names the existing calculation. `scan cpcolumn` refreshes and
prints `point coordinate raw_hartree cp_hartree`, or `pending` until complete.
The snapshot is stored in `ES.Runtype.CPScanGeometry` (semicolon-separated
frames of Cartesian Angstrom triples). `SCANCP`, `SCANRAW`, `SCANBSSE` are
Hartree vectors, one per stored geometry; SCANCP equals per-point EINTCP.
`ecce:scanCounterpoise` links the source to the sibling; `ecce:scanSource`
links back. The original scan properties are retained. Table columns ΔE (raw)
and ΔE (CP), the two active plot curves and CSV/PNG exports use interaction
energies referenced to the fragments at each geometry, without a further
lowest/first/largest shift; ordinary comparison scans keep their own zeros.
Test: `tests/launch/counterpoise_scan_test.py` (real ECCE-QM launch).
With stored point orbitals (PTORB/PTMO, ECCE-QM scans by default) every complex
starts from its scan point's orbitals (#1109): `guess.qmorbin` holds one set per
point after a `# ecce-point N` line, `ES.Runtype.CPScanOrbitals` is 1, and the job
script splits the file into `guess-point-00000N.qmorbin`. Without them (older
scans, `point_orbitals no`, ORCA) each point uses the code's own guess, which at a
stretched geometry can end in another electronic state. `SCANCPTOTAL` holds the
complex energies; where one differs from SCANENERGY by more than 0.1 kJ/mol, or
the job failed, the panel shows a warning and `scan cpcolumn` prints it as
`note ...`. Test: `tests/launch/counterpoise_nacl_scan_test.py`.

Point group stored with a structure (#1541): an edit in the Builder that breaks it (atoms added,
deleted, changed, or moved relative to each other) sets it to C1; moving or turning the whole
molecule keeps it, and Undo and Redo restore it. Run Find again after an edit to use the
symmetry. An edit of the symmetry-unique part (Find Irreducible) and periodic structures keep theirs.
Find Irreducible stores with the structure that it is only a part (`drawn_atoms: symmetry_unique` in the
MVM file, under `fragment_attributes:`; otherwise `whole`). A script that writes such a part by hand must write the
entry too. Gen. Molecule, Find and added atoms make it whole. Files without the entry (before 9.8) count as a
part only if the drawn atoms lack the point group and their images are bonded to them; O and H of water have
C2v themselves, so they count as whole and the editor says how many atoms it uses.
The Calculation Editor adds atoms only to such a symmetry-unique part. A whole molecule keeps its atoms
wherever it lies; when it lacks its stored point group (older calculations), the editor counts atoms and
electrons as drawn, uses C1 and warns once. Symmetry > Find in the Builder stores the group again.
A symmetry-unique part gets no input file (#1542): the editor says `Not ready: only 2 of the 3 atoms ...`
and generating one from the Organizer or a script fails with the same text. Press Gen. Molecule in the
Builder's Symmetry panel and save; the whole molecule keeps its point group.

Matching of the atoms in QST2/QST3, NEB and two-ended searches of molecules (#1541): the product gets
the order with the fewest broken and formed bonds, then the right handedness and the
shortest distances. The given order stays when it is as good, or when its extra changes
look meant (proton relay, shift between equal places). The warning under the TS Search
pickers names hydrogens that change place and says when the match is not certain; read it
before launching. Crystals are matched by distance alone.

ECCE-QM limits (#504): `ES.Theory.ECCEQM.MaxIterations` (SCF iterations, 150; deck
`maxiter`), `ES.Runtype.ECCEQM.MaxSteps` (geometry steps of Geometry, GeoVib and both TS searches,
per scan point, 100; deck `maxsteps`) and `ES.Runtype.IRC.MaximumStepsValue` (points
per direction, 0 = automatic: to a minimum, at most (5 + atoms) bohr·√amu; deck `irc_max_points`). In a CalcEd script: `details theory` (or `runtype`), then `guiw KEY N`.

ECCE-QM TS search from reactant and product (#1480): run type `Transition State
(Two Ends)`, frequencies included. The calculation's own structure is the reactant;
`ES.Runtype.NEB.Reactant`, `.Product` and the optional `.Guess` hold the URLs of the
picked calculations. ECCE renumbers product and guess onto the reactant's atom order
(an equal element order is kept unless another numbering changes fewer bonds; it is
also kept when the other changes none and it changes at most six itself, a reaction
between equal places; read the warning, `The atoms were renumbered`
or `The match is not certain`, before the launch; `ES.Runtype.KeepNumbering` = `true`, the box
`Keep my numbering` or `ts-keep on` in a CalcEd script, keeps the order in every TS search
and only compares the elements)
and stages `neb_product.xyz` and `neb_guess.xyz`. In a CalcEd script: `ts-source other`,
then `ts-pick reactant|product|guess NAME`, on a calculation without a structure; in a
workflow, a join of the two calculations with ECCE-QM (code packs: `<TwoEndsRunType>`
in the `.edml` names the run type a join gets). `ES.Runtype.TS.Images` is the number of
points on the path (3-51, 9; deck `ts_images`), not used with a guess. The deck has
`runtype ts` with `reactant` and `product` blocks and, for a guess, `geometry`;
`verifyinput` checks that all list the same atoms in the same order. Output to read:
`ts_no_barrier` (no point is higher than both ends: exit 1, Unsuccessful),
`ts_direction_overlap`, and `ts_note` or `ts_warning` on whether the imaginary mode
joins the ends; an IRC is the proof. Tests: `tests/ecceqm/two_ends_test.py`,
`tests/qm/ts_two_ends_test.py`.

ECCE-QM engine, ensembles (#1590): `runtype
refine_energy` or `refine_opt` with an `ensemble` block (`member K source_energy_kcal X`,
atom lines, ..., `end`) re-ranks or re-optimises every member in one run, optional
`refine_window` (kJ/mol on the source energies). Output to read: the lowest member's usual
output, then `begin conformer_table` (rank, Hartree, kJ/mol, kcal/mol, mirror_images,
population, source_rank) and `begin conformer K relative_kcal X` blocks; `refine_failed K
reason` for a member that was skipped, `progress refine member=k/N`. Test:
`tests/qm/refine_test.py`.
In ECCE: `runtype="Refine Ensemble (Energy)"` or `"Refine Ensemble (Geometry)"`,
optional key `ES.Runtype.ECCEQM.RefineWindow` (kJ/mol; empty keeps every member). The
members come from the staged input file `ensemble.xyz`, a multi-frame xyz whose comment
lines may carry `member K source_energy_kcal X`; ai.ecceqm copies it into the
`ensemble` block and stops with a message when it is missing or the frames differ in
their atoms. The run stores `Props/GEOMTRACE` and `Props/CONFREL` like a conformer
search (lowest first), and `TE` of the lowest member. In the Organizer, a calculation
with a stored ensemble (GEOMTRACE + CONFREL: a CREST, protomer or tautomer search) has
Follow-up Calculations > Refine Ensemble with ECCE-QM...: a `<name>_refine` calculation of
the code whose `<CodeEntry>` has `refinesEnsemble="true"`, run type Refine Ensemble
(Energy), opened in the Calculation Editor; its property `ecce:ensemblesource` links the
source and every Save stages `ensemble.xyz` (members, source energies) from it. Test hook
`refineensemble SOURCE TEMPLATE|-` (a template makes it Ready without the editor). Tests:
`tests/ecceqm/refine_input_test.py`, `tests/apps/ecceqm_refine_organizer_test.py`.

ECCE-QM scans and IRCs store the orbitals of every point (PTORB/PTMO, about
17 MB for an IRC of 20 atoms). For a lean output set `ES.Runtype.PointOrbitals`
to 0 (checkbox "Store orbitals at every point", Geometry and IRC run types):
in a CalcEd script `details runtype`, then `guiw ES.Runtype.PointOrbitals 0`.
The deck then has `point_orbitals no`; the tables, geometries and final
orbitals are still written, but the orbital panels have nothing per point.
Test: `tests/qm/point_orbitals_test.py`, `tests/qm/localise_deck_test.py`.
An orbital drawn in 3-D is drawn again at each point clicked (in a hidden MOs
panel when it is shown again; after Play, where it stops); with none drawn a
click draws nothing (#1217). Builder script: `mopick N`, `moshow 0|1`,
`mosurf` (surface, grid numbers, count of draws), `scanplayopt|ircplayopt play
on|off`. Test: `tests/apps/ecceqm_point_orbitals_test.py`.
Gaussian 16 scan CP and CP-corrected optimisation are not implemented.
Gaussian 16 Energy runs use `ES.Runtype.Counterpoise=1`: `ai.gauss16` writes
native `Counterpoise=N`, consecutive `(Fragment=n)` atom tags and the complex
then fragment charge/multiplicity pairs. Stored fragment IDs are mapped in
first-atom order. `ES.Runtype.CounterpoiseOwn` is unused for Gaussian 16;
`EINTCP`, `EINTRAW`, `EBSSE` and `CPTABLE` are always read from its native
counterpoise summary in the one job. `EINTCP` is the corrected interaction
energy; `ECPTOTAL` is Gaussian's "Counterpoise corrected energy" (the corrected
total), shown in the Energies panel's Counterpoise group. `TE`, `ESCF` and the
orbitals are those of the full complex in its own basis (the job's first SCF):
the descriptor's counterpoise block opens at the first fragment step, so no
fragment energy or orbital set replaces them. NBO (`UseNBO`) is left out of a
counterpoise input with an `ai.gauss16 note [Counterpoise=]` in Verify, since
Gaussian stops in l607 on the ghost-atom fragments (#1574); `verifyinput -c
Gaussian-16` accepts the per-fragment charge pairs and `(Fragment=n)` tags,
reports GOOD/UNSURE `fragments` and UNSURE `counterpoise` for NBO on such a
route. See
`docs/claude/codereg/counterpoise-job-and-properties-1091.md`.

Property views (which panel shows what) depend on what is stored in `Props/`;
see "Properties". Analysis views: the MO diagram (experimental; check it
against a textbook diagram; the text under it gives the MO bond order of a
homonuclear diatomic), Density Map, ELF/LOL/NCI,
deformation density and Fukui functions (Surfaces panel), localised orbitals,
density of states and OPDOS, dipole moment, Compare Energies, Energy Calculator,
thermochemistry, spectra and band matching, MD speeds and diffusion, MD
Analysis. Each has a help page named in `help/src/index.md`.

The Speed Distribution panel gets at least half the panel's height: a small
table (gas, mean, rms, v_p, the Maxwell-Boltzmann value in brackets) replaces
the sentences, the legend has one entry per gas ("Ar", with runs compared
"Ar (ar-gas-300K)") and one note ("dots: simulation; line: Maxwell-Boltzmann at
300 K"), v_p, mean and rms are short ticks on the speed axis in the gas's colour
(named by the tooltip), and the axis ends where the Maxwell-Boltzmann curves
have fallen to 2 % of the tallest peak (the tail stays in the CSV). Builder scene
hooks: `mdcsv`, `mdcompare`/`comparewith`, `mdfit`, `mdloglog`, and `mdplot
speed|msd`, which prints the curves (`~` before a dashed one), the line labels
the last paint drew (none for the ticks), the text above the plot, the legend
entries with the note (`note:`), and the panel and plot sizes, the axis end and
the number of ticks, `|`-separated (`tests/apps/md_analysis_panels_test.py`).

The Density Profile panel shows only its mode and atoms, the **Options**
button, the orbital list and the plot; quantity, orbital set, spin, axes and
**Show all** are under **Options**. Builder scene hooks (`dp*`, as in
`tests/apps/densityprofile_panel_test.py`) set these controls whether or not
Options is open; `dpmore 1` opens it (for a screenshot) and `dplayout W` prints
which controls are visible, with rectangles, at panel width W (`visible mode,from,to,options,list,plot`).
A click on a curve marks that place in the 3-D view (switch `DensityProfileMarker`: a ball on
the line, or a see-through sphere about the atom); `dpmark CURVE INDEX` does the same by
script (zero-based), `dpmark off` removes it, and `dpstate` prints `marker 0|1 x y z radius`.

The Density of States (OPDOS) panel shows the A and B rows (**Use selection**
under each), **Options**, **Open in window...** and the plots; Width, Shape,
Sticks, Integrated OPDOS, Occupied only, From/To, Reset and the exports are under
**Options**. An atom given to one group is removed from the other (the group
just set wins; the status line names the atoms moved, and an empty group is
reported there, not refused). Builder scene hooks (`opdos*`, test
`tests/apps/opdos_panel_test.py`): `opdosatoms "A" "B" [A|B]` (the named group
keeps an atom in both, default A), `opdosmore 0|1` (Options), `opdoslayout W`
(`visible ...` at panel width W, fails if clipped), `opdoswindow` (opens both
plots in the resizable window; `opdosstate` then prints `window_open`,
`window_plots`, `window_curves`, `window_intcurves`, `window_int_shown`),
`opdoswinshot NAME` (picture of that window) and `opdoswinclose`.

The Density Map has a **Fill** tick under **Options** (default off, remembered
in `wxbuilder.ini`): it colours the plane between the contour lines on a log
scale from the outermost level, two signs blue/orange for an orbital, viridis
for a density, with a colour bar in the key. Scene hook `dmfill on|off` sets it
(`dmstate` prints `fill 0|1`); `dmpng` and **Export .png...** draw the picture
as the panel shows it (test: `tests/apps/densitymap_fill_test.py`).
The map is sampled finer near the nuclei (up to 8 times; #532), at every
resolution but the coarse one of zooming and stepping: `dmstate`'s range is that
of all points, the CSV export and `densityplane --csv` hold the grid only.
With **One orbital** chosen, **Show each orbital in 3-D** (under **Options**,
default on, remembered in `wxbuilder.ini`) also draws the map's orbital as a
surface through the MOs panel, which may be closed, and selects its row (#1217).
The MOs panel's composition box reads `By atom: F1 80.8%   H1 19.2%` then `By shell: ...` (Mulliken); take an atom's share from the By atom line, since By shell gathers small parts under `other`.
Scene hooks: `dmshow 0|1|2` (total density, one orbital, the degenerate sum),
`dmstep N...` (MO numbers stepped to without a pause), `dmspin alpha|beta`,
`dm3d on|off` (the tick), `dmpoint` (the panels rebuilt as for another scan or
IRC point; the selected orbital is kept); then `mowait done` and `mosurf <name>` as for the MOs
panel. `dmstate` prints `draw3d 0|1`, `mo N alpha|beta`, `maps N` (maps
computed so far) and `why3d` (why the last step drew nothing in 3-D: a panel is
playing, or the MOs panel is set to a surface or to localised orbitals; those
are left alone). `dmperp` presses **Show the perpendicular plane**, offered under the
map when the orbital is zero in the whole plane (a nodal plane); `dmstate` prints
`perpbutton 0|1`, `status` (the message) and `defining` (the atoms the plane
was picked through, drawn with a ring and a bold name; off-plane atoms show their
distance from the plane). For a linear molecule the plane
through A-B is the molecular-axis plane turned 90 degrees (#511). A step never opens a dialog. `densitymap` sets the map only. Above 20 atoms a step gives a
coarse map until `dmrefine` or a short rest. Test: `tests/apps/densitymap_3d_test.py`.
A molecule more than twice as long as wide fills the panel: its long axis runs
along the panel's longer side, the key goes under the map in an upright panel,
and atom names that would collide are left out (#1433). `densitymap_shot CALC
OUT.png --size W H [--fill] [--layout]` draws the same picture without the Builder;
`--layout` prints the frame, tick, key and label rectangles (test `densitymap_long`).
The panel has one **Reset** button (next to **Options**): whole plane, offset 0,
greyed out at the defaults; scene hook `dmreset` presses it (`dmzoomreset` resets
the zoom only, as the double-click does; `dmstate` prints `resetbutton 0|1`).
The Offset row sits under **Options**; `dmlayout W` also reports `optionsrow`,
`resetrow` (`mo` when on the MO line) and `offsetrow shown|hidden`.

## How to do things

For each task: what the user does in the GUI, and what you run.

**Bond a pi ligand.** User: Metal-π bond kind, click the metal, then one atom of the
ligand; the flat ring, the open chain (allyl, s-cis butadiene) or else the C=C of that
atom is bonded (`Fragment::bondPiLigand`, #327). Several picked atoms: exactly those.
Flat rings have three to eight atoms; a chain twisted by more than 25 degrees, or an
enone, binds its C=C only. For COD and NBD pick the four C=C carbons (eta4).
The pi ligands are in `data/client/StructureLibrary/Inorganic/Ligands`, pi carbons
first, no nubs, the charge only in the comment line: Cyclopentadienyl,
Pentamethylcyclopentadienyl, Indenyl, Benzene, Hexamethylbenzene, p_Cymene, Tropylium,
Cyclooctatetraenide, Allyl, Butadiene, Cyclooctadiene, Norbornadiene,
Dibenzylideneacetone, Ethene, Acetylene, Diphenylacetylene, 2_Butyne. The metal is placed
2.05 A from ring and chain carbons, 2.08 A from six- and seven-rings, 2.11 A from a lone C=C (iron; other metals by the
covalent radius), and Clean keeps these lengths (`metalPiLength`). A new one goes into
`tests/structlib/pi_ligand_check.py` too.

**Find a structure in the library.** User: **Search all libraries** above the
list of the Structure Library panel (name, folder, or start of the formula, or a
short name such as acac, bipy, en, Cp, DMSO; all words must match; #327). You: search the files under
`data/client/StructureLibrary`, or in `ECCE_BUILDER_SCRIPT` `libsearch TEXT`,
which prints `BUILDER: libsearch "TEXT" rows=N` and one `BUILDER: libsearch row
Name  Formula  (Folder)` per structure; `library FOLDER NAME` then selects it.
A new library file must pass `tests/structlib/library_check.py`;
`tests/structlib/assign_orders.py -w FILE` sets its bond orders.

**Replace a terminal group by a library structure.** User: select the bond
that joins the group (or the group's first atom) and the structure in the
Structure Library, then **Tools > Replace Group... > From the Structure
Library...**; with several hydrogens a list by atom name asks which one the
bond replaces (default: the only one, else the first on a carbon). The new piece
keeps its geometry, takes the bond length of the two elements and is turned to
the least crowded position; one undo step (#866). You: `ECCE_BUILDER_SCRIPT`
`library FOLDER NAME`, then `replacegrouplib [N]` (N the library atom from 1,
a hydrogen), which prints `BUILDER: replacegrouplib: done|refused: WHY`.
Test: `tests/apps/builder_smiles_test.py`.

**Replace a terminal group by a part of another calculation.** User: select
the group as above, then **Tools > Replace Group... > From Another
Calculation...**: choose the calculation in the tree (its last geometry is
drawn), click or type the hydrogen or the first atom of the end group to leave
out, OK. The rest of that molecule is joined there, same placement and one undo
step; a charge, unpaired electrons or a cut double bond give a warning (#866).
You: `ECCE_BUILDER_SCRIPT` `replacegroupcalc URL ATOM` (ATOM `H5` or `5`), which
prints `BUILDER: replacegroupcalc: done|refused: WHY` and any warning as
`BUILDER: replacegroupcalc note: ...`. Test: `tests/apps/builder_smiles_test.py`.

**Build or import a structure.** User: the Builder, a structure file or the Structure Library (`importing-a-structure`); a calculation
from a finished output: **File > Import Calculation from Output File...**
(`importing-a-calculation`), or right-click a recognised output file in a
listed folder (local or SSH): **Import as Calculation...** (it records the
host:path in the annotation); on an old run folder with a `submit__` script it
imports the folder's output (the newest if several, and says so). An ECCE-QM import keeps the run's settings
(run type, D3(BJ), solvent, charges, Raman, IVO; the IRC and TS options from
`<name>.qmin` beside the `.qmout`), so it can be an `ecce-series` template. An
imported IRC holds the last point of the path as its structure: put the
transition state back before running a copy. You: write `.xyz` files with charge and
multiplicity in the comment line as `charge=-1 mult=2`.

**Set up one calculation.** User: select a project, File > New, choose the
code, then Builder (structure) and Calculation Editor (theory, basis, run
type, Theory Details); `first-calculation` leads to a short walkthrough
per code, `calculation-steps` explains every field, `input-and-output` the files. You
cannot do this step; ask the user to make a template calculation. The input
is generated when the calculation reaches Ready; check it in `Inputs/`.

**Launch.** User: Run Mgmt > Launch Selected (`launch-selected`) or the
Launcher. You: after the user's yes, `ecce-launch [on=MACHINE] [profile=NAME]
[queue=QUEUE] [wall=H:MM] [procs=N] <calculation>...`.

**A series or a batch.** User: select calculations in the table, Tools >
New Calculations in Another Code... (or the table's right-click New Calculations in
Another Code... with several rows selected; `new-series`): the first new
calculation opens in the Calculation Editor, then "Make the Others" copies
its setup to the rest, each with its source's final geometry, charge and
multiplicity (the same code as `ecce-series`; test hooks `anothercode`,
`anothercodefinish`). The first one, and a workflow step made from a step of another
code, takes over the implicit solvent between ECCE-SE, ECCE-QM, ORCA, Gaussian 16, xTB
and CREST (`SolventCarry`); a sentence says when the other code lacks it. A solvent given
by its dielectric constant goes only to ECCE-SE and ECCE-QM. For a list of
structures or xyz files: Tools > Batch Add from SMILES (`batch-from-smiles`). You:
`ecce-series [basis=Hg:def2-tzvpp,*:6-31++g**] [set=KEY:VALUE]... <template> <folder> <file.xyz>...` makes one Ready calculation
per structure with the template's setup; `set=` (repeatable) replaces a setting the template stores
(SetupParams key, e.g. `set=ES.Runtype.GeomOpt.InitialHessian:Calculate`, `set=ES.Theory.SCF.MemorySize:4`
in GB per core) before the deck is written, and marks it enabled as the editor's `detail` does; a key
the template does not store makes nothing (exit 1, the line lists its keys). Test: `series_cli`; `ecce-batch-smiles` does the
SMILES table; then `ecce-launch` the Ready calculations. A different run
type needs a different template.

**Check a result.** See "Checking a result". Read `.ecce-meta`, the run log,
the output, `Props/`.

**Fetch files** the run directory holds and ECCE did not copy back (ORCA
`.hess`, cube files, PDOS): `ecce-fetch`.

**Rerun.** User: a calculation's right-click menu, **Duplicate** (a copy; when the calculation changed the geometry the menu item asks: **Starting Structure** or **Last Geometry**; `ecce-rerun` and the Results box never ask and take the starting structure), or **Run Control > Reset for Rerun** (the calculation itself), then Launch.
You: `ecce-rerun <calc>` (an identical copy) or `ecce-rerun --last-geometry`
(continue from the last geometry).

**Terminate.** User: Run Mgmt > Terminate Calculation... or Terminate
Selected.... You: `ecce-terminate <calc>`. A user cancel gives Killed.

**Reconnect** (state Waiting for Login, Running?, or after a restart): Run
Mgmt > Reconnect Selected..., or `ecce-reconnect <calc>`.
It refuses, and keeps the stored results, when the run folder is gone or now
holds another job's files; "can't tell" in its answer means a run folder of an
older ECCE, so check there that the files are this job's.

**Re-parse outputs.** After a parser fix, or when fewer properties show
than the output contains: **Run Mgmt > Re-Parse Outputs** (`reparse-outputs`),
which needs no login, or `ecce-reparse <calc>...` (see below).

**Workflows and recipes.** User: build a workflow from calculations
(`workflows`), or Apply Recipe (`recipes`). Launch Ready Steps starts what
can start. `ecce-workflow` is the command.

**QSAR.** Tools > QSAR... (help `qsar`): one window per folder with Table,
PCA and PLS tabs; commands `ecce-qsar table`, `pca` and `pls`. PCA and PLS
headings are words (Component 1, Variance explained (%), Cumulative ..., Importance in the model (VIP)).
The Table tab's header tooltips and **Key...** explain each current column;
**Copy All** copies the key. `ecce-qsar table --describe` prints all built-in
column definitions, or the current columns when given calculation paths or
`--from-csv FILE`. Add `--json` for `columns` objects (`name`, `description`,
`unit`, `group`, `reference`), or `--csv FILE` for a definition table.
`--key-csv FILE` writes names and formatted key text alongside a normal table.
Measured/user columns identify their input filename (or pasted text);
older stored values without provenance say `unknown source (not recorded)`.
Definitions and the checked help key come from `scripts/ecce_qsar_chem.py`.
`ecce-qsar table` also gives MOE-named `a_IC`, `a_ICM`, `zagreb`, `chi*_C`,
`VAdjMa/Eq`, `VDistMa/Eq` (equal to MOE on the course table). PCA components
are sign-fixed (largest loading positive); a column with a missing value is
dropped, not imputed. `tests/qsar/sklearn_test.py` checks PCA/PLS against
scikit-learn.
QSAR Analysis defaults to unit variance (autoscaling); full scaling names and
transformation tooltips explain the choices. Its report gives variance and
prediction percentages, measured-unit errors and warnings for weak validation
or small samples, with omissions grouped by reason. The Components grid holds
all computed component statistics; Ctrl+C copies selected cells as TSV and
Copy table copies the whole grid with headers. Molecule points have hover
numbers; clicking one selects its molecule in the QSAR window's Table tab. The
Variance plot (second page beside each result plot) shows component and
cumulative explained variance. PLS adds a sorted VIP grid
with descriptor descriptions (VIP > 1: more important than average).
Save Results writes the displayed `analysis_components.csv`,
`analysis_summary.txt` and PLS `analysis_vip.csv` alongside the existing numeric
files and saved model. CLI text uses the same presentation; JSON is unchanged.
In the QSAR window every results grid has a Copy table button and Ctrl+C.
The `qsarpca` and `qsarpls` test hooks accept `[png [width height]]` after the
usual model arguments, save screenshots of the report, grids and variance
plot, and verify real clipboard, hover and click paths (`QsarWindow::verifyPresentation`). Their output directory
contains `presentation.tsv`, `selection.tsv`, `hover.txt` and
`presentation-check.txt` for script assertions. The check file also records
painted axis labels as `plot-x`, `plot-y` and `scree-y`; all use enclosing
1–2–5 tick ranges, with equal ranges on the observed/predicted axes.

**Vina ligand.** A script sets the ligand by sending the detail
`ES.Runtype.Docking.LigandAtoms` (1-based atom range such as `10-15`); in
Runtype Details the *Ligand molecule* list fills that key from the structure's
residues (the editor writes them to `<dialog out file>.molecules`, one
`label<TAB>range` per line, likely ligand first) and an empty key defaults to
the first. The key can still be typed. The same ranking and range formatter
are `LigandSelect::ligandCandidates`/`atomRangeString` (`include/tdat/LigandSelect.H`).
In the Organizer's editor tab Runtype Details opens in the Set-up area (`setup runtype`; `setup info` reports `ligandpick=N`, the candidates listed, and `setup set ES.Runtype.Docking.LigandAtoms 10-15` sets the key); the standalone editor runs the Python dialog. `ECCE_VINA_TRACE=1` makes the Python dialog print how it chose the default (`VINADLG:` lines on the editor's stderr).

**Local file chooser (#342).** Builder File > Open... and Add Structure > From This
Computer... use the platform's file dialog (`ecceLocalFile`,
`include/wxgui/LocalFileDialog.H`, last folder per use in
`LocalFileDialog.ini`); "From a Remote Machine..." keeps ECCE's dialog for
registered machines and data servers. A native dialog cannot be driven, so
`ECCE_TEST_LOCAL_FILE=<path>` makes the chooser return that path without
showing (stderr `LOCALFILE: <key> -> <path>`); Builder script
`menu File|From This Computer...` then reads it. `ECCE_TEST_OPEN` drives
the remote item. Test: `tests/apps/local_file_test.py`.

**Structures from databases (#959).** `ecce-fetch-structure` searches and
downloads from the Protein Data Bank (`pdb`) and the Crystallography Open
Database (`cod`), one structure per call:

    ecce-fetch-structure search pdb|cod [TEXT] [--formula C10H10Fe] [--elements Na,Cl [--only]] [--limit N] [--json] [--out FILE]
    ecce-fetch-structure get pdb|cod ID [--assembly N] [--out FILE | --dir DIR] [--json]

TEXT is a name, words or an identifier. `--formula` in the PDB is a ligand's;
`--elements` is COD only. `search --json` gives `total` (-1: more than shown,
number unknown) and `results` (`id`, `title`, `citation`, `year`, `coordinates`,
and `method`, `resolution`, `assemblies` for the PDB or `formula`, `space_group`
for the COD); `get --json` gives `file`, `citation`, `licence`, `page`. The file
is mmCIF (PDB) or CIF (COD) with source, citation and licence as comments at the
top; pass the citation on to the user. Exit codes: 0 done, 1 wrong arguments,
2 nothing found, 3 no connection, 4 service error, 5 time limit (`--timeout`,
60 s), 6 file not written. The proxy is the one of `https_proxy` or the system.
Do not loop over many entries: the databases have their own bulk downloads.
In the Builder: File > Add Structure > From a Database...; script `fetchdlg
open|source pdb/cod|by text/formula/elements/only|search WORDS|select ID|assembly
N|get|stop|state|close` (a search runs beside the program: `wait`, then `state`,
until `busy=0`). Tests: `fetch_structure`, `apps_fetch_dialog`;
`tests/fetch/fetch_test.py --live` asks the real services.

**Vina scoring (#1278).** Theory Details key `ES.Theory.Vina.Scoring`,
`vina` (default) or `vinardo` (`setup set ES.Theory.Vina.Scoring vinardo`).
ai.vina writes `scoring = vinardo` only for vinardo; on a Vina without
`--scoring` (before 1.2) the job script drops that line and writes an
`ECCE warning:` line to the output, so the run scores with vina.

**Docking set-up (#1298).** Organizer New > Docking (Vina) opens a dialog with a
Receptor and a Ligand picker (the project's structures, with thumbnails; no typed
paths) and one summary line, `Receptor 1IEP (4,538 atoms, 2 chains) - Ligand
benzoate (14 atoms, net charge -1)`, the charge being the one ecce-pdbqt derives (or
"cannot be decided: why"). Create makes a Vina calculation holding the receptor with
the ligand appended 5 A past its +x face, sets `ES.Runtype.Docking.LigandAtoms` and
opens the Builder with the ligand selected (the Builder selects the stored Ligand atoms of any docking calculation it opens). Script: `ECCE_TEST_ORGANIZER` command `dockset <receptor-url>
<ligand-url> [name]` answers `ok url=... ligandatoms=... summary=...`. Code:
`DockSetup` (tdat), `DockSetupCalc` (dsm); test `dock_setup`.

A ligand with no residue of its own -- one built from SMILES, as a docking series
makes -- is given a residue named `LIG`, numbered past the receptor's last, by both
set-up and the Builder's add-structure path. A ligand that came from a file keeps
the residues it brought. Without it the ligand is nameless in the pose contacts and
in any PDB written from the structure, and deleting one of its atoms asserts in a
fragment that has residues at all (`DockSetup::nameLigandResidue`).

**A second docking in one project (#1450).** The Name box offers the first free
name in the folder (`docking`, then `docking-2`, `docking-3`, ... as the stored
structures are numbered), and a name already used by anything in the folder
disables Create and is named on the summary line: `DockSetupCalc::create`
refuses such a name, and before 9.7 it did so after the dialog had closed,
leaving the structures Open File... had stored and no calculation. If a Create
still fails, the reason now comes in a message box, the Organizer tree is
refreshed, and the structures are kept (they are the split receptor and ligand,
and the next try needs them). Script: `docksetup name <text>` types a name and
answers like `docksetup info` (`... ok=<0|1> ratoms=<N> name=<text>`; `info`
reports `name=` too). Test `apps_dock_setup_name`.

**What a small-molecule CIF leaves open (#595).** The altLoc argument of
`Fragment::restoreCIF` carries `CifIO::read`'s options for such a file, words
`key=value`: `disorder=A:2,B:1` keeps disorder group 2 of assembly A and 1 of B
(`.:2` when the file names no assembly, plain `2` for every assembly that has
it). Default: the group of the highest occupancy. An unknown group or option is
an error, and the messages (`CifIO::takeWarnings()`) name what was kept.
`CifIO::choices()` lists what there is to choose. The Builder asks with
`WxCifPrompt::askIfNeeded`; a Builder script gets no window: `import FILE
disorder=A:2` answers it, and `ECCE_CIF_OPTIONS="disorder=A:2"` answers for
`ecce FILE`. D and T in a CIF become H, with a message (`TAtm`'s mass is
neither saved nor written to an input, so there is no isotope to keep).
A fractional coordinate with three or more decimals that is 1/3, 2/3, 1/6 or 5/6
rounded or cut off (0.3333, 0.66666) is read as the exact fraction, with a
message (#1525); one with an uncertainty in brackets is not. Coordinates read
back can therefore differ from the file's in its last digit.
Partly occupied sites (several elements on one position, or total occupancy
below 0.99): `arrangement=K` (1 = lowest) builds an ordered cell of up to 8 unit
cells, ranked by a point-charge Ewald energy (`CifOrder`, no wx;
`CifIO::Choices::orderings` lists up to 5 arrangements and `orderNote` says
how they were ranked or why there are none). Charges: `_atom_type_oxidation_number`,
else the type symbol (`Na1+`); without a charge for every species, or with equal
charges on one site, like species are spread evenly (no unit). More than 20000
arrangements: 300 seeded random starts. Disorder-group sites and files with only
a space-group name are not ordered. Script: `import FILE arrangement=2`
(combine with `disorder=...`); the Builder message names the cell, K and the
energy above the lowest. Tests: `cif_order` (Madelung constants of NaCl and
CsCl, small cells), `cif_choices`.
Oxygen atoms without hydrogens: `hydrogens=h2o` (or `oh`) completes every oxygen
that has no hydrogen and no bond to a non-metal, `hydrogens=OW:h2o,O5:oh` only
those sites (`none` leaves a site). `@3:h2o` names the site in row 3 of the
file's atom list; if its copies have valences on both sides of 0.65, `@3.1` is
those below and `@3.2` the others. A label that fits several of these is refused
with the list of ids (`CifIO::Choices::bare[].ids`). The ids and valences depend
on `disorder=` and `arrangement=`: `CifIO::bareOxygens(in, options, choices)`
gives them for the structure those options build. Without the option nothing is added and a
message gives the number of atoms, the sites and the valence the metals give them
(bond-valence sum: water near 0 to 0.5, hydroxide near 1; 1.3 or more, or over
four metals, is an oxide ion and is not offered). `CifIO::Choices::bare` lists
them. An oxygen with one bond of valence 1.1 or more, for the highest common
oxidation state of the metal, is an oxo ligand (chromate, vanadyl, orthovanadate, uranyl) and is
not offered; a very short M-OH, such as Re-OH below 1.93 A, is then missed. No hydrogens are added, and a message (`Choices::doubts`) says why,
if the oxygen or an atom next to it is partly occupied or on a mixed position (an
ordered cell or a chosen disorder group settles that), if another oxygen is
within 2.2 A, or if a metal next to it has no bond-valence parameter. The hydrogens (O-H 0.96 A, H-O-H 104.5 degrees) point to the nearest
acceptors at 2.5 to 3.2 A, images included, at least 1.5 A from other atoms
(`CifWater`, no wx); they are a starting geometry, so optimise them. An oxygen
without room gets none and is counted in a message. Every CIF import also checks
the bonds, those to neighbouring cells included, and names C atoms with too few,
H atoms without a neighbour, and H, C, N, O and F atoms with too many.
Tests: `cif_choices`, `cif_water` (gypsum against its neutron structure).

**PDBx/mmCIF (#1415).** `.cif` carries two formats. `Fragment::restoreCIF` picks
by content, not by extension: `MmcifIO::isMmcif` (an `_atom_site.` loop) sends a
PDBx/mmCIF through `MmcifIO::toPdb` and `restorePDB`, anything else to `CifIO`.
The converted records keep the entry's own numbering, chains, TER positions,
altLocs and ATOM/HETATM groups -- for every entry the RCSB publishes in both
formats they are the entry's PDB file, record for record (test `mmcif`,
fixtures `tests/fixtures/mmcif/`). The model/altLoc/chain arguments of
`restoreCIF` are the `restorePDB` ones and apply to mmCIF only; an mmCIF
ensemble gets MODEL/ENDMDL, and the Builder asks for them with the same "ECCE
PDB Reader" prompt it uses for a PDB (`WxPDBPrompt::askIfNeeded`, the one copy
of that question) -- without it every alternate-conformation atom is dropped
silently. ECCE has no mmCIF writer, so such a document reports
`canSaveInPlace() == false` and File > Save asks for a new name, as it does for
a PDB with records ECCE cannot write. The loop is read as a stream of values:
blank lines, comments and rows wrapped over several lines are legal and cost no
atoms, and a row short of values is an error rather than a short structure. Chains with ids longer than one character (large
assemblies) are mapped onto free single characters rather than merged. No unit
cell is written: an X-ray protein must not become a periodic crystal.

**Open File... in Docking set-up (#1399).** Each picker has an Open File... button
(config keys `DockSetupReceptor`/`DockSetupLigand`, the platform file chooser). The
file is read by `FragUtil::load`, the same reader as Builder File > Open (so .pdb .ent
.xyz .cif .mvm .car .gro .sdf .mol .mol2 .pdbqt and the Open Babel formats), stored in the
folder as a structure named after the file (-2, -3 if taken) and selected; a failure
is written on the summary line. A PDB opened from the Receptor button that holds a
protein and a ligand asks "Use them as receptor and ligand?": Yes stores
`<stem>-receptor` and `<stem>-ligand` (split by `DockSplit`, as ai.vina does), No
stores the whole file as receptor. A `.cif` that is a PDBx/mmCIF is written to a
temporary PDB file first (#1415), so the split, the alternate-conformation count
and the residues work from it as they do for the entry's own PDB file. Script,
while the dialog is up (the dialog is
modal; these lines still run): `ECCE_TEST_ORGANIZER` commands `docksetup show <folder-url>`,
`docksetup file <path>` (the next pick, via `ECCE_TEST_LOCAL_FILE`), `docksetup open
receptor|ligand`, `docksetup split yes|no` (the question), `docksetup info` ->
`receptor=<name> ligand=<name> items=<N> ok=<0|1> ratoms=<N> name=<text>` (ok =
Create enabled); end it with
`answer cancel`. Cancel removes again every structure Open File... stored, so a
run that ends in `answer cancel` leaves the project as it found it (#1416), and
`items` does not grow when the same file is opened twice: a file already opened
is reused, keyed on its path, size and modification time and on the answer given
to the split question. Create keeps them all. Test `apps_dock_setup_open`.

**Unplaced search box (#1386).** Docking set-up stores
`ES.Runtype.Vina.BoxUnplaced=1` (undeclared in the run-type dialog); while it is 1
and `BoxAuto` is on, `ai.vina` prints `ai.vina warning [BoxAuto]: the search box
has not been placed...`, shown in Verify. The Builder's Docking Box Around
Selection sets it to 0. Not a gate; `vina.launchpp` still checks at Launch.
The box keys and the ligand are carried into the editor whatever state it
opens in, and they replace what that branch read from the old deck, so a box
placed in the Builder on a saved calculation is still there when the editor
opens to save it (#1410, #1471).  The Builder places a box only in a
calculation that has not been submitted; on a finished run it refuses and
says so, and `vinaboxinfo` then reports the automatic box (`auto=1`); an open Runtype Details
panel is rebuilt on the new values and the Notes row is rewritten. The
editor's `guivalue <key>` prints what it holds, which is the check.
Both say why the ligand is parked beside the receptor: set aside on purpose
so the structures do not overlap, its present position meaningless, and Vina
searching for it inside the box once one is placed (#1420).
The Set-up area's Notes panel says the same thing without being asked, so a
user who never presses Verify still sees it; `ECCE_CALCED_SCRIPT notes`
reports that panel as `CALCED: notes shown=N text=...`.
The row wraps the note to its own width and takes the height it needs, at any
window width (#1445). `ECCE_CALCED_SCRIPT` commands: `notetext TEXT` adds a note,
`width N` resizes the window (in a tab, the editor's pane), `notesize` prints the text, label, row and window
sizes (`CALCED: notesize ...`). Test `apps_calced_notes_row`.
Test `dock_vina_boxmark`.

**Add Structure to a Vina calculation (#1297).** File > Add Structure from
File (and the Builder script's `import FILE`, `ECCE_TEST_IMPORT`) on a
calculation whose code is Vina and which already holds atoms moves the added
atoms just past the receptor's +x face (5 A gap, centred on it in y and z),
sets `ES.Runtype.Docking.LigandAtoms` to them, leaves them selected and frames
the view, as one undoable Translate. Any other code is unchanged. The Builder
script's `vinaligandinfo` prints `ligandatoms=<stored|-> selected=<ranges|->
natoms=N receptor <lo xyz hi xyz> ligand <lo xyz hi xyz>` (the "ligand" box is
the selected atoms); test: `tests/apps/vina_add_ligand_test.py`.
**PDB SITE records (#1320).** A structure read from a PDB file keeps the file's
own `SITE` records (`Fragment::sites()`, a name and its residues; the
continuation lines of one site join it, and `REMARK 800`'s prose is not kept),
and they survive the MVM round trip, so a stored calculation still knows them.
A pocket whose lining covers at least half of a site's residues, two at the
least, is named by that site (`Pocket::site`, `siteFraction`) and ranked ahead
of the detector's own order -- the depositor's answer beats a detector that puts
the real site first only about 40% of the time. `Options::useSites` (default
true), `siteOverlap` and `siteResidues` control it; with `useSites` false
nothing is named and the old order stands. `ecce-pockets` prints a `SITE
records:` line and `SITE <name>: N% of its residues line pocket #k`; the picker
labels such a row `SITE AC7: ...` and says so in its heading. Test:
`pocketfinder` (`tests/dock/pocketfinder_test.C`, over 1IEP's eight sites).

**Binding pockets (#1320).** Builder > Tools > Find Binding Pockets opens the
pocket picker (`PocketPicker.C`, owned by Builder; `Builder::showPocketPicker`
is the one entry for every route). It runs the LIGSITE-style detector
(`src/dock/PocketFinder.C`; the `ecce-pockets <file.pdb>` command is the same
code) on a copy in another thread (progress bar after 0.5 s), lists the top 5
(max 10) pockets in the detector's order with volume, enclosure and lining
residues, preselects #1 and applies nothing (the selected pocket is drawn as magenta
grid points in a see-through sphere, only the lining residues facing the cavity are selected in the viewer (the
`kFacingMax` = 14 touching most pocket points, plus any residue with an N or O within
`kFacingPolar` = 3.5 A of a ligand N or O whatever its rank -- a heavy-atom contact, not a
hydrogen bond, since the structures carry no hydrogens, and it names no interaction type;
with no ligand in the file the cap alone applies -- `LiningResidue::facing`; the listed
lining and `lining <n>` counts stay the full lining; `ecce-pockets` marks them `*`
with the contact count), the
camera frames it with 10 A around; pockets sharing at least half their grid points with
a better one are dropped, amino acids lead the lining list, ions follow): the
box moves only on "Use for search box" (disabled for a non-Vina calculation).
Builder script: `pockets [top]` opens it; `pockets select N` is a row click;
`pockets use` is the button; `pockets list|info` re-print. Each answers
`rows=R selected=S ; #1 volume V enclosure E centre x y z lining TYR72, ... +6
; ... ; highlighted=<atoms> use=0|1` or `FAIL: <why>`. `findpockets` prints
one line per pocket (score, volume, centre, extent, lining count) and
`vinabox pocket=N [margin]` sets the box from pocket N, both from the same
cached search; `vinabox` answers with the `vinaboxinfo` line. Tests:
`tests/apps/pocket_picker_test.py` (ctest `apps_pocket_picker`),
`tests/apps/pocket_box_test.py` (`apps_pocket_box`).

**Receptor surface (#1351).** Builder > Tools > Receptor Surface (check item)
draws the polymer as a solvent-excluded (Connolly, probe 1.4 A) surface:
`src/dock/MolSurface.C` (wx-free: grid, flood-filled probe region, distance
transform, marching tetrahedra, 0.6 A grid) runs on a worker thread with a
progress bar after 0.5 s; `src/apps/builder/BuilderSurface.C` puts the mesh in
the "ReceptorSurface" property switch. It is see-through (default 60 %, clamped
0-95, where 0 is opaque) and UNPICKABLE, so the pocket marker and a ligand inside
stay visible. Waters, ions and ligands are not part of it. Builder script:
`receptor surface on|off|transparency N|color element|residue|pocket|highlight on|off|info`. `color pocket` shows the pocket alone (its lining orange, the rest pale grey); `highlight on` instead TINTS that lining over whatever colouring is in use, so element or residue colours stay readable underneath. They are independent: either, both or neither, and `receptor surface menu show|opaque|solid|seethrough|clear|element|residue|pocket` which fires the menu item itself, so a test covers the menu wiring rather than only the state;
every form answers `surface=on|off vertices=V triangles=T atoms=A seconds=S
transparency=N color=C kind=solvent-excluded probe=1.4` or `FAIL: <why>`
(`pocket` colours the selected pocket's lining orange). Computed once per atom
count; toggle off/on after editing the structure. Test:
`tests/apps/receptor_surface_test.py` (ctest `apps_receptor_surface`), which
compares rendered pixels.

**Vina box warning (#1296).** With `ES.Runtype.Vina.BoxAuto` on, the search
box is built around the ligand's own coordinates, so a ligand drawn in the
Builder or added with File > Add Structure from File gets a box away from the
receptor. At launch (Launcher and `launchjob` alike) `vina.launchpp` counts the
receptor atoms inside the box; below 10 it gives a launch warning ("The search
box holds N receptor atoms, so it is not on a binding site", with the remedy
Tools > Docking Box Around Selection; `LAUNCHJOB_WARNING=cancel` to stop).
Never blocks; a hand-set box is checked the same way. A check that cannot run
(no deck, no `#| RECEPTOR_ATOMS=`, no staged `vina.vinafrag`) still exits 0 but
says why on stderr, so an unjudged box is not taken for a good one.

**Empty search box at placement and at Verify (#1423).** The same 10-atom rule
(`ResidueContacts::receptorAtomsInBox`, `kMinReceptorAtoms`, the one C++
implementation) is applied where the box is set and again before submission,
since docking set-up parks the ligand clear of the receptor and the obvious
move -- select it, Tools > Docking Box Around Selection -- puts the box in open
space. Tools > Docking Box Around Selection appends to its message "But the
search box holds only N receptor atoms: it is in open space, and Vina will dock
into nothing. Select the residues lining the site, or a pocket from Tools >
Find Binding Pockets."; the box is left placed (warn, never block). The
Calculation Editor's Verify repeats it as a BAD `box` finding, judged in the
editor because the checker script is given the deck alone and the deck carries
no coordinates. Builder script: `vinaboxinfo` now ends with `receptor=<n>`
(non-ligand atoms inside the drawn box, -1 when the receptor/ligand split
fails), and `vinabox` adds `warning: <text>` when it placed an empty box.
`ECCE_TEST_CALCED`/`ECCE_CALCED_SCRIPT` command `verify` runs the editor's
Verify and answers `LEVEL|CHECK|MESSAGE ; ...` (or `not checked`). Test:
`tests/apps/vina_emptybox_test.py` (ctest `apps_vina_emptybox`).

**Importing a Vina run made at the command line (#1342).** `vina.expt
<output> [<rundir>]` (File > Import) accepts an output with no ECCE frames by
reading the run directory (the output's own directory, `<rundir>` when given,
the real directory for a link): the rigid receptor pdbqt and the `--out` poses
file. They are found by content (`REMARK VINA RESULT` = poses; ATOM lines with
no ROOT/BRANCH/MODEL = receptor), or by the `receptor =` / `out =` lines of a
`*.conf`, `*.cfg` or `*.vinain` beside them. Each pose's score is its
`REMARK VINA RESULT` line. The system is receptor atoms then the pose's
ligand atoms (nonpolar hydrogens stay merged, as in Vina's files); frames are
appended to the output in the ECCE-DOCK-FRAME format, so the Poses panel and
scores are the same as for a run from ECCE. Refused with a one-line
`Not imported: ...` message and exit 1, nothing written: no or several poses
or receptor files, a pose with no score, `--flex` residues (`BEGIN_RES`),
covalent-docking pseudo atoms, and a ligand `ecce-docksplit` does not find as
the separate last-N atoms of receptor+pose 1 (a covalently bound ligand: "cannot
tell receptor from ligand"). `ECCE_DOCKSPLIT` names the binary. Test:
`parsers_vina_import_external`.

**Docking.** Vina calculations (`vina`); `ecce-pdbqt` prepares PDBQT files;
CREST/xTB docking is a run type of xTB.
**CREST host and guest.** A Conformer Search with
`ES.Runtype.HostGuest.Analyse` 1 splits the structure with `ecce-docksplit`
(`ES.Runtype.Docking.LigandAtoms`, empty = the smallest molecule;
`ES.Runtype.Docking.LigandCharge` is the guest's charge, the host gets the
rest). `ai.crest` writes a `$hostguest` block below line 1; after the search
the job relaxes the host and the guest of the best conformer apart with xtb and
appends `ECCE-CREST-HOSTGUEST` (`host <atoms> <Eh>`, `guest <atoms> <Eh>`) to
the output. Per conformer: `HGEINT` (kcal/mol, the conformer minus the relaxed
parts) and `HGDEPTH` (Å, the guest's centre inside the convex hull of the host,
negative outside, good to ~0.3 Å), shown as "E int" and "Guest" columns in the
Builder's Conformers panel. Tests: `parsers_crest_hostguest`, `launch_crest`.
The Builder Poses panel shows cached ligand-only thumbnails for docking.
For Vina, the line above the table reports the retained count, energy range
and maximum modes from the stored input deck (settings fallback).
New Calculation from Selected on a pose makes the ligand alone (not the
receptor), at charge 0 and the multiplicity its electron count allows, and
says so before it does. `poses newcalc <rank>` prints
`ligand atoms=<n> of <m> charge=0 multiplicity=<s>` (or `FAIL: <reason>`)
without creating anything; other ensemble kinds keep the whole structure.
Builder script `poses note` returns that text; `poses thumb 1 <file.png>`
saves the cached thumbnail of pose 1 for image checks.
`poses refnote` returns the note under the table, which states the RMSD
reference and the contacts of the pose selected now (#1406): it names that
pose's rank, so it is the check that the note followed `poses select <rank>`.
The note is a short labelled line per fact - `RMSD to input:`, `Contacts of
pose <rank>:`, `Marks:`, and `Hydrogens:`/`Salt bridges:` only when there is
that caveat to make - and the hook joins the lines it shows with ` | ` (#1417).
The explanation behind each line is its tooltip; `poses refnotetips` returns
them as `<label>=<tooltip>` joined the same way.
A docking (or other ensemble) run that has been submitted always has its
Poses (Conformers, ...) panel; with no members it shows one line instead of
the table: the run has not finished, it failed or was stopped, or it finished
with none. `poses status` prints `members=<n> reason=<that line>` (reason empty
when there are members). `tests/apps/poses_empty_test.py` opens a Vina calculation
without results in each stored run state and checks `poses status`.
The Contacts cell is cut to the width the column has now and ends with
`+<n>` for the residues it left out, so the column never breaks a residue
name and always says that the list goes on (#1418); the cell's tooltip has
the whole list. Dragging the column wider re-fits every cell, and the width
is kept for the rest of the session. `poses contactcells` prints
`col=<px> ; <rank> <cell as drawn> ; ...`.
The Vina Poses table has two more columns (#1294). `poses rmsdinfo` prints
`reference=yes|no why=<reason> heavy=<n> pose1=<value> ; <rank> <value> ...`:
the heavy-atom RMSD to the input structure, measured IN PLACE (no fit; atom
order as docked, no symmetry correction). Without a reference (input ligand not
in the search box, no box, mismatched atoms, no heavy atoms) every value is an
em dash and `why` says which. `poses contacts <rank>` prints
`labelled=<k> of <m> contacting hbonds=<h> hydrogens=yes|added|no residues=...`
(4.5 A, top 14, `*` = hydrogen bond). `yes`: the structure has hydrogens. `added`
(#1295): it has none, so polar receptor hydrogens were placed on a copy for this
analysis only (the calculation and poses are never changed) and the status text
says "hydrogens added for this analysis"; ligand N-H donors are not judged then.
When the stored structure carries no residue information at all -- a molecule
saved without its PDB records -- the Contacts column is an em dash and the
status is `no residue could be named: the stored structure carries no residue
information` rather than `labelled=0 of 0 contacting` (#1414).
`no`: none present and none could be placed; the status text gives the reason.
`sbmin=<d>|none` (#1295): the shortest distance in A from a charged ligand atom to an oppositely charged receptor atom, so `saltbridges=0` with `sbmin` above 4.0 is a pose that does not touch, not a miss. `saltbridges=<n>|unjudged` (#1295): a receptor Asp/Glu O or Lys NZ / Arg NE,NH1,NH2
within 4.0 A of an oppositely charged ligand atom is marked `+` in `residues=`.
The ligand's formal charges are derived from the stored input's bonding (bond-order
sum minus the lowest allowed valence that holds it: N 3, O 2, C 4, S 2/4/6,
P 3/5, so sulfonamides, sulfoxides and phosphates are judged): N with 4 bonds +1, O with one bond and no H -1; a resonance pair (carboxylate,
guanidinium) carries its group's charge. A terminal O or S on a single bond counts as
such an O- only if its neighbour has a double bond to another O or S; a ligand drawn
without bond orders (all single, as a PDB import gives) is `unjudged` ("bond orders
missing at O12"), never guessed. They are known only if the ligand has
hydrogens and every ligand atom fits the rule (no metal or other element without a valence rule, no radical, no
three-valent C from unset bond orders, a Kekule form for 1.5 bonds). Otherwise the
whole result is `unjudged` and the status says "salt bridges could not be judged
(...)" naming the atom or the missing hydrogens (never 0). A ligand without hydrogens
(typical of a crystal ligand) says so in the legend: that is a known limit, since adding
hydrogens needs bond-order perception, which the panel does not do. A contacting residue that
is not a standard amino acid (e.g. HEM) is unjudged on its own row only: it gets a `?`
in `residues=` (e.g. `HEM401?`), the status names it, and the other rows stay judged.
`pistack=<n>|unjudged cationpi=<n>|unjudged halogen=<n>|unjudged` (#1369): the three
interaction types that need rings. All three are judged only when the ligand's bonds
are in the pose; a pose read back from a PDBQT carries none, so they print `unjudged`
and the status says "pi stacking, cation-pi and halogen bonds could not be judged:
the ligand's bonds are not in the pose". The receptor's aromatic rings come from
residue and atom names (PHE, TYR, TRP's two rings, HIS and its HID/HIE/HIP/HSD/HSE/HSP
spellings), never perception; the ligand's are perceived from its bonds. `=` in
`residues=` marks a pi stack: two ring planes within 30 degrees and centroids within
5.5 A slipped by at most 2.0 A (face to face), or planes past 60 degrees with one
ring's edge on the other's axis (edge to face). Angles in between get no mark, and two
rings side by side in one plane are not a stack. `^` marks cation-pi: a Lys NZ or
Arg NE/NH1/NH2, or a positive ligand atom, within 6.0 A of a ring centroid and within
30 degrees of its normal, i.e. over the face and not in the plane. `x` marks a halogen
bond: a ligand Cl, Br or I within 4.0 A of a receptor O, N or S with the C-X...A angle
at least 140 degrees, so the acceptor is at the sigma hole; the halogen must have
exactly one heavy neighbour and it must be a carbon, so an N-Cl or an S-Br is left
unmarked rather than marked on an angle that then means something else. A ring too
puckered to have a face (any atom more than 0.35 A off its own best plane) is not
used, the face-to-face slip is measured on both rings, and all three marks are only
put on residues the contact test already found, so an interaction whose atoms are all
further apart than the contact distance has no row and is not reported.
The CSV export adds `rmsd_to_input_angstrom`, `rmsd_to_input_status`,
`contacts`, `contacts_total`. The key table's column is "RMSD to selected"; for a
Poses ensemble it is "Ligand RMSD to selected" and the fit covers the ligand atoms
only, so two binding modes are not averaged down by the receptor they share.
A finished run opens on pose 1, the pose the note above the table describes.
**Pocket view** draws the receptor's residues within 6 A of *any* pose's
ligand as sticks and hides the rest, so the same residues stand around every
pose: stepping through the poses moves the pose and not the picture around it
(Andy, 12-27). Chosen per pose, the sticks changed under a box that did not,
which is no view to compare poses in. Where the poses do not match the stored
structure, the residues around what is drawn are used instead.

Residue labels (Viewer > Residue Labels, `residuelabels on|off`) follow the
residues that are DRAWN: a style that draws nothing labels nothing, so the
pocket view no longer floats the whole receptor's labels around the few
residues it shows (Andy, 12-27). `residuelabels info` answers
`labelled=<n> on=<0|1>`, where -1 means a style still labels every residue.
The panel's ligand (thumbnails, pocket view) is the one the job docked: a
stored Ligand atoms field wins, otherwise the stored input's residues
decide as in `ai.vina` (waters and ions skipped, largest non-polymer); only
without the input, or if its atoms differ from the poses', the element and
size rules apply, and the Builder's stderr then carries `[panel] Poses
ligand: no residues for the split ...` with the reason. `poses ligand` returns
`atoms=<range> route=<stored field|stored deck|residue-aware split|fallback (...)>`.
With no Ligand atoms field the run's own deck decides: `#| LIGAND_ATOMS=` in
PRIMARY_INPUT, route `stored deck` (#1409); only a calculation with neither
falls back to the split, and the note under the table then says so
("Ligand: guessed from the poses, not taken from the run"). Test
`tests/apps/poses_ligand_deck_test.py` (`apps_poses_ligand_deck`).

**Diffraction.** Properties > Diffraction and scattering > Diffraction opens a docked Builder
pane (`fibre-diffraction`); Tools > Diffraction opens a standalone window.
View and Source stay above the pattern; Options is a modeless window with
Geometry, Sample and Display groups. Pattern toggles the same view into a
separate window and back, sharing all settings and data. The first pattern
calculates on open; physics edits debounce for about 300 ms and sliders
calculate on release. A newer change cancels the previous external process.
The pointer line shows Calculating while running. After a run exceeds about
two seconds, that structure switches to Update on request. Display settings
redraw without recalculation. No Calculate button is needed.

Existing `diffraction`, `calcdiffraction`, `calcpowder`, `calclayer`, `calcframe`,
`calcmeasure` and `debye` hooks still calculate and **wait for completion**
before exporting.

`diffraction` and `calcdiffraction` take an optional `view=NAME` word
(`fibre`, `powder`, `single`, `frame`, `debye`) anywhere after the command,
for example `diffraction out.png out.csv out.xyz view=fibre` or
`calcdiffraction out.png out.csv out.xyz 0 0 viewtest view=fibre`. It picks
the view instead of the default for the structure (Debye without a unit cell,
Powder with one, #1230); the word is removed before the positional arguments
are read, so every other argument keeps its place. A crystal view
(`powder`, `single`, `frame`) for a structure without a cell, or an unknown
name, is refused with `BUILDER: ...: refused: ...` instead of silently giving
another view. To use the property pane through `ECCE_BUILDER_SCRIPT`:

- `list Diffraction` opens the Properties entry.
- `xrd views` lists the View entries in order with 1 if they can be chosen
  (`debye:1 fibre:1 powder:0 single:0 detector:0` without a cell, #1230).
  `xrd set view N` and `xrd state` use pattern modes, not list positions:
  0 Fibre, 1 Powder, 2 Single crystal, 3 Detector frame, 4 Debye. A
  structure without a cell opens on Debye, a crystal on Powder, and a view
  chosen once is reopened for that calculation in the same session.
- `xrd wait` waits for the current run (and pending debounce); it reports
  `Update required` if a slow structure has unapplied edits. `xrd update`
  explicitly starts those edits; then use `xrd wait`.
- `xrd state` reports view, generation, completed generation, running, dirty,
  manual, docked, source, wavelength, pointer-repeat override and whether
  Options is open.
- `xrd table` reports the powder reflection table: `rows=` lines calculated,
  `listed=` rows in the table and `virtual=1` (the table asks only for the
  rows it draws, so a large cell does not hold the GUI thread). The
  `diffraction` command prints the same as `BUILDER: diffraction table: ...`.
- `xrd set KEY VALUE` changes a real control (additional values simulate a
  typing burst through the same text events). Text keys: wavelength, min, max,
  step, width, B, distance, film, length, misalignment, repeat, gamma, layer,
  resolution, osc, species, ions. Choice keys use zero-based indices: view (fibre, powder,
  single crystal, frame, Debye), source (Cu, Mo, Co, Other), scaling (log, sqrt,
  linear), scheme (Film, Dark), transform (Auto, Helical, Finite model), axis,
  zone, curve (powder: Pattern, f, LP). `phi` sets the released start-angle slider.
- Powder view, peak shape, orientation and slit (#992): the Sample group has
  **Peak shape η** (`xrd set eta 0.2`), **Peak area stays...** (`xrd set keeparea 1`),
  **Preferred orientation** (`xrd set pref 0,0,1`, comma-separated, empty = none)
  with March-Dollase **r** (`xrd set prefr 0.5`), **Divergence slit**
  (choice `slit`: 0 none, 1 fixed, 2 automatic) with `slitlength` (mm), `radius`
  (mm) and `slitangle` (degrees). `ecce-xrd powder` has `--eta --keep-area --pref h,k,l
  --pref-r --slit none|fixed|auto --sample-length --radius --slit-angle`; the
  defaults give the previous pattern byte for byte. `--json` reports them.
- Powder view, **Show** = f or LP (#992): the plot shows the numbers of
  `ecce-xrd factors` (f of the atoms or ions in **f of**, empty = those of the
  structure with the **Ions** setting; or both Lorentz-polarisation factors)
  against 2θ, with sin θ/λ on a second axis. `xrd export` then writes that CSV.
  **Ions** (`xrd set ions auto|K=1,Cl=-1`) also goes to the powder pattern, the
  layer, the frame and the reflection text.
- `xrd breakout 1|0` opens/closes Pattern; opening calculates only if the
  pattern is missing or out of date. Choosing a view (`xrd set view N`)
  always calculates at once, also for a slow structure.
- `xrd reflection [H K L]` opens the **Reflection ▸** fold (crystal views only)
  for H K L, or for the reflection chosen last, and prints its text: the same
  as `ecce-xrd reflection`. `xrd close-reflection` closes it. It and Options
  are never open together (#992).
- `xrd canvas-shot FILE` saves the shown pattern canvas as on screen.
  `xrd options` and `xrd close-options` open and close the **Options ▸** fold
  under the pattern (closed by default, remembered, #1223); `xrd defaults`
  restores the view's defaults. `paneoptions ... Diffraction` reports the
  settings and what is cut off, as for the Relaxed Scan panel.
- `xrd hover TWO_THETA` / `xrd click TWO_THETA` send pointer events to the
  powder or Debye plot. For layer/frame use `xrd hover H K L` or
  `xrd click H K L`; they move the pointer to that reflection's position.
  The return text is the tooltip at the pointer. Click pins it and selects
  the powder reflection's row in the Options peak list; `xrd selection` reports
  the pinned state and selected hkl.
- `xrd export OUT.png OUT.csv` exports the current result; use `xrd wait` first.
  `xrd size W H` sizes the Builder for captures, `xrd screen OUT.png` captures
  the display and `xrd options-shot OUT.png` captures the open Options.

The fibre repeat field is labelled **Layer-line repeat for the pointer (Å),
0 = from the model**. It changes pointer/tooltip layer numbers only. Nonzero
values are retained; zero uses `fibre-geometry.txt` from ecce-xrd. Detector
CSV appends `F,absent` after the old columns. F is the structure-factor
amplitude, before Lorentz/polarisation corrections; extinct reflections are
retained and flagged before the relative cutoff. Tooltips say "extinct in
this model (|F| ≈ 0)", without claiming a space-group classification.

`tests/apps/diffraction_panel_test.py --png DIR` checks the pane, automatic
updates, shared breakout, hover and display-only edits on a 1366×768 Xvfb
display and saves pane and Options screenshots.

`ecce-xrd` also works directly from the command line.
Image views (detector frame, precession layer and fibre film): wheel zooms
about the cursor, left drag zooms a rectangle, middle/right or Shift+drag
pans, Home or double-click empty space fits the whole image. Clicks still
measure spots in the zoomed view. PNG exports the current view; Home first
exports the whole image. CSV keeps the full data. The diffraction powder
panel currently has no zoom controls.
Builder script checks: append `viewtest` to
`calcmeasure layer0|frame OUT.png OUT.csv EXPOSURE SCHEME`, or to
`calcdiffraction OUT.png OUT.csv XYZ EXPOSURE SCHEME view=fibre` for a fibre
pattern (the image views are the ones `viewtest` can drive).
These send mouse/key events, check cursor anchoring and zoomed hkl picking,
and save `OUT.png.full.png`, `.zoom.png`, `.pan.png`, `.reset.png` and
`.rectangle.png`; `BUILDER: image view: PASS` confirms the checks passed.

**Molecule (Debye scattering)** is available for every structure, including
the contents of a periodic cell, with the Powder sources and 2θ curve exports.

**Other analysis from the command line** (thermochemistry, RMSD, bands,
MD analysis, orbital composition, Morse fits): see "Other command-line tools".

## Installing or upgrading ECCE with apt

On Debian 13 or Ubuntu 24.04 the latest release is in a signed apt repository
(FriendsofECCE/apt; `trixie` or `noble`; key fingerprint
`B9B40271567E5725AF99E3A17A53973904214C3E`). Set it up as in README.md
("Install with apt"), then `sudo apt update && sudo apt install ecce-client`
(and/or `ecce-server`); `sudo apt install --only-upgrade ecce-client ecce-server`
upgrades. Only the latest release is kept there, so a specific older version
must come from the GitHub release page.

## Compute machines and HPC

A calculation runs on a **machine** registered in ECCE. `localhost` is
registered for the user. A cluster is one more entry. **A machine
registered in ECCE is the way to reach an HPC cluster: ECCE logs in with its
own ssh library, creates the run directory, copies the files, submits to
Slurm (or PBS, LSF, Grid Engine, HTCondor), follows the job and copies the
output back.** If a user needs a cluster, first check whether it is
registered (Machine Browser, or `~/.ECCE/MyMachines` and the site machine
list) before looking for another way in.

A submit command is sent once, also when the connection ends under it. A launch
that ends with `submitted? ...` may have started the job: look in the queue and
the run directory it names before launching again. If the job is there, attach
it with `ecce-reconnect <calculation> jobid=N`.

### Registering a machine (user, in the window)

Help pages: `machines`, `register-machines`, `allocations`,
`running-codes-on-macos`. **Tools > Register Machines...** in the Organizer
(or **Job > Register Machines...** in the Launcher, or `ecce -machine`).
Tabs:

- **Machine:** host (fully qualified), name, cores and nodes, user name,
  account, run directory, scratch directory, **Allocation profiles** (one per
  allocation; each holds account, run directory, scratch directory and
  default queue; #541).
- **Connection:** shell, login script, **Allocation command**, directory of
  `sbatch`/`squeue`, **How jobs reach this machine** (Advanced).
- **Codes:** for each code, **Modules**, **Program** (full path), **Environment
  variables**, **Command line**; **Find** and **Check** confirm the path.
  **Add code...** (#857) lists the codes without a program: **Look for it**
  searches the PATH, the usual folders and the module list, **Check** tests a
  typed path, and the version is shown when the code's `.edml` has
  `<ProgramVersion>` and the file has the code's signature. **Add** fills in
  the form; **Save** stores it. Hook (`ECCE_MACHREG_SCRIPT`): `click code:add`,
  fields `add:code`, `add:modules`, `add:path`, `add:look`, `add:check`,
  `add:found`, `add:report`, `add:ok`, `add:close`; `wait-add` waits for the
  answer, `pick-row add:found N` clicks a row.
  **Test job** (#857; `click code:test`; the result is in `code:check` and on
  stderr as `[MACHREG] testjob: ...`) needs a saved machine and a running
  session: it makes the project `Machine_tests`, copies the code's stored
  example (`<ProgramTest>` in the `.edml`, the example's path in the Organizer
  tree, for example `Examples/Getting_Started/ammonia`) into
  `Machine_tests/<code>_on_<machine>` with `ecce-copy`, and runs `ecce-rerun
  on=<machine> cores=1 launch` on it (a queue machine: `wall=0:10`, after a
  question). The state is followed on a timer; a rerun makes `<name>_r2`, `_r3`.
- **Job script:** the scheduler request lines, **Excluded nodes** (Slurm; #1401)
  and commands before and after the program; **Preview job script...**, **Advanced: edit file...**.
- **Queues:** **Queue manager**, **Allocation accounts used**, queues with
  limits, **Discover queues...** (Slurm: `sinfo`), **Test submission...**
  (Slurm: `sbatch --test-only`, which submits nothing).

**Excluded nodes** (#1401): compute nodes this machine's jobs must not run on;
`excludeNodes: b-cn[1706-1708],b-cn1801` in `CONFIG.<name>`, or
`ecce-exclude-nodes` (see its section). gensub adds
`#SBATCH --exclude=<list>` after the request lines, joined to an `--exclude`
they already have. Per machine, not per queue. Slurm only: the field is grey
for other managers. The Launcher shows the list (`expect excluded` in
`ECCE_LAUNCHER_SCRIPT`). A value that is not a node list never reaches the
script: the launch warns and goes on without it.

Steps for a cluster: New Machine; host, name, processors, nodes; Codes tab
program paths; Queues tab; Save. Before the first real job run **Preview job
script...** and **Test submission...**. Allocation accounts and per-allocation
run and scratch directories are profiles; once a machine has more than one,
the Launcher shows a **Profile:** choice, and a calculation records
`launch_profile` and `launch_account` in `.ecce-meta`. **Tools >
Allocations...** shows what is left. Opening it never logs in; its
**Refresh** logs in to a machine with no open connection (as Launch does).
Hook (`ECCE_TEST_ORGANIZER`): `allocations` opens the window, waits for the
answers and prints `ALLOC: machine|account|used|checked` per row;
`allocations refresh` presses Refresh first. Test:
`tests/launch/allocations_ssh_test.sh --build <tree>`.

### How ECCE logs in

ECCE uses its own ssh library and keeps a master connection. It asks for the
password, one-time code or unknown host key in dialogs. **You cannot type into
those dialogs; ask the user to** (and to tick **Remember on this computer**
if a keyring is available; a remembered password is never offered for jump
hosts or one-time codes). A machine reached through a port-forward must not be
registered as `localhost`: give it an alias in `~/.ssh/config` and register
the alias (#144).

A password the host refused is never sent again without a dialog: the next
dialog says "The password was refused. Please try again.", and after Cancel
ECCE ends that ssh instead of letting it send empty passwords. Only a connect
(Servers menu, the root's menu, start-up) asks for an SSH folder's login;
listing, refreshing or opening a folder whose login has gone fails quietly
and asks nothing (#1274). Test hooks: `ECCE_TEST_AUTH_ANSWER` answers
passdialog without showing it (`cancel` cancels), `ECCE_TEST_AUTH_LOG=FILE`
then appends `Type<TAB>host<TAB>user<TAB>note=<text>` per dialog;
`tests/apps/fakessh/ssh` with `FAKE_SSH_PASSWORD` plays a password-only
host (`FAKE_SSH_MASTERS`, `FAKE_SSH_AUTH_LOG`: every prompt and answer).
Under `ECCE_TEST_ORGANIZER` each file copied to or from an SSH folder is
logged as `SftpEDSI-copy: get|put <path>`; `server rtt` counts scripts only
(`tests/apps/ssh_folder_table_test.py`, #1299).

A machine with **Use a single ssh connection** (`singleConnect: true`) or a
front end, on the built-in ssh client: ECCE logs in once and `eccesshmaster`
holds that login for every ECCE program of the user (Launcher, job store,
copies); it ends `ECCE_SSH_MASTER_IDLE` (300) s after its last use. A job
whose master has gone shows Waiting with "ECCE's shared login ... has
ended"; `ecce-reconnect` (or Reconnect) logs in again. `ECCE_SSH_MASTER=off`
turns it off. On a Windows client every machine on the built-in client
works this way, single connection or not (the job monitor needs the
master there), and with `ECCE_SSH_MASTER=off` a Windows launch is refused
before the submit. Test: `ECCE_MONLOGIN_SINGLE_ONLY=1
tests/transport/sshd/monitor_login_test.sh`.

Machines ECCE cannot log in to (two-factor): `noRemoteAccess: true` in
`CONFIG.<machine>` or the `dummy` machine: ECCE writes the input and job script
locally and stops; the user copies them over, submits, and imports the output
with **File > Import Calculation from Output File...**. `userSubmit: true`
still transfers files over ssh and leaves only the submit command to the user.

### What an agent can do on the cluster

Through ECCE's commands, only: `ecce-launch` (submit), `ecce-terminate`,
`ecce-reconnect`, `ecce-fetch` (bring files from the run directory, `job_path`
in `.ecce-meta`, into `Outputs/`), plus `ecce-diagnose` for a problem report.
**There is currently no documented command to put a file on a machine or to
run a command there (issue #1002).** The Machine Browser buttons (Machine,
Disk Usage, Process Status, Allocation) run fixed queries, started by the
user. So when something has to be installed or placed on the cluster (a data
directory, a pseudopotential set, a basis library), tell the user exactly
what and where, and ask them to do it, or to allow you to use their own `ssh`.
Do not use credentials you were not given and do not look for another way in.

### Setting up a code on a machine

In the machine's **Codes** tab (stored in `~/.ECCE/CONFIG.<name>`):

- **Program:** the full path of the executable on that machine. A job without
  one stops with "Path for <code> not found". ORCA needs the full path
  (it finds its helper programs next to itself, and needs the Open MPI named
  in its archive name to run in parallel); on Debian the package `orca` is the
  GNOME screen reader, not ORCA.
- **Modules:** `module load` names for that code only; machine-wide ones go
  on the Job script tab.
  A module that does not load on the node, in **Modules** or in the set-up lines,
  ends the job at once when the program is not found either: status 251,
  `runStatusReason` "The module X could not be loaded on the node N; ...". Another
  version goes in `<Code>Modules`; other nodes by queue, request line or
  `ecce-exclude-nodes`. The script's own line in the output and stderr is
  `ECCE: could not load on the node N: module X`; with a program that is found
  (a full path) the job goes on and only this line is written. Lines with quotes
  or `$( )` and a custom command's own `module load` are not checked.
- **Valence electrons** (Quantum ESPRESSO): after a save the Calculation Editor's notes give the number,
  from each UPF's `z_valence` less the charge, when the files can be read on this machine. Any code's
  generator can report such a line: `ai.<code> fact: <text>` on stderr (kept in the calculation's
  `inputfacts` property; shown in the notes, not in Verify). `ECCE_CALCED_SCRIPT` `notes` prints it.
- **Pseudopotential directory** (Quantum ESPRESSO only; a script writes
  `QuantumESPRESSOPseudoDir: /cluster/pseudo` in `CONFIG.<name>`): at launch,
  Launcher and `launchjob` alike, the deck's `pseudo_dir` becomes this folder.
  The UPF file names still come from the local library when the deck is
  written. Launch then lists the files the deck names that the folder lacks
  on that machine as a launch warning (`LAUNCHJOB_WARNING=cancel` to stop);
  an unreachable machine gives "Could not check ..." and no warning. Unset:
  the deck is not changed.
- **GPU program**, **GPU modules** (GROMACS only, #526; keys `GROMACSGpu:
  /path/gmx` and `GROMACSGpuModules: mod1 mod2` in `CONFIG.<name>`): used
  instead of **Program** and **Modules** for a job that asks for GPUs. Unset:
  the CPU ones.
- **Program (#1422):** before the deck is made, Launch looks on the machine for
  the program registered here (`[ -x ]`, or `command -v` for a bare name) and
  warns, never blocks: "<Code> was not found at <path> on <machine>", or
  "<Code> has no program registered for <machine>" when the entry names none.
  Skipped for ECCE-QM on localhost, for a code with `<code>modules`, for a
  Windows path (gensub translates it) and for a reparse; an unreachable
  machine gives "Could not look for <Code> on <machine>" as information.
  `LAUNCHJOB_WARNING=cancel` stops the launch at it; test
  `tests/launch/code_missing_test.py` (`launch_code_missing`).
- GROMACS checks without GROMACS (#371): in a folder with the run-control file,
  `topol.top`, `conf.gro` and the include files,
  `python3 scripts/parsers/gromacs.launchpp -c gromacs.mdp` prints one sentence
  per problem (`The checks found nothing wrong.` for none) and where grompp
  runs. It is what **Verify...** in the GROMACS task editors shows and what
  Launch warns of; `-c gromacs.gmxprep` with the `.pdb` for a Prepare. That
  also prints about how large the system will be (box, waters, ions, atoms, charge; protein source). Work on
  a copy: it may write `ecce_groups.ndx`. Editor script hook: `verify-checks`.
- **Check of the input on the machine (GROMACS):** when `gmx` is not on the
  launching machine, Launch runs `gmx grompp` in the run directory after the
  transfer and before the submission, with the modules, set-up and environment
  of the job, for at most 30 s (`ECCE_REMOTE_CHECK_TIMEOUT`, seconds). An
  error, or a warning the job would stop at, is asked about like the local
  check (Cancel / Launch anyway); other warnings are printed. When it cannot
  run there: "GROMACS input was not checked on <machine> before the
  submission: ..." and the launch goes on. `ECCE_REMOTE_CHECK=1` asks for it
  although `gmx` is here too. A Prepare runs `pdb2gmx` there with the job's options
  (or `grompp`, for a system built in the editor), as `launchpp` wrote in `ecce-check.in`. The
  menus of pdb2gmx (capped ends, CHARMM strands, a neutral ASP or GLU where the force field has no name for it) are
  answered there by the lines the job uses (`gmx_caps.py`). A missing atom is reported with the residue number and
  chain of the PDB file. `BOX=cell` in a Prepare recipe (`box=cell` in the editor's test hook) uses the
  structure's own cell as the box; without a cell the job stops, and Verify and Launch say so first. Not for a ready `.tpr`. Any
  code can have one: `<RemoteCheck>`, see `docs/adding-a-code.md`. Tests:
  `tests/gromacs_md/remote_check_test.py`, `tests/launch/gromacs_run_test.py`.
- **Environment variables:** `NAME value` per line; names containing `PATH`
  are appended to, others replace. Stored as `<Code>Environment { }`.
- Gaussian 16: `g16root` and a scratch directory (`GAUSS_SCRDIR`); ECCE sets
  `GAUSS_EXEDIR` and `LD_LIBRARY_PATH` itself.
- **Quantum ESPRESSO: the pseudopotential files (UPF) must exist on the
  cluster.** ECCE picks one file per element from the pseudopotential
  directory, which is a field in the calculation's **Theory Details**
  (`ES.Theory.PW.PseudoDir`, default `/usr/share/espresso/pseudo`) and is
  scanned on the computer where ECCE runs, so the same set must be there for
  the input to be generated. On a cluster that directory is elsewhere: set the
  variable **`ESPRESSO_PSEUDO`** in the Quantum ESPRESSO **Environment
  variables** box (`QuantumESPRESSOEnvironment` block) to the cluster's
  directory. At job time it replaces `pseudo_dir` in the input. If that
  directory does not hold the files for the elements used, `pw.x` fails.
  Fill it, or have the user fill it, before the first job (for example with
  the SSSP set; Debian ships it as `quantum-espresso-data-sssp`).
- **Gaussian 16 NBO:** the theory panel's `ES.Theory.NBOVersion` is `Built-in (NBO 3.1)` (default since 9.8; no external program; written as `Pop=NBO`), `NBO 7` or `NBO 6` (both need an installed external NBO; written as `Pop=(NBO7|NBO6,savenbos)`). A stored choice is kept. At launch `gaussian-16.launchpp` warns (ECCE-LAUNCH-WARNING, never blocks) when the deck asks for NBO 6/7 and the machine's Gaussian 16 environment and command blocks do not contain `nbo`; Launch passes these blocks to every launchpp as one `codeSetup:` line in `postParams`.
- **ORCA:** program path as above; for NBO add `NBOEXE <path>` to its
  environment.
- **GROMACS:** `gmx` must be on the path of the shell that runs the job
  (module or **Program**). A Prepare task also runs `pdb2gmx` and needs its
  force-field data from the same installation.
- **CP2K:** the version on the cluster must contain the basis sets and
  potentials the input names; an older CP2K can lack ones a newer local CP2K
  has. Check the data files of the version that will run. Locally, the
  data directory is `CP2K_DATA_DIR`.
  The generated input asks for Hirshfeld charges with `SHAPE_FUNCTION DENSITY`
  (atomic reference densities) and sets `ECHO_INPUT`, so the output names the
  shape. They are the property `HIRSHFELD`. CP2K's default shape (Gaussian
  promolecule) is unreliable for ions; charges from an output that does not
  echo `SHAPE_FUNCTION DENSITY` (older or imported runs; the table itself does
  not name the shape) are the property `HIRSHFELDGAUSS`, listed as
  **Hirshfeld (Gaussian or unstated reference)**: the run may have used
  either shape. An unrestricted run also gives spin moments per atom:
  `SPINMOM` (Mulliken) and `HIRSHFELDSPIN`. The option
  `ES.Theory.GPW.SpinDensityCube: 1` makes an unrestricted run write spin and
  total density cube files; they are stored in `Outputs/` and shown in the
  **Cube File** panel, for rectangular cells only.
- **Quantum ESPRESSO, spin:** a collinear spin-polarised run gives the moment
  per atom as `SPHERESPIN` (panel **Spin Moments (atomic spheres)**, #181): the
  integral in a sphere around the atom, not a Mulliken population (`SPINMOM` of
  CP2K, ORCA and Gaussian); do not compare the two as numbers. Starts per element or atom:
  `ES.Theory.PW.MagnetizationAtoms1` to `4` (`Fe`, or `1, 3-5`) with
  `ES.Theory.PW.Magnetization1` to `4` (-1 to 1); they need
  `ES.Theory.PW.SpinType: Unrestricted` or a multiplicity above 1, and a later
  row wins. Other atoms take `ES.Theory.PW.StartingMagnetization`. Atoms of one
  element with different starts become species `Fe1`, `Fe2` in the input.
- **MLP:** `ES.Theory.MLP.Program` chooses the program (#955).
  `ECCE-ML (included)`, the default of a new calculation, runs on `localhost`
  without registration; it needs only the published model file, in
  `~/.cache/mace`, `~/ecce-mlp/venv/cache/mace` or `$ECCE_ML_MODELS` (a missing
  file is named in the output with its page). The file must be the published one
  (SHA-256, read once, remembered in `~/.cache/ecce/checked-models.txt`; Launch
  and the Input Checker say it before the run, through `ecce-mlp-driver --check
  DECK`: exit status 1 and the reason on standard output); a
  model of one's own is `model=/path/to/file.model` in line 1 of the `.mlpin`,
  no spaces, and the output calls it "own model file". On another machine it is
  `$ECCE_HOME/bin/ecce-mlp-driver` there, or the line
  `ecce-mlp-driver: /path/to/ecce-mlp-driver` in `CONFIG.<machine>`, which also
  makes the machine offer MLP. It has no GPU.
  `ES.Theory.MLP.Dispersion` `1` (`dispersion=on`) adds D3(BJ) with either
  program, in every run type, with the parameters of the model'"'"'s training data:
  r2SCAN for `mace-matpes-r2scan-0`, PBE for the others; the output says which
  (`Dispersion:   on, D3(BJ), parameters of PBE`, ECCE-ML). A model file of
  one'"'"'s own also needs `functional=pbe` or `functional=r2scan` in line 1.
  `ES.Theory.MLP.Device` (**Compute on**, ECCE-ML only) is `Automatic`,
  `Processor` or `Graphics card (NVIDIA)`: `device=auto|cpu|card` in line 1.
  The card computes in `float32`; without a usable card the processor computes
  and the output says why. `Computed on:` in the output names the place.
  `Python environment`, also the meaning of a stored model without the
  Program key, uses the registered Program: a Python with PyTorch, ASE and
  MACE; **Set up...** next to Program builds one (`ecce-mlp-setup`).
  By hand: `engine=ecce-ml` in line 1 of the `.mlpin`, then
  `$ECCE_HOME/bin/ecce-mlp-driver FILE.mlpin > FILE.mlpout`.
  `ecce-mlp-driver --check DECK` names a missing model file (exit status 1) and
  runs nothing; Launch on localhost and the Input Checker use it.
  A damaged model file ends the run with an error that names the file: download
  it again. Two atoms within 0.01 Å, a cell that repeats in one or two
  directions only (`pbc="T T F"`; give a surface a cell with vacuum and
  `pbc="T T T"`) and a result that is not a number are errors too, with either
  program. `WARNING: the temperature reached ...` after an MD run: do not use
  the results.
  An MLP Molecular Dynamics run stores, per saved frame at `TIMEVEC`, `TEVEC`
  (the total energy), `MDPEVEC`, `MDKEVEC` (Hartree) and `TEMPVEC` (K), and
  `MDTEMPAVG`, the driver's mean over every step; MD Summary and the MD plots
  read them as for ECCE-MD.
- **xTB, CREST, MOPAC, NWChem:** program path; CREST runs `xtb` itself, so
  both must be installed.

### Checking a machine before launching

In Register Machines: **Find** and **Check** on each code, **Preview job
script...**, **Test submission...**. In the Machine Browser: the Machine
button (Slurm `sinfo`), Disk Usage, Process Status (the queue), Allocation.
From a terminal: `ecce-diagnose [-o directory] [run-directory]` collects ECCE's
version, logs and configuration into one text file; it changes nothing and
collects no passwords, but names hosts and users, so the user reads it first.

### Lessons from real use

- **A `Slurm { }` block in `CONFIG.<name>` replaces ECCE's whole header.** A
  block with one line gave jobs with no account, partition or time, and sbatch
  refused them ("You must supply an account"). Write the complete header.
  **Copy site setting** on the Job script tab keeps the site's lines.
- **No time-limit capability (`TL`)** means `#SBATCH --time` is dropped and the
  job runs with no limit. **No memory line** means Slurm's default; on a shared
  workstation that can give a 1-core job the whole node's memory, and on a big
  node a per-core default can exceed the node so the job sits as
  `BadConstraints`. `squeue` shows `BadConstraints` for harmless reasons too:
  check `sacct -j <id> -o ReqMem` first.
- **`ecce-launch on=<machine>`** on a calculation with no stored queue uses the
  machine's default queue; make sure that is not a short debug queue.
- **A stored node count of 0** (unset; seen on a calculation created empty) is launched as 1 by `ecce-launch` and `ecce-rerun`, with a note; gensub itself refuses 0 with "Node count is 0: set Nodes to 1 or more" (#1449).
- **Kebnekaise (HPC2N):** only the `batch` partition accepts jobs and the node
  type comes from `--constraint` (`zen4`: 2 x 128 cores; `skylake`: 28 cores).
  Use one ECCE machine entry per node type (queue **Request lines** can hold
  `#SBATCH --constraint=zen4`). `--mem-per-cpu=2500M` works on Zen4. Software is
  listed at https://docs.hpc2n.umu.se/software/apps/ and by `module spider`.
  Allocations are a rolling 30-day window.
- **This project's own calculations** (examples, course labs, manual figures;
  ORCA, Gaussian and other QM or MD runs) go to a cluster, launched through ECCE
  (`ecce-launch on=MACHINE profile=ACCOUNT ...`), not to local workstations.
  Course work and other work have different accounts: ask the owner which one,
  and read the account line of the job script before the launch. Local machines
  are for builds and the test suites.
- **Local Slurm on a Linux workstation** (single node, `select/cons_tres` with
  `CR_Core_Memory`, a `DefMemPerCPU`, cgroup enforcement) makes ECCE queue and
  limit jobs properly. Slurm does not support macOS: use `localhost` with no
  queue manager.

### The settings files, for reference (user layer, `~/.ECCE`)

A user setting **replaces** the site setting for that key; it is not added.

| File | Holds |
|---|---|
| `MyMachines` | one tab-separated line per machine: name, host, three `Unspecified` fields, `procs:nodes`, `ssh`, `:Code1:Code2:...`, and capabilities (`MN:RD:SD:UN:PW` plus `AA` allocation account, `Q` queues, `TL` time limit, `MM` memory limit) |
| `CONFIG.<name>` | `<Code>: /full/path`, `<Code>Modules: mod1 mod2`, `QuantumESPRESSOPseudoDir: /dir`, `GROMACSGpu: /path/gmx`, `GROMACSGpuModules: mod1 mod2`, `excludeNodes: cn[1-3],cn9`, `<Code>Environment { NAME value }`, `<Code>Command { ... }`, and the scheduler header block (`Slurm { #SBATCH ... }`) |
| `Queues` | `Queues:` list of machines with queues, and per machine `<name>\|queueMgrName: Slurm`, `<name>\|queueMgrVersion: 2.0~`, `<name>\|prefFile: <name>.Q`. A machine whose entry lacks `queueMgrName`, names an unregistered manager or a missing `.Q` file gets no queues: the Launcher says which, ECCE keeps running (#1577) |
| `<name>.Q` | `Queues: q1 q2`, and per queue `minProcessors`, `maxProcessors`, `runLimit` (minutes), `memLimit` (MB), `scratchLimit`; 0 means no limit. GPUs (#526): `maxGpus` (per job; absent or 0 = no GPUs, the Launcher shows no GPU field), `gpuTypes` (space separated, e.g. `v100 a40 a6000 a100 l40s h100 mi100`), `gpuRequest` (form with `{type}` and `{n}`; absent = Slurm's `--gpus={type}:{n}`; no leading `#` = the manager's directive is put in front) |
| `MachPrefs`, `MachProfiles` | the user's launch defaults and allocation profiles; written by the window, do not hand-edit |

The safest order: the user creates the machine in the window (New Machine, host,
name, cores, user, account, run directory, Save); then you fill in
`CONFIG.<name>` and the queues, with ECCE closed or the window reopened
afterwards. **Job script > Advanced: edit file...** opens `CONFIG.<name>` as
text and its **Check** names keys ECCE does not read. Copy a file to
`<file>.bak-<date>-<reason>` before editing it. A machine named in `Queues`
that is not registered stops ECCE from starting.

Placeholders in request lines and commands: `$nodes`, `$totalprocs`, `$ppn`,
`$wallTime`, `$memory`/`$memoryM` (per node, MB), `$jobMemory` (times `$nodes`),
`$taskMemory` (`$jobMemory` / `$totalprocs`), `$account`, `$queue`, `$scratchDir`. A request
line whose placeholder is empty is left out. Placeholders do not work in
environment variables.

**Memory per core at launch.** `Launch::postProcessInput` writes `memPerCoreMB`,
`memLimitFrom` and `machineRef` into the launchpp's `postParams` when the machine says
what one core may use: a `#SBATCH --mem-per-cpu=N[K|M|G|T]` line in any CONFIG block
(`RefMachine::memoryPerCoreMB`), else the queue's `memLimit` (MB) divided by the cores.
`orca.launchpp` (`%maxcore`), `gaussian-16.launchpp` (`%mem` divided by the cores) and
`nwchem.launchpp` (`memory`, per process) compare with `scripts/parsers/memcheck.py` and
print an ECCE-LAUNCH-WARNING ("ORCA asks for 4000 MB per core (%maxcore); the nodes of
KebnekaiseAMD give 2500 MB, ..."): the Launcher asks Cancel / Launch anyway, Launch
Selected and `ecce-launch` list it with the result. Never blocks. ECCE-QM, xTB and MOPAC
inputs have no memory setting. Tests: `mem_per_core`, `memlimit_launchpp`.

## Registering a new code (a developer task)

Adding a code to ECCE is a change to the source tree, not a setting. Treat it
as development: work in a clone of the repository, read the checklist first,
and test with an isolated state directory. The pieces:

1. **`data/client/cap/<Code>.edml`**: the code's capabilities (theories, run
   types, basis, properties, which tools handle it) and its importer.
2. **`data/client/config/ResourceDescriptor.xml`**: a `<code>_es` resource type
   and a `ContainsResource` entry under `project`.
3. **`scripts/codereg/`**: the Calculation Editor's dialogs, for example
   `<code>theory.py` and `<code>runtype.py`, written in the dialog grammar.
4. **`scripts/parsers/ai.<code>`**: the input generator, filling the deck
   (and `<code>.launchpp` for launch-time changes; `scripts/gensub` writes the
   job script section for the code).
5. **`scripts/parsers/<Code>.desc`** and the parser scripts it names: what to
   extract from the output into `Props/`; **`<Code>.expt`** imports an output
   made elsewhere.
6. The monitor (`scripts/eccejobmonitor`), property panels
   (`data/client/config/PropertyPanelDescriptor.xml`, `properties`), the
   input checker (`scripts/parsers/verifyinput`), help page and this file.

Read `docs/claude/codereg/index.md`, in particular "New-code checklist"
(found integrating ORCA, #38) and the MOPAC additions (#86), and follow the
entries that apply to each file you change (`grep -rl '<file>' docs/claude`).
The wiki page "Where to find things in the code"
(github.com/FriendsofECCE/ECCE/wiki) is the longer orientation. Memory is
entered in GB for every code and converted in `ai.<code>` or its template.

## Data layout

### Local data

With local data (the default of a stand-alone install), projects and
calculations are ordinary folders. `ecce-localdata` prints the data folder in
use (its default is `~/.ECCE-local`). Below it:

    <data folder>/users/local/<project>/<calculation>/

A project is a folder and may hold projects. A calculation is a folder that
contains `.ecce-meta`.

### Data server

With a central data server (`ecce -remote`, `ECCE_REMOTE_SERVER`), the server
keeps the same layout under its own root and ECCE reaches it over HTTP
(WebDAV). A calculation is then named by a URL, not a path. Give the URL to
the commands; a folder path is only turned into an address for local data.
The URL is shown in the Organizer and has the form
`http://<server>:<port>/<root>/users/<user>/<project>/<calculation>`.

On the data server, an `<EcceServer>` in its active `DataServers` file may set
`<RemoteSubmit>true</RemoteSubmit>` to permit server-side job submission. An
omitted setting means the server rejects remote submissions. Clients select
the route per server in Preferences > Data; each new choice defaults Off and
is stored in the user's `~/.ECCE/RemoteSubmit` file. A macOS or Windows client
can stay in local data mode and add a remote ECCE server: calculations on that
server can use remote submission while calculations in the local folder keep
the client-side route. The current client assumes its local username, DAV
username, and Linux SSH account name match. Local-folder calculations do not
support remote submission.
The launch request uses an authenticated SSH control session to the data
server; the worker owns a separate SSH connection to the compute host. Read
`docs/claude/services/remote-job-launch-request.md` for the versioned request
fields, identity mapping, and access checks. Read
`docs/claude/services/server-job-worker.md` for the per-user worker model,
connected submission boundary, and transient `AuthCache` handoff. Import the
separate credential frame with `AuthCache::pipeDataFor` filtered to the
calculation's data-server root, then import it with `AuthCache::pipeInData`,
which uses transient cache insertion and does not save credentials to the
session file. A headless
worker forwards libssh prompts through `RCommand::authPromptHook`; callbacks
may run on the SSH thread and must not call wx directly. Installing the hook
selects libssh so an OpenSSH askpass helper cannot bypass prompt forwarding.
`Launch::inputPrompt` lets a headless launch request manual scheduler IDs over
the same attached control session. Construct the client-to-data-server control
connection with `RCommand`'s final
`cachePassword=false` argument so that its password is neither read from nor
written to the shared `AuthCache`.

### A calculation

| Item | Contents |
|---|---|
| `.ecce-meta` | metadata, below |
| `Inputs/` | the input as launched: `orca.inp`, `g16.g16in`, `ecceqm.qmin`, `gromacs.mdp`, ... |
| `Outputs/` | the program's output (`*.out`, `g16.g16out`, `ecceqm.qmout`, `gromacs.gmxlog`, ...) and `eccejobstorelog.ecce_run_log`, the submit and monitor events |
| `Props/` | parsed results, one XML file per property, see "Properties" |
| `Parameters/` | the setup: `chemsys.mvm` (the structure), basis set, code parameters |

`Inputs/` and `Outputs/` are what the job read and wrote. `Props/` is what
ECCE parsed from `Outputs/`. `Parameters/` is what the GUI edited; the input
is generated from it when the calculation becomes Ready.

### .ecce-meta

One property per line pair, `ecce:<key>`, the value after two tabs. Keys that
matter when checking or launching:

| Key | Meaning |
|---|---|
| `state` | Created, Ready, Submitted, Running, Running?, Waiting for Login, Completed, Imported, Killed, Incomplete, Monitor Error, System Error (help page "Run states") |
| `runStatusReason` | why a calculation failed, was killed or is waiting |
| `application` | the code (ORCA, Gaussian 16, NWChem, MOPAC, GROMACS, ECCE-QM, ...) |
| `theory`, `runtype` | method and run type |
| `spinmultiplicity` | spin multiplicity |
| `annotation` | the user's note (set with `ecce-annotate`) |
| `launch_machine`, `launch_queue`, `launch_totalprocs`, `launch_maxwall` | the stored launch settings |
| `job_path` | the run directory on the compute machine |
| `progress` | fraction done while running |

Read it; do not write it. To set the `annotation`, use `ecce-annotate`.

**Is it safe to write `ecce:annotation` into `.ecce-meta` while the Organizer
or a job monitor has the calculation open?** Only if the write does what ECCE's
own does, and then it is no better than `ecce-annotate`. One `.ecce-meta`
holds the properties of every calculation in its folder (one line per
property: resource name, property name, type, value, tab-separated, with
backslash escapes for tab and newline). ECCE changes it by taking an exclusive
`flock` on `.ecce-meta.lock` in that folder, reading the whole file, changing
one property and replacing the file by renaming a temporary file over it, all
under the lock. A reader never sees half a file, because of the rename. A
writer that skips the lock can lose an update: a job monitor storing progress
or state in the same folder between your read and your rename overwrites your
change, or you overwrite its, and the state of a sibling calculation goes
wrong. A running Organizer also keeps the values it has read, so it shows a
hand-written annotation only when it next re-reads the calculation, and can
write its old copy back. Use `ecce-annotate`; it goes through the Organizer
when ECCE is running.

### Studies

An MD study (GROMACS, NWChem MD) is a project-like folder whose tasks
(Prepare, Optimize, Equilibrate, Dynamics, ...) are calculations. `linkbase.xml`
in the study holds the chain: a task takes its starting structure from the one
before it, so it can only be launched after that one has completed.

A GROMACS study task keeps the attached starting structure (under `Inputs/`)
and the run's result (under `Outputs/`) side by side. The MD editor's Inputs
page names both, **Starting structure** and, after a run, **Final structure**;
its hook `inputs` (`ECCE_TEST_MDED`) prints `structure: conf.gro; final
structure: ...`. A later task starts from the result, a rerun of the same task
from the attached file.

A GROMACS calculation from the user's own files is its own type,
`gromacs_md_run` (content type `ecceMdRun`, no MD editor; `launchjob apptype
URL` prints `GROMACS ecceMdRun gromacs_md_run`). Make it with File > New >
GROMACS Calculation from Files... in the Organizer, or the test hook
`gmxrun PARENT-URL MDP|- STRUCTURE|- TOPOLOGY|- [TPR]` (`ECCE_TEST_ORGANIZER`,
prints `ok <url>`). The .mdp is stored verbatim as `gromacs.mdp`, the topology
as `<name>.gmxtop`, the structure as `<name>.gro`, includes beside the
topology and a `.ndx` with them; a ready `.tpr` is stored as `run.gmxtpr` and
the job skips grompp. A `.pdb` structure is refused (convert with `gmx
editconf`). The calculation is left Ready; launch it as any calculation
(`launchjob mdsetup`, `launch`).

Your own files can also be a task of a GROMACS study, instead of Prepare:
File > Import Files into Study... (with the study selected) asks for the task
(Minimisation, Equilibrate, Dynamics) and the .mdp, .gro and .top; the hook is
`gmxstudyfiles STUDY-URL optimize|equilibrate|dynamics MDP GRO TOP` (prints
`ok <url>`). The task is Ready and follows the study's last task; a .tpr is
not accepted there.

Hand-offs: Duplicate and Duplicate with Final Geometry (hook
`duplicate URL [last|ask:start|ask:last|ask:cancel]`; with `last` the copy's starting .gro is the run's
final frame, Ready), New Calculations in Another Code from it to another code (hook
`anothercode TYPE SUFFIX FOLDER|- URL`: the final frame, charge 0,
multiplicity from the electron count), and to GROMACS from any calculation:
New Calculations in Another Code > GROMACS (from files), hook `anothercodegmx MDP GRO TOP
SUFFIX|- FOLDER|- SOURCE...` (one calculation per source, named source +
suffix, Ready; the source's final structure replaces the .gro's coordinates,
refused with the differing atom when the atoms or their order differ; box
kept, velocities dropped). Not a workflow step yet.

### The run directory

The run directory on the compute machine (`job_path`) holds everything the
job wrote, including files ECCE does not copy back (for example ORCA `.hess`).
`ecce-fetch` brings such files into `Outputs/`.

### A separate state directory

ECCE's settings, machine registrations and per-user service state live in
`$ECCE_REALUSERHOME/.ECCE`, which the launchers set to `$HOME`. For an
experiment, point both the home and the data folder somewhere disposable
before starting ECCE and the commands:

    export ECCE_REALUSERHOME=$(mktemp -d)
    export ECCE_LOCAL_DATA=$ECCE_REALUSERHOME/data
    ecce &

All commands below must run with the same two variables as the ECCE they talk
to. Other variables: the `ENVIRONMENT.md` file next to this one.

## Code packs: `ecce-pack` (preview, build option `ECCE_CODE_PACKS`)

**To add a computational code, write a pack: `docs/adding-a-code.md`** (example and
test: `tests/packs/example-foo`, `packs_example_foo`). Nothing in ECCE's own tree changes.

On by default (`-DECCE_CODE_PACKS=OFF`: every code is built in except LAMMPS,
which is then absent, and nothing below applies). **CP2K, CREST, ECCE-MD, ECCE-PW, ECCE-SE, Gaussian 16
(pack `G16`), the retired Gaussian 09 and 03/98 (`G09`, `G03`), GROMACS, LAMMPS, MARTINI, MLP, MOPAC, NWChem, ORCA, Quantum ESPRESSO and xTB come with ECCE**: every installer has them in `$ECCE_HOME/data/client/packs` (layer
`ecce`; the list is `packs/preinstalled.txt`), so nothing has to be installed.
Of such a pack one copy is used: the user's or the system's if it is newer,
else ECCE's (`in_use` in `list`). `remove` refuses one (7) and removes only a
copy of your own; `install` of the same version does nothing (0), of an older
one is refused (7); `update` puts a newer one into the user folder.
`tools/packs/package_check.py ECCE_HOME`
checks an unpacked package. A pack is a zip with
`manifest.json` holding the files of one code (format and layout:
`docs/claude/codereg/code-pack-manifest-format-475.md`). Search order for a
code's files: user, then system, then `ecce`, then built in.

    ecce-pack [--json] [--verbose] [--system] install ZIP|NAME
    ecce-pack update NAME | remove NAME | list | available | verify [NAME] | paths [--code NAME]

`--json` prints one object (`result`, `code`, `pack`, `version`, `location`,
`message`; `list` adds `packs`, each with its example sets in `examples` (`id`,
`title`), `paths` adds `files` with the layer of each
file; `available` adds `index` and `packs`, each with `name`, `version`,
`min_ecce`, `codes`, `size`, `installed` (version or null), `layer` and
`status`: `not-installed`, `installed`, `update` or `needs-newer-ecce`). Exit codes: 0 ok, 1 usage, 2 network or not in the index, 3 SHA-256
mismatch, 4 bad zip, manifest or layout, 5 needs a newer ECCE, 6 permission,
7 conflict, 8 not installed. `install --system` writes for all users (needs
rights). Nothing is written when a check fails; `remove` deletes only that
pack's folder and never a calculation.

**Changing a code that comes with ECCE** (site or user). A changed file put into
`$ECCE_HOME/data/client/cap`, `scripts/parsers` or `scripts/codereg`, as in
9.7.0, has no effect: the pack's file of that name is used, and ECCE writes
"... is not used: the code pack has ..." to its log. Copy the pack instead, change
the copy and raise `version` in its `manifest.json` above that of ECCE's:
`cp -r $ECCE_HOME/data/client/packs/ORCA /opt/ecce/packs/` (all users of the
machine; `~/.local/share/ecce/packs/` for one). `ecce-pack list` shows which copy
is `in_use`; `verify` names the changed files, as their checksums are ECCE's. The
whole copy is used, so after an update of ECCE make it again from the new pack: an
update with a higher version takes over, one with a lower version does not.
A code ECCE does not have may still be added to those folders of the install.

A pack may hold only ECCE scripts (python3/sh/bash/perl shebang, under `parsers/` or
`codereg/`) as executables; a native binary is refused (4). Scripts of your own that
need a code's files use `scripts/ecce_codefiles.py` (`code_file('parsers', 'ai.gauss09')`).

A pack can bring example sets (`examples <folder>...` in its `pack.txt`). After a restart
File > Open Example Calculations lists them after ECCE's own, as "<title> (pack <name>)".

**Gaussian-09 is a pack that comes with ECCE, not offered for new calculations**
(`retired yes` in `pack.txt`; also G03, with Gaussian-98): old calculations open and
re-parse, outputs import (the file list is `packs/G09/pack.txt`), and the build writes
`<build>/packs/G09-1.0.0.zip` with its `.sha256` (target `code_packs`; or
`tools/packs/build_pack.py packs/G09/pack.txt OUTDIR`). Without it, a stored Gaussian-09 calculation still lists,
shows its summary and opens in the Viewer; the Calculation Editor opens it
read-only with "Gaussian-09 is not installed: ... download the G09 code
pack (G09-<version>.zip) from <release page> and install it with "ecce-pack install <zip>"", and Launch stops with the same sentence before any
login. Organizer hooks (`ECCE_TEST_ORGANIZER`): `packs codes` (the codes New
offers, comma list) and `packs missing URL` (`none`, or `G09 | <sentence>`).
Tests: `apps_packs_missing`, `apps_packs_offered`, `packs_g09`, `packs_g03`.

**Place in the lists**: `<ListPlace group="md" order="25"/>` in the code's
`<ResourceType>` (a pack's `resource.xml`) sets where New, the editor's code
bar, Workflows and Preferences > Codes show it. Groups: `quantum`,
`semiempirical`, `solids`, `md`, `tools`; without a number the end of the group,
without the entry the end of `quantum`. `list="new|editor|workflow|preferences"`
limits an entry to one list. Test: `packs_list_order`.

**What the lists say about a code**: `<CodeEntry label= short= title= colour="#rrggbb"
state="core|experimental" text=/>` beside it; without it the code's name and grey.
`short` is the workflow button, the step name and the code in recipe files.
`noWorkflow="why"` / `noPreferences="why"` leave a code out of that list. LAMMPS
has a workflow button and a row in Preferences > Codes; like other codes it is
then hidden until ticked or registered on a machine. Test: `packs_code_entry`.

**Group in Preferences > Codes**: `<Category>Molecular dynamics</Category>` in the
`<ResourceType>` is the heading the code stands under (#1556); a new text makes a
new group after ECCE's own. A retired pack's block gets `Older versions` when the
pack is built (`retired yes` in pack.txt); none: Other. Test: `packs_code_entry`.

**MOPAC and `results.h5`:** MOPAC inputs carry `AUX(PRECISION=9,MOS=99999,XP,XS)` only when
`ES.Theory.SCF.ResultsFile` is 1 (Theory Details, "Results file for ECCE"; default on, set in
calculations made with 9.8 or later; absent in older ones, whose input stays byte for byte as in 9.7)
(`MOS=0` without Print molecular orbitals or above 2000 functions). `mopac.aux` is stored with the
outputs and supplies the Slater basis, orbitals, Hessian and masses of `results.h5`.
`basis/orthonormal` = 1 means S = 1: do not compute an overlap for these coefficients.
The energy is the heat of formation. The run log states when a `mopac.aux` was not
used and why; a job without `mopac.aux` gives `results.h5` from the parsed output. By hand:
`ecce-results convert mopac.aux results.h5`. CP2K: ECCE does not request `&MO_MOLDEN`;
a run that has it is converted with `ecce-results convert X.molden results.h5`, then
`ecce-results convert X.out results.h5`.
An ORCA IRC import has no orbitals in `results.h5` on purpose (they belong to the TS only, #751);
its `checks` note says so ("the orbitals belong to the transition state of this IRC; open IRC point 0
(the TS) to see them"), unlike "no MO coefficients", which means the parse found none.

**MOPAC is a pack** in a flag-ON build too, one that comes with ECCE (`packs/MOPAC/pack.txt`,
`<build>/packs/MOPAC-1.0.1.zip`): the install has none of its files and its
`<ResourceType>` is gone from the installed `ResourceDescriptor*.xml` (the
build writes those copies to `<build>/packs/descriptors/`; the block is the
pack's `config/MOPAC.xml`). Without the pack MOPAC is not offered and a stored
MOPAC calculation is read-only with "Install the MOPAC code pack (ecce-pack
install MOPAC)". In a flag-ON build's ctest every test runs with
`ECCE_PACK_DIRS=<build>/test-packs`, where the fixture `packs_install_built`
installs every pack the build made, so the launch tests find MOPAC as a user
would after `ecce-pack install`. Tests: `packs_mopac` (zip = the file list
`tests/packs/expected/MOPAC.files`; input, parse, importer and gensub goldens
from the pack), `apps_packs_missing`.

The `<ResourceType>` of **CP2K and Quantum ESPRESSO** is `resource.xml` in
`packs/<name>` and in no tree descriptor; a flag-OFF build installs it as
`data/client/config/codes/<name>.xml`. Tests: `packs_cp2k`, `packs_qe`,
`packs_g16`.

**Dialogs of a pack (#1571).** `tools/packs/build_pack.py` refuses a pack
whose `.edml` names a Theory or Run Type dialog without its `.dlg` in the pack's
`codereg/` (`foo.py` needs `codereg/foo.dlg`), with the sentence `<pack>:
cap/X.edml names the Theory dialog foo.py, and the pack has no codereg/foo.dlg`.
The test fixture `packs_install_built` then loads every installed pack's `.dlg`
with `ecce-dialog --inventory` for each theory and run type of its `.edml`.

**The index.** A flag-ON build writes `<build>/packs/packs-index.json` beside
the zips (`{"format":1,"packs":[{name, version, min_ecce, codes, size,
sha256, url}]}`, `url` relative to the index; `tools/packs/build_pack.py
OUTDIR --index` for any folder of zips). With
`ECCE_PACK_INDEX=<build>/packs/packs-index.json`, `ecce-pack available` lists
what can be installed and `ecce-pack install MOPAC` takes the zip the index
names, checked against its SHA-256. Test: `packs_index`.

**Packs to download.** The packs not in `packs/preinstalled.txt` (now Psi4,
OpenMolcas, GPAW) are in no package. The build copies their zips and
`.sha256` into `<build>/packs/downloads/` with a `packs-index.json` of their
own (`build_pack.py OUTDIR --downloads PACKSDIR`; CI artifact
`ecce-pack-downloads`); those files are uploaded as assets of the release.
With `ECCE_PACK_INDEX` unset, `ecce-pack available` and `ecce-pack install
Psi4` read
`https://github.com/FriendsofECCE/ECCE/releases/download/v<version>/packs-index.json`,
and a `-dev` build reads `.../releases/latest/download/packs-index.json`;
`ECCE_PACK_INDEX=` (empty) turns the index off. AutoDock Vina is built in,
not a pack. Test: `packs_downloads`.

Environment: `ECCE_PACK_INDEX` (URL, `file://` URL or local `packs-index.json`;
unset: the release's, see above),
`ECCE_PACK_DIRS` (user and system folders, `:`-separated; a third entry replaces
the packs that come with ECCE, to test a missing one), `ECCE_PACK_NO_NETWORK=1` (any download is exit 2). Log:
`~/.ECCE/logs/packs.log`. Tests: `ctest -L packs`; failing ones labelled
`packs-pending` wait for later stages of #475.

**LAMMPS (`packs/LAMMPS`, #1171) exists only as a pack**, which comes with
ECCE; a build without `ECCE_CODE_PACKS` cannot use it. So
far: Theory `FF/LJ` (Lennard-Jones and charges per element, no bonds),
`FF/ClayFF` and `FF/MINFF` (types, charges, bonds and angles assigned from a
mineral structure with a cell; water with ClayFF, or with MINFF through `Molecular` and a GROMACS Prepare folder, test `lammps_clay`) with run types Molecular Dynamics (NVE, NVT, NPT) and
Geometry (minimisation, optionally with the cell). Settings are always in
kcal/mol, Angstrom, fs, K and bar; `ES.Theory.LAMMPS.Units` (`real`, `metal`)
only chooses the unit style of the deck, and its header names the units.
`ES.Theory.LAMMPS.LJParameters` is `element epsilon sigma; ...`; an element
without an entry is an error, never a default. `ES.Theory.LAMMPS.Charges` is
`Na 1; Cl -1`, or `none` for neutral atoms; saying nothing, or leaving an
element out, is an error. An atom type, bond or angle the
force field has no parameters for is an error naming it. The deck `lammps.lmpin` holds
the atoms after its `quit` line; to run it by hand:
Analysis (#1484): `ecce-gmxanalysis <calc> groups|rdf|density|chains|rms|rmsf|gyrate|hbond` on a
calculation (ECCE fetches `lammps.lammpstrj` with the run, under the size limit) or a run
directory with the trajectory and the input, and `energy` from `lammps.lmpout` alone (the
terms `Temperature`, `Potential`, `Kinetic`, `Total`, `Pressure`, `Volume`, `Density` in
kJ/mol, K, bar, nm³, kg/m³, or reduced; `lammps_energies.py` reads the table; averages
from the start of production); select by `element:O` or force-field type `atom:Ob`. rms, rmsf, gyrate
and hbond take the bonds of the data (`lammps_mdsystem.py --bonds`), need real units, start
at production unless `--begin` is given, and refuse `rms --against calc`; test
`lammps_shared_analyses`. The job makes
speeds and displacements itself where the host has ECCE's `mdanalysis` and python3.
Without the trajectory file (examples, imports; any MD code, #1183) `groups`, `rdf` and
`density` use the stored GEOMTRACE, LATTICEVEC and FRAMETIME: select by `element:O` or
`molecule:H2O`; `notes` has "From the N stored frames". With neither, `error` says so.

    sed -n '/^# ecce-data begin$/,/^# ecce-data end$/p' lammps.lmpin | sed '1d;$d' > lammps.data
    lmp -in lammps.lmpin -log lammps.lmpout -screen none

A finished run stores the energies, temperature, pressure, volume and density
per step under the keys a GROMACS run has (kJ/mol, K, bar, nm^3, kg/m^3, ps),
the trajectory as `GEOMTRACE` and `LATTICEVEC` (at most 101 frames; all of them
stay in `lammps.lammpstrj` in the run directory) and `results.h5`.

Stages in one LAMMPS run (#1483; `ES.Runtype.LAMMPS.` before each key, all off by
default, not for KremerGrest): `StageMinimise` (`MaxSteps`, `ForceTolerance`),
`StageHeating` (`HeatingFrom` K, `HeatingSteps`; NVT up to `Temperature`),
`StageEquilibrate` (`EquilibrationEnsemble` NVT or NPT, `EquilibrationSteps`), then
production (`Ensemble`, `Steps`). `TemperatureRamp` with `FinalTemperature` changes
the temperature during production (NVT, NPT). The deck marks each stage with
`# ecce-stage <name>`, those of the dynamics with the step production starts at
(`before step N`, production's own `from step N`). Steps and time run
through all stages, the minimisation excepted; `MDSPEED` and `MDMSD` use production
only, and so do MD Summary's averages: `MDPRODSTART` (ps) is where production starts,
and a run without that property is averaged whole. The per-step vectors hold all
stages: leave out the rows with `TIMEVEC` before `MDPRODSTART` before you average
them. `scripts/parsers/md_stages.py` decides what
the stages are, for any MD code. `WriteRestart` with `RestartEvery` (steps) writes
`lammps.restart.1`/`.2` in turn and `lammps.restart.end`; `ContinueFrom` is a run
directory (its newest restart file is taken) or a restart file on the compute
machine, `Steps` then counts the steps to add and no other stage runs; cutoffs and
`TailCorrection` are those of the new calculation. ECCE does
not check that the restart file has the calculation's atoms. `PressureRamp` with `FinalPressure` (bar) changes
the pressure during production (NPT). `HoldSteps` (0 = none) adds steps at the end values after a
`TemperatureRamp` or `PressureRamp`; production, and with it the averages, is then the hold; refused with `ContinueFrom`.
`Restrain` (0/1) puts springs to the start position on `RestrainAtoms`
`all heavy atoms but water and ions` (theory Molecular only) or `atoms by number` (`RestrainNumbers`, `1-20, 45`), with `RestrainForce`
(kJ/mol/nm2) and `RestrainRelease` `after equilibration`|`in four steps` (a quarter after each quarter of the equilibration)|`never`; the first two need a stage
before production (`StageMinimise`, `StageHeating`, `StageEquilibrate`; the steps need the last);
refused with `Stretch`; dynamics only; test `lammps_restraints`.
GPUs (`launch_gpus`): gensub asks `lmp -h` and writes `-k on g N -sf kk` or `-sf gpu -pk gpu N`; a program without either
fails with a sentence; `LAMMPSGpu`, `LAMMPSGpuModules` in CONFIG as for GROMACS. Atoms held with the Builder's Fix Atoms do
not move in Molecular Dynamics and Geometry and are left out of the thermostat and the
temperature; refused with NPT, `Stretch`, `RelaxCell` and the theories Molecular and
KremerGrest; other constraint kinds are left out. Which kinds and run types a code takes:
`ConstraintKinds`, `ConstraintRuntypes` in its `.edml`. `Elastic` (0/1): elastic
constants from +/- strains in six directions, RunType Geometry (0 K, `ElasticStrain` 0.1 %; use `RelaxCell` 1) or
Molecular Dynamics (NVT, `ElasticStrainHot` 1 %; `Steps` is shared by 13 cells, at least 169 x `ThermoEvery`); results `MDELC11`, `MDELC12`,
`MDELC44` (cubic only), `MDBULK`, `MDSHEARH`, `MDYOUNGH` in GPa, the matrix with errors and warnings by
`ecce-gmxanalysis <calc> elastic`; test `lammps_elastic`. `Heat` (`no`, `fluctuations`, `gradient`):
thermal conductivity in W/(m K), production NVE or NVT. `fluctuations` (Green-Kubo, `HeatFluxEvery` 5 steps, about
25 fs or less) is for Lennard-Jones, EAM and molecules without long-range charges; `gradient` (Mueller-Plathe,
`HeatExchangeEvery` 100 steps) for every potential, but without rigid bonds and in a cell with right angles. Results:
`ecce-gmxanalysis <calc> heat [--plateau A,B]`, value, error and warnings as JSON or CSV; MD Summary has `MDKAPPA` and
`MDKAPPAERR` for `gradient` only; test `lammps_heat`. `Stretch` (0/1) changes
the cell's length during production (ensemble NVT or NVE): `StretchAxis` x|y|z, or xy|xz|yz for a shear (xy: y slides along x), `StretchBy`
`final strain` (`StretchStrain`, per cent, negative: compression) or `rate` (`StretchRate`,
fraction per ps), `StretchSides` free (zero pressure)|fixed. The run writes `lammps.stretch`;
stored are `STRESSSTRAIN` (GPa against %) and the slope up to 1 % strain in GPa, `MDYOUNG`
(sides free), `MDSTIFF` (sides fixed) or `MDSHEAR` (shear). `OwnLines` holds LAMMPS
commands of the user's own, `;` between them (not for KremerGrest). They are written
between `# ecce-own-lines begin` and `end`, after the velocities and before the first
stage of the dynamics, or before the minimisation of a Geometry run, and stay when other
settings change. Commands that change the run, its clock or its table are refused. Test: `lammps_stages`.

`FF/KremerGrest` is a bead-spring polymer melt in reduced Lennard-Jones units:
`ES.Theory.LAMMPS.Chains`, `ChainLength`, `BeadDensity`, and
`ES.Runtype.LAMMPS.ReducedTemperature`, `ReducedTimeStep`, `ReducedDamp`. The
calculation's structure is not used, nor are the other Runtype keys except `Steps`,
`Seed`, `ThermoEvery` and `FrameEvery`: no stages, no restart files, no `ContinueFrom`
(the dialogs do not show them). Results are `LJTEVEC`, `LJPEVEC`,
`LJTEMPVEC`, `LJPRESSVEC` and `LJDENSVEC`, without a unit; never quote them in
kJ/mol, K or bar. At launch
`lammps.launchpp` writes the chains to `ecce-structure.mvm` and Launch stores
them as the calculation's structure (#1202): atoms `X` with a bead type, lengths
in sigma (`length_unit: sigma`, `bead_types:`, `bead_list:` in
`Parameters/chemsys.mvm`). The frames are `BEADTRACE` (sigma), not `GEOMTRACE`; each has its box as
`LATTICEVEC`, also in sigma (`tests/md/box_test.py`).
`eccemd.launchpp` does the same for a box that ECCE-MD fills with copies (#1181):
after the launch the structure is the whole box with its cell, not one molecule.
Only a code whose `.edml` has `<SupportsBeads>true` takes such a structure; the
Calculation Editor, `ecce-launch` and every `ai.<code>` refuse the others.
The Launcher's **Threads per MPI process** needs `<SupportsThreadsPerProcess>true`
in the `.edml` (CP2K has it); without it a job from the Launcher runs with 1.

Theory `ReaxFF` (#1177) needs `ES.Theory.LAMMPS.Potential`: a file name of
`scripts/parsers/lammps_potentials.json` (`ffield.reax.cho`; the text after the
colon in the dialog may be left out), or `my own file` with
`ES.Theory.LAMMPS.PotentialFile`, a path on the machine ECCE runs on; that file is
put into the deck. The time step is `ES.Runtype.LAMMPS.ReactiveTimeStep` (fs,
0.25), not `TimeStep`; the units are always `real`. The job looks for LAMMPS's own
files in `LAMMPS_POTENTIALS` and the usual folders of the compute host. Dynamics
writes `lammps.species`; property `SPECIESTAB` is molecules against time (rows ps,
columns formulas), plotted in the panel `Molecules Against Time`. It writes `lammps.bonds` too:
property `FRAMEBONDS` has the bonded pairs of each `GEOMTRACE` frame (two atom
numbers from 1 a row, rows of 0 0 behind them), which Geometry Trace draws; without
that file the pairs come from the distances. Any code may write `FRAMEBONDS`
(test `lammps_frame_bonds`). A code pack brings
such a key and panel as data (`properties/` in the pack, no C++; see
`docs/claude/codereg/code-pack-manifest-format-475.md`). `lmp` needs the REAXFF package, which
Debian's lacks. Test: `lammps_reaxff`. Class example with its results:
`packs/LAMMPS/examples/hydrogen-burning` (source tree only, not in the example sets);
`make_example.py OUTDIR` runs it, `make_example.py --store OUTDIR` thins the run into
`results/`. Test: `lammps_example`.

Theory `MachineLearned` (#1177): `ES.Theory.LAMMPS.Potential` is a `.snapcoeff` or
`.ace` file of `lammps_potentials.json`, or `my own file` with `PotentialFile`:
`.snapcoeff` (its `.snapparam` beside it; `ES.Theory.LAMMPS.SnapCore`, two distances
in Angstrom, for the ZBL repulsion it was fitted with), `.yace`/`.ace`, or a MACE
`.pt` already converted (`mace_create_lammps_model FILE --format=mliap`), an absolute or `~/` path on the
compute host, written as `# ecce-model NAME PATH` and linked by the job. The job stops
before the run when `lmp -h` lacks the pair style. Debian's `lmp` has none of
them, conda-forge's has `snap` and `pace`. MACE has not been run. The list is made by
`tools/packs/lammps_potentials.py --write`. Test: `lammps_learned`.

Theories `EAM`, `MEAM`, `Tersoff` and `StillingerWeber` (#1481) take
`ES.Theory.LAMMPS.Potential` in the same way (`Cu_mishin1.eam.alloy`, `*_u3.eam`,
`SiC.meam`, `Si.tersoff`, `Si.sw`), or `my own file` with `PotentialFile`; MEAM then
also needs `ES.Theory.LAMMPS.MeamParameterFile` for more than one element. The units
are the file's (`metal`); `Units` and `Cutoff` are not used, `TimeStep` is (fs).
Without a potential `ai.lammps` stops and names those that cover the structure.
`tools/packs/lammps_potentials.py` compares the list and the dialogs' choices with a
LAMMPS folder of potentials; `--write` updates them. Example:
`packs/LAMMPS/examples/copper-expansion/make_example.py`. Tests: `lammps_metals`,
`lammps_example`.

The user's page is the pack's `lammps` help page (**Help > ECCE Help**, at the
end of the contents, while the pack is installed).

Theory `Molecular` (#1482) runs a system prepared for GROMACS (AMBER, GAFF, OPLS-AA,
CHARMM with its CMAP torsion maps). `ES.Theory.LAMMPS.PreparedSystem` is the folder of a GROMACS
Prepare, Optimize or Dynamics on the machine ECCE runs on (topology and `.gro`). The force
field files are looked for in that folder, then in an installed GROMACS (`GMXLIB`, `GMXDATA`,
`gmx` on the PATH, `/usr/share/gromacs/top`), then in the copy that comes with ECCE
(`$ECCE_HOME/data/gromacs-top`: GROMACS 2025.2's fifteen force fields, unchanged), so GROMACS
need not be installed (#1550; tests `lammps_shipped_ff`, `lammps_molecular`). `ECCE_GROMACS_SHARE`, when
set (even empty), replaces the share folders (`:`-separated); empty, with `gmx` off the PATH and
`GMXLIB`/`GMXDATA` unset, it makes a machine with GROMACS behave as one without. `ES.Theory.LAMMPS.Constraints` is
`h-bonds` (default, for 2 fs) or `none`; water is always rigid, except while minimising.
The calculation's own structure is ignored and replaced by the prepared atoms at the
launch. `ES.Theory.LAMMPS.PreparedCutoffs` = `as in the GROMACS run (.mdp)` (what the dialog starts with)
takes cutoff, force or potential switch, shift and dispersion correction from the newest `.mdp` in the folder;
`those given below` (also when the key is missing) uses `Cutoff` and `TailCorrection` with a plain cutoff. The
deck's comment `# here:` says what is used, `# not as in GROMACS, ...` what differs (Input Checker: UNSURE, `cutoffs`). Four-site water (TIP4P, TIP4P-Ew, TIP4P/2005, OPC)
uses LAMMPS' `tip4p` styles: three atoms per water in the deck and the trajectory, the site's charge on O.
Five-site water, virtual hydrogens, active position restraints and free-energy states are
refused by name; bonds with hydrogen on an atom that has four (methane) stay flexible, and a `TimeStep` above 1 fs is then refused.
Test: `lammps_prepared`.

`ES.Theory.LAMMPS.SystemSource` (#1550) = `a GROMACS run folder` (default, also when the key
is missing: the folder above) | `a box of molecules` | `the structure shown, as a mineral (MINFF)`.
The last two need no GROMACS: ai.lammps (`lammps_built.py`) writes `topol.top` and `conf.gro`
into a temporary folder each time the deck is written and reads it as a prepared folder,
with the cutoffs of Theory Details. Box keys, as GROMACS Prepare's box (`gmx_box.py`, now in the
core install): `BoxForceField` (oplsaa | amber99sb-ildn | charmm27 | gromos54a7), `BoxWater`
(spce | tip3p | tip4p | tip4pew | spc), `BoxKind1` (water | salt | lj | mol), `BoxN1`, `BoxKind2`
(none | ...), `BoxN2`, `BoxDensity` (g/cm³), `BoxAtom1`/`BoxAtom2` (lj: name σ/nm ε/(kJ/mol)
mass), `BoxMolecule1`/`BoxMolecule2` (mol: path of an `.itp` with the `.gro` of one molecule
beside it); salt N is that many NA and CL each; at most 100 000 atoms. Molecules that do not
fit give `# not as asked, ...` (Input Checker: UNSURE, `system`). Mineral keys: `MineralAngle`
(0 | 250 | 500 | 1500), `MineralWater` (opc3 | opc | spce | tip3p | tip4pew); `minff_topology.py
system` types the structure: O with two H within 1.25 Å is water, lone Li Na K Rb Cs F Cl Br I
are ions, the rest the mineral. Ions (what GROMACS Prepare gives `genion`) are added on the client
with `MineralIons` (none | to neutralise | to neutralise, with salt; default none, the deck is then
unchanged), `MineralSalt` (mol/L, default 0.15, used with salt), `MineralCation` (Na | Li | K | Rb | Cs | Mg | Ca),
`MineralAnion` (Cl | F | Br | I) and `MineralIonDistance` (nm, default 0.6): `md_ions.py` counts as genion does
(salt pairs from concentration times box volume, then ions of one sign for the charge of the
structure from `minff.json`), swaps waters for ions (each at least that far from the mineral and
from earlier ions, minimum image, fixed random seed) and rewrites `[ molecules ]`; the deck says
`+ N Na, M Cl ...`. Too few waters: the build stops and names the distance. Proteins stay on a GROMACS Prepare. Test: `lammps_built_system`
(no gmx, GMXLIB, GMXDATA or GROMACS share folder; the same deck and energy as the folder route);
`lammps_mineral_ions` (placement rules, and the counts against `gmx genion` when gmx is installed).

A folder of Martini 3 beads (every bead type has a mass of 36, 45, 54 or 72) takes the same
route (#1207); the settings are then Martini's, whatever `Cutoff`, `KspaceAccuracy`,
`TailCorrection` and `Constraints` say: Lennard-Jones shifted at 11 Angstrom, reaction field with epsilon_r 15.
`ES.Runtype.LAMMPS.BeadTimeStep` (20 fs), `BeadTempDamp` (1000 fs), `BeadPressDamp`
(4000 fs) and `BeadCellShape` (`semi-isotropic`, `isotropic`, `anisotropic`) replace `TimeStep`,
`TempDamp`, `PressDamp` and `CellShape`. Make the folder with
`python3 packs/MARTINI/parsers/martini_bilayer.py --lipids POPC:24,CHOL:8 --out DIR` (source tree);
its positions are a grid, so minimise and start with a short step, or run its `run.sh` with GROMACS first.
Cholesterol is one rigid body (`fix rigid/small`); hinged constraints, other virtual sites and
bonds that are not harmonic are refused with the molecule's name. Test: `lammps_martini`.

Without ECCE's editor, after `gmx grompp ... -pp processed.top`:

    python3 $ECCE_HOME/scripts/parsers/lammps_molecules.py processed.top conf.gro run.mdp folder

writes `lammps.data` and `forcefield.lmpin` (for `include`); what LAMMPS has no form
for is refused by name.

Tests: `lammps_molecules`, `lammps_input`, `lammps_results`, `lammps_beads`, `lammps_data` and `lammps_runs` (need `lmp`; `gmx` for the
comparison), `packs_lammps`, and in a
build with packs `launch_lammps`.

**NWChem MD Plots** (#869) draws the `.prp` and `.pmf` files among an NWChem MD
calculation's outputs. Scene command `mdfiles <command>` (panel open): `state`;
`plot properties|energy|coordinates|energies` (the last three from `.pmf`); `x NAME`,
`y NAME;NAME` (names as in the `.prp` file), `logx on|off`, `logy on|off`,
`style points|lines|both`; `directive N`, `frames 001,002|all`, `separate on|off`;
`csv <path>`, `png <path>`. Each logs `BUILDER: mdfiles plots=.. curves=.. points=..
x=[label] y=[label] text`, or `failed: reason`.

**ECCE-PW (#1032) is the built-in plane-wave code for teaching** (`docs/pw/README.md`),
the pack `packs/ECCE-PW` that comes with ECCE; it runs on `localhost` without
registration (a build with `-DECCE_OFFER_PW=OFF` leaves it out). Dispersion: `ES.Theory.PW.Dispersion`
(the key of Quantum ESPRESSO), `None` (default) or `Grimme D3 (Becke-Johnson damping)`, input line
`dispersion d3bj`; PBE only, refused with LDA. `EDISP` is its energy (Hartree), already in `TE`; forces,
stress and relaxation include it. No three-body term, which pw.x adds by default. Collinear spin:
`ES.Theory.ECCEPW.Spin` (0/1), `.StartMoment` (Bohr magnetons for Fe, Co, Ni, Mn, Cr, O; 0: Fe 3, Co 2,
Ni 1, Mn 4, Cr 3, O 1, others 0.5), `.FixMoment` and `.TotalMoment`. A multiplicity above 1 switches spin on with
total moment multiplicity - 1 (a doublet of an odd metal cell does not). The density of states with spin
stores `DOS` (the sum), `DOSALPHA` and `DOSBETA`; the Input Checker finds a start moment for an absent element and a total moment
of the wrong parity.
Settings: `ES.Theory.PW.*`
as for Quantum ESPRESSO (k-points with `Automatic (from the cell)`, `Occupations`, `Smearing`, `Degauss`,
`EcutWfc` in Ry), `ES.Theory.ECCEPW.Functional` (PBE, LDA), `.CutoffLevel` (Low,
Normal, High, Own value), `.Device` (**Compute on**: `Automatic`, `Processor`,
`Graphics card (NVIDIA)`; input `compute_on automatic|processor|card`, absent = processor; the card does early iterations only, the results are the same); run types Energy (`ES.Runtype.ECCEPW.Bands`,
`.BandPath`, `.BandSteps`; `.Dos`, `.DosGrid` as `n1 n2 n3` (empty: twice the SCF's), `.DosWidth` in eV, 0: tetrahedra; `.DosByElement`) and Geometry (`ES.Runtype.PW.OptimizeCell`,
`ES.Runtype.ECCEPW.Pressure` in GPa), Vibration and GeoVib (`ES.Runtype.ECCEPW.VibStep`, the displacement in
Angstrom, 0.01): Gamma-point modes of the cell as `VIBFREQ` and `VIB`, the three translations first with frequency 0,
then the 2 or 3 rotations of a single molecule in vacuum, also 0 (images at least 4.5 Angstrom apart; the output has their values before);
no infrared intensities, no LO-TO splitting. 28 elements. A `Charge` is made neutral by a uniform background
(input `charge`); the energy depends on the cell size, and the stress and `OptimizeCell` are refused with it.
Results have the property keys of Quantum ESPRESSO (`TE`, `EGRADVEC`, `STRESS`,
`PRESSURE`, `GEOMTRACE`, `LATTICEVEC`), and in eV `EFERMI`, `HLGAP`, `BANDGAP` (on
the path), `KEIGEN` with `KPOINTS`, `BANDS` with `BANDPATH` (row labels: corners; with spin the spin-up block, the majority spin), and with spin `TOTALMAG`, `ABSMAG` (Bohr magnetons per cell, scalars).
`BANDFILL` is the number of filled bands on the path (absent for a metal). `DOS` is a table (rows: energy points; columns: energy in eV, states per eV and cell, states below), no code name.
The **Band Structure** panel (Properties, Orbitals; reads `BANDS`, `BANDPATH`, `DOS`,
`EFERMI`, `BANDFILL`, `BANDGAP`, no code name) plots them; Builder script commands
`bandcsv <path>`, `bandpng <path>`, `bandwindow <from> <to>` (eV, relative to the plot's
zero; `to` <= `from` shows all) export and set the window without a dialog, `bandopen` is **Open in window...**
(energy window and export are under **Options**). Blue is filled, orange empty: whole bands when there is a gap, else every curve (the `DOS` too) is cut at `EFERMI`; the exported tables are not cut. With two spins (`BANDSBETA`) spin down is dashed, and `bandcsv` writes it to `<name>-down.csv`. With a `DOS` the plot is drawn beside the bands on one energy axis, `bandcsv` writes it to `<name>-dos.csv` too, and a calculation with only `DOS` opens the panel too (the zero is `EFERMI`, else as stored).
The early SCF iterations run in single precision, the last ones and all results in double; `ECCE_PW_SINGLE=0` in the environment of the run keeps
everything in double (for tests). In a relaxation with atoms marked `fixed` the net force stays in the forces (`Net force kept` in the output): they do not add up to zero.
`VERSION` is that of the program. A finished `*.epwout` run elsewhere can be
imported; crystal and settings come from the output alone.
The Input Checker (`verifyinput -c ECCE-PW`) warns of an unknown keyword, a pressure without `relax cell`,
missing or wrong k-points, an element without a pseudopotential, an odd electron count without smearing
and a zero cutoff; its help page is `ecce-pw.md`. A cell of metal atoms only with
`Fixed (insulator)` occupations gets `ai.eccepw warning [kpoints]` when the input is made (an odd number of
electrons is refused): set `ES.Theory.PW.Occupations` to `Smearing (metal)`. Finished runs with bands and density of
states, `aluminium_bands`, `silicon_bands` and `sodium_chloride_bands`, are in General Chemistry, topic Metals,
semiconductors and insulators; `tools/examples/make_pw_bands.py ECCE_PW` runs them again (stored copies: `preparse.py genchem`).
A relaxation that ends collapsed (volume halved or doubled, two atoms closer than 0.5 Å) writes a `WARNING:` line after `Relaxed in`/`NOT RELAXED` in the output; grep for it.

**Quantum ESPRESSO band structure (#153)**: Energy run type, settings `ES.Runtype.PW.Bands` (0/1),
`ES.Runtype.PW.BandPath` (empty: the lattice's usual path; else `L 0.5 0.5 0.5; G 0 0 0; X 0.5 0 0.5`,
reciprocal lattice vectors) and `ES.Runtype.PW.BandSteps` (points per line, default 20). One job runs pw.x twice
(SCF, then `calculation = 'bands'`); `ai.qe` writes both inputs into one file, split at the line
`! ecce-bands`. The machine's `QuantumESPRESSOCommand` needs `$inFile` and `$outFile`. `ai.qe` refuses
a malformed path, fewer than 1 point per line and a UPF without `z_valence`; an SCF that does
not converge fails the job (241). Results are the keys of the ECCE-PW band structure above (`BANDS`,
`BANDPATH`, `BANDFILL`, `BANDGAP`, `KEIGEN`, `KPOINTS`, `EFERMI`); `CPUSEC`/`ETIME` are the sum of both runs.
With spin (multiplicity above 1 or Unrestricted) `BANDS`/`BANDFILL` stay spin up and spin down is added as `BANDSBETA`
and `BANDFILLBETA`; `DOS` stays the sum and `DOSALPHA`/`DOSBETA` (same columns) hold the spins. With fixed occupations
`ai.qe` writes ` moment N` on the `! ecce-` line, as pw.x does not print it, so that the filled bands per spin are known.
The panel draws spin down dashed and the DOS as two curves with a key; `EFERMI` is the one pw.x prints (spin up of two).
The names follow the `*BETA` keys of the open-shell codes, so ECCE-PW can use them later.
`ES.Runtype.PW.DosByElement: 1` (with `.Dos: 1`) also runs `projwfc.x`, which must stand beside `pw.x` (#704). It stores `DOSELEMENT`,
with spin also `DOSELEMENTALPHA` and `DOSELEMENTBETA`: the rows of `DOS`; columns `Energy` (eV), then one per element,
site and shell, `Element/Site/shell` (`Mg/Mg1/s`; the site is the CIF label, else element and number; a cell with more than 24 sites
keeps its elements; runs before 9.8 have `Mg` or `Fe1` alone), in states per eV and cell. Their sum is a
little below `DOS` (states outside the atomic orbitals). A failure of `projwfc.x` is one line in `ecce.submit.log`; the job does not fail.
`bandcsv` adds the columns `<label> per eV` (with spin also `<label> spin up per eV`, `<label> spin down per eV`).
CP2K, run type Energy: `ES.Runtype.GPW.Dos: 1`, `.DosNLumo` (empty orbitals, -1: all; a number above what the basis holds, basis functions minus occupied orbitals, is lowered to it with an `ai.cp2k warning`, since CP2K would abort after the SCF) and `.DosWidth` (eV) write `&PDOS` with one `&LDOS`
per site; the same properties come from the `.pdos` files, also those of a deck written by hand (by kind). CP2K splits every orbital
completely, so the parts add up to the total. ECCE-PW: `ES.Runtype.ECCEPW.DosByElement: 1` (with `.Dos: 1`; input `dos_projected yes`, `dos_sites NAME...` one name per atom)
stores the same properties with every shell; the output has the last column `none` (what no orbital holds, not stored), the states of each atom and
shell below the Fermi level or in the filled bands, and `spilling`, the share of the filled states that no atomic orbital (`PP_PSWFC`) holds.
`ecce-periodic dos CALC [--by element|site|shell] [--element X] [--csv|--json]` prints the curves on the stored energies.
`ecce-periodic charges A B [--scheme hirshfeld|mulliken] [--tolerance 0.8] [--csv|--json]` prints B - A per atom, per element and per
site label. It first finds the common shift of the origin of B that pairs the most atoms, then pairs the atoms of each element with the
least sum of squared distances; the shift and the largest distance are printed (`shift_angstrom`, `largest_distance_angstrom`).
`other_shifts_fit: true` means that equivalent sites can be exchanged. Atoms without a partner are listed apart. Exit status 1 with the
reason when the axes differ by more than 15 % or 10 degrees, or fewer than two thirds of the smaller cell find a partner.
In the Builder the charge panels (Hirshfeld, Mulliken) of a periodic cell have **Compare With...**: the chosen calculation is A, the open one B;
the atoms are coloured by B - A, atoms without a partner are grey. **Show Values** gives the charges back, and without **Show in viewer** or with the panel closed the atoms have the colours of the elements.
Scene script: `chargediff URL PANEL NAME`, `chargevalues PANEL NAME`, `atomcolours TAG` (prints them).
The list above the band plot chooses the curves (`Elements`, `s, p, d`, `Mg: site labels`, `Mg: s, p, d`); script: `bandsplit [NAME]`, without a name it prints the list.
The gap is that of PBE (silicon 0.60 eV against 1.1 measured). Help: `qe-choosing-settings`, `band-structure`.

**ECCE-MD (#1031)**, the pack `packs/ECCE-MD` that comes with ECCE, runs on
`localhost` without registration (`$ECCE_HOME/bin/ecce-md input`, keywords in
`docs/md/README.md`; a build with `-DECCE_OFFER_MD=OFF` leaves the code out). `importfile` of its
`eccemd.mdout` needs `ecce-parse-traj.txt`, or `eccemd.mdin` and `eccemd.gro`, in the same folder. It is the
built-in classical MD engine for teaching: noble gases, water, NaCl, methane,
ethane, propane, methanol and mixtures. Theory `FF/BuiltIn`, run types Molecular
Dynamics and Geometry, on `localhost` with nothing to register. A structure with
a rectangular cell is the box; one without is copied into a box:
`ES.Theory.ECCEMD.Copies` (500) at `ES.Theory.ECCEMD.Density` (g/cm3, 1.0).
Others: `ES.Theory.ECCEMD.WaterModel` (`SPC/E (rigid)`, `TIP3P (rigid)`,
`SPC/Fw (flexible)`), `Cutoff` (Angstrom), `TailCorrection`;
`ES.Runtype.ECCEMD.Ensemble` (`NVE`, `NVT`, `NPT`), `Temperature` (K), `Pressure`
(bar), `TimeStep` (fs), `Steps` (production), `ThermoEvery`, `FrameEvery`, `Seed`, and for
Geometry `ForceTolerance` (kJ/mol/nm) and `MaxSteps`. Stages before production, with the
words of LAMMPS: `StageMinimise` (1) with `MaxSteps` (5000), `StageEquilibrate` (1) with
`EquilibrationSteps` (0 or absent: a fifth of `Steps`) and `EquilibrationEnsemble` (`NVT`;
absent: `NPT` if `Ensemble` is). They come on top of `Steps`; `MDPRODSTART` (ps) is where
production, and every average, starts. `StageEquilibrate` 0 averages from the start.
`ecce-gmxanalysis` `rdf` and `density` start there too, of ECCE-MD and LAMMPS runs, and so do the averages of
`energy` of an ECCE-MD or LAMMPS run (JSON `begin`, `averages_from`; the series stays whole); `--begin 0`
includes the equilibration. A molecule without
parameters is an error that names it, never a guess. Class examples (#1183; argon
as gas (120, 300 and 1000 K), liquid and solid, water, speeds of four noble gases) with input, purpose
text and results are in the source tree, `src/md/examples`; the runs are in the
General Chemistry set, topic Gases, liquids and solids (`argon_gas`, `argon_gas_120K`,
`argon_gas_1000K`, `argon_liquid`,
`argon_solid`, `noble_gas_speeds`, `water_liquid`); `make_examples.py OUTDIR --program ecce-md --mdanalysis mdanalysis` runs and
checks them (`--seeds 8`: eight starts of each, with mean and spread, as quoted in the
texts). After the velocities each line of `eccemd.gro` has the box lengths the
molecule has crossed (`x + n * box` is its path), so D of a gas is right at any
`FrameEvery`. GROMACS trajectories do not say this: `mdanalysis` prints `warning, ...
probably too small` when more than 0.5 % of the steps between frames exceed 0.4 of the
box edge; write frames more often. Tests: `eccemd_input`,
`eccemd_examples`, `eccemd_code`.

**ECCE-MD's beads as a calculation (#1519)**: theories `FF/KremerGrest` and `FF/CookeLipid`, run type
Molecular Dynamics only. `ES.Theory.ECCEMD.Chains` (50), `ChainLength` (20), `BeadDensity` (0.85); or `Lipids`
(164), `LipidBoxEdge` (10), `LipidBoxHeight` (16), `LipidStart` (`random places`, `ready bilayer`).
`ES.Runtype.ECCEMD.ReducedTemperature` (1.0; lipids 1.1), `ReducedTimeStep` (0.005), `ReducedDamp` (2.0), `Steps`
(50000, the first fifth is not averaged), `ThermoEvery`, `FrameEvery`, `Seed`. A structure is needed but not used:
the launch stores the beads. Results, as for the LAMMPS melt: `LJTEVEC`, `LJPEVEC` (per bead), `LJTEMPVEC`,
`LJPRESSVEC`, `LJDENSVEC`, frames in `BEADTRACE` (sigma). Bond length, end-to-end distance and radius of gyration
are at the end of `eccemd.mdout`. `ecce-gmxanalysis` gives `groups`, `rdf`, `density` and `energy` (per bead), and `chains` (Rg and end-to-end over the trajectory, #1208), in
reduced units; select `element:X`, `atom:head`. `mdanalysis --eccemd eccemd.mdin --traj eccemd.gro` prints speeds and
D in sigma and tau (the job leaves them in `ecce_md.out`) and writes no file for the panels. Runs made before the
input had `# ecce-type` lines are refused. Tests: `eccemd_beads`; inputs in `tests/md/ecce_golden/beads-*.mdin`.

**The input of beads in `ecce-md`**: `units lj` comes first (both bead models bring it): lengths in sigma, energies
in epsilon, time in tau, `temperature` as kT. It sets time step 0.005, `skin` 0.4, friction time
(`thermostat_tau`) 2 and `thermostat langevin` (the other is `rescaling`, which `npt` needs).

| Keyword | Meaning |
|---|---|
| `model kremer-grest` | type `bead`, for polymer melts |
| `model cooke-lipid` | molecule `lipid` (`head`, `tail`, `tail`); sets time step 0.01 and friction time 1; it forms bilayers at `temperature 1.1` |
| `chain NAME TYPE N [K R0]` | a chain of N beads with FENE bonds (30, 1.5) |
| `scatter MOLECULE N` | N at random places, through each other; `push_steps` (10000) steps push them apart first |
| `box density D` | a cube for what `scatter` and `fill` put in it |
| `lj_cutoff wca` | pairs only repel; the cutoff follows, so give none |
| `attraction TYPE TYPE EPSILON WIDTH` | attraction beyond the contact distance; replaces that of the model (0 turns it off) |
| `fene I J K R0`, `spring I J R0 K` | within `molecule`: a bond that cannot reach R0; a spring whose two beads still repel each other |

A membrane from a random start (about half a minute on two threads):
`model cooke-lipid`, `box 10 10 16`, `scatter lipid 164`, `runtype md`, `ensemble nvt`, `temperature 1.1`,
`steps 50000`, `trajectory lipids.gro`, one per line. All of three seeds gave a bilayer, two of them flat across
the short edges. A sheet across the box needs about 1.2 sigma^2 per lipid and side: choose the edges by that, and
the third edge longer. Bigger is less certain: 320 lipids in `box 14 14 14` gave a flat sheet for one seed of three;
the others stayed tilted or branched for 150000 steps, so try another `seed` rather than more steps.
Tests: `md_beads`, `md_beads_melt`, `md_beads_sheet`, `md_beads_lammps`.

## Commands

The `ecce-launch`, `ecce-terminate`, `ecce-reconnect`, `ecce-fetch`,
`ecce-annotate`, `ecce-rerun`, `ecce-move`, `ecce-copy`, `ecce-mkdir`, `ecce-rename` and `ecce-workflow` commands do not start ECCE; they ask the running Organizer to act, so ECCE has
to be running with the same data mode. Without it they print `ECCE is not
running: start ECCE first` and do nothing. A calculation is given as a folder
(local data) or a URL (data server). One line is printed per calculation.

On Windows these programs are `bin\ecce-*.exe` in the ECCE folder
(`%LOCALAPPDATA%\Programs\ECCE` for a per-user install) and run from any
Command Prompt without ecce.cmd's variables: unset, `ECCE_HOME` is the folder
above the program's `bin`, `ECCE_REALUSERHOME` is `%USERPROFILE%`, and the
data mode is ecce.cmd's (a server session if `siteconfig\RemoteServer\DataServers`
or `%USERPROFILE%\.ECCE\RemoteServer\DataServers` exists, otherwise the
Preferences local data folder, default `%USERPROFILE%\ecce-local`).
`ECCE_LOCAL_DATA` set in the prompt overrides that.

Exit codes of `ecce-launch`, `ecce-terminate`, `ecce-reconnect` and
`ecce-fetch`: 0 everything done; 1 something was not done; 2 no
running ECCE session; 3 the Organizer is busy with a Launch Selected batch
(try again later); 4 no answer within the time limit (it may have been
carried out: check before repeating); 5 the Organizer ended before answering;
64 usage error. `ecce-annotate`, `ecce-rerun`, `ecce-move`, `ecce-copy`,
`ecce-mkdir` and `ecce-rename` use the same codes without 3.
`ecce-workflow`: 0 done, 1 refused or no answer, 2 no running ECCE, 64 usage.

### ecce-launch

    ecce-launch [--accept-large-qm] [--move] [on=MACHINE] [profile=NAME] [queue=QUEUE] [wall=H:MM] [procs=N] [gpus=N[:TYPE]] <calculation>...

Submits Ready calculations with the rules of **Run Mgmt > Launch Selected**,
using the settings stored in each calculation unless overridden. `--move on=M`
instead moves a Submitted calculation whose Slurm job is still pending: the job
is cancelled and submitted on M (a refusal prints "not moved: ..."). `on=` and
`profile=` choose a registered machine and allocation profile; `queue=` and
`wall=` replace the stored values. A queue on a machine for which ECCE knows no
scheduler is refused ("ECCE knows no scheduler on MACHINE"): the job would run
directly on the machine, on a cluster on its login node. Set the scheduler and
its queues on the Queues tab of Register Machines. A machine or queue added to
`~/.ECCE/MyMachines` or `~/.ECCE/Queues` is seen without a restart. `procs=N` sets the core count (refused
outside the queue's processor limits). A calculation with no stored core count,
such as one `ecce-series` made from a never-launched template, needs `procs=`
or `on=`; `on=` fills the machine's default from Machine Preferences and prints
a note. Without either it is refused. `gpus=N` or `gpus=N:TYPE` (#526) sets the
GPUs the job requests and stores them with the calculation (`launch_gpus`,
`launch_gputype`), so reruns keep them; `gpus=0` drops a stored request. More
than the queue's `maxGpus` is refused, for a stored request as well as a
`gpus=` given now (#1464); a queue with no GPUs registered, or a
type not in its `gpuTypes`, gives a note and launches anyway. GROMACS then runs
`mdrun -ntmpi 1 -ntomp <procs> -nb gpu -pme gpu -bonded gpu` (`-pme auto
-bonded auto` when the .mdp's integrator is not `md`; never `-update gpu`) as
one task with every core (`--ntasks=1 --cpus-per-task=<procs>`) on one node
and one GPU: more GPUs or nodes are reduced to one with a note in the script
and a launch warning; a `$gpuType:$gpus` header line with type Any becomes
`$gpus` (#1464), with `GROMACSGpu`/`GROMACSGpuModules` when set; the launch warns (never
blocks) when GPUs are asked for another code or the GROMACS program/modules do
not look like a GPU build (no `cuda`, `gpu`, `sycl`, `hip`, `rocm`, `opencl`).
The Launcher's **GPUs:** field does the same (script hook: `gpus N [TYPE]`). Output per calculation: `name: job id N` or
`name: not launched: reason`; `name: note: ...` lines say which setting was
filled in or dropped (for example no stored queue). Each line comes as soon as
that calculation is submitted (#1504), so read the output as a stream. The
command waits while the batch goes on, also behind another batch, and ends with
exit 4 only when nothing has happened for 10 minutes. SIGINT (Ctrl-C) finishes
the calculation in hand, submits no more and prints `Submitted: ...` and
`Not submitted: ...` on stderr; a second SIGINT leaves at once (exit 4) and
also names those with no answer yet: check them before launching again. A
killed command (SIGTERM) does not stop the batch in the Organizer.

    ecce-launch ~/.ECCE-local/users/local/Examples/water-opt
    ecce-launch on=cluster queue=short wall=2:00 proj/calc-1 proj/calc-2
    ecce-launch on=Kebnekaise queue=batch procs=24 gpus=1:h100 proj/md-run

### ecce-rerun

    ecce-rerun [--last-geometry] [cores=N] [wall="D H:M"] [basis=EL:SET,...] [on=MACHINE] [launch] <calculation>...

Uses the Organizer's **Duplicate**: copies the full setup
(structure, code, theory, basis, run type and launch settings) into the same
folder, removes the copy's results and makes a finished, killed or failed
calculation Ready. A copy of an imported or Created calculation (a stored
example, say) gets its input deck written and is Ready when its settings are
complete as the Calculation Editor judges them (structure without open bonds,
a cell where the code needs one, a basis covering every element); otherwise
it is Created. The original stays untouched. Names are `<name>_r2`,
`_r3`, and so on, taking the first free name. Submitted, Running and Waiting
for Login calculations and non-calculations are refused with their reason.

`--last-geometry` uses **Duplicate with Final Geometry**
instead: the copy starts from the last geometry in the calculation's stored
geometry trace, and its annotation begins `continued from <name> (last
geometry)`. The copy of a finished search from two ends (QST, NEB, Two Ends) has
no reactant and product and the run type IRC (frequencies known) or Vibration;
with `launch` such a calculation is refused, as its run type has to be chosen.
An NEB or NEB-CI copy starts from the highest image between the ends; when an end
is as high as every image, no copy is made and the command says why.
A Submitted, Running or Waiting calculation is ended first, as
`ecce-terminate` does; the result is the same copy as for a killed run. With no
stored geometry yet the command says so (`not rerun: no stored geometry yet`),
makes no copy and leaves a running job alone. `cores=N` and `wall=` (`D H:M`,
`H:M` or minutes) are stored as the copy's launch settings, with or without
`--last-geometry`; on a machine other than the stored one, `on=` still applies
that machine's limits at launch.

`basis=Hg:def2-tzvpp,*:6-31++g**` assigns orbital basis sets to the copy per
element or atom, stored as the Calculation Editor's Basis Set Tool stores them
(`*` = every element not named as an element; atoms by name, `H1`; sets as
named in ECCE's library, any case). An unknown set, element or atom is refused
before anything is copied, with one sentence and the nearest names. The same
`basis=` is accepted by `ecce-series` (before the template).

With `launch`, submits the new copy as `ecce-launch` does; `on=MACHINE`
overrides its launch machine. Output: `name: rerun as new`, optionally
`, job id N`, or `name: not rerun: reason`. A launch failure identifies the
copy that was made and leaves it available. Other calculations still proceed.
Exit codes, as ecce-move: 0 all done, 1 any refusal, 2 no running
session, 4 no answer in time (may have been carried out; check before repeating), 5 the Organizer ended before answering, 64 usage. Local data paths and data-server URLs only.

    ecce-rerun project/killed-job
    ecce-rerun on=localhost launch project/finished-job
    ecce-rerun --last-geometry cores=16 wall="2 0:00" launch project/slow-opt

### ecce-terminate

    ecce-terminate [--reason "text"] <calculation>...

Cancels submitted, running or waiting calculations without a confirmation
question. Calculations in other states are refused with their state. The reason
is stored as `runStatusReason`. Output: `name: terminated, job id N` or
`name: not terminated: reason`.

    ecce-terminate --reason "wrong basis set" proj/calc-1

### ecce-annotate

    ecce-annotate <calculation>... "text"

Sets the Annotation field (the note shown in the Organizer) of calculations
and of the tasks of an MD study; the last argument is the text, `""` clears
it. With ECCE running the Organizer stores it as its Annotation editor does
and shows it at once. Without a running session, a calculation in the local
data folder is written through the same data layer (with its locking); with a
data server it needs the running Organizer and says so (exit 2). Output:
`name: annotated` or `name: not annotated: reason`.

    ecce-annotate proj/calc-1 "ORCA B3LYP/def2-SVP, tests the new basis"

### ecce-move, ecce-copy and ecce-rename

    ecce-move <calculation or folder>... <folder>
    ecce-copy <calculation or folder>... <folder>
    ecce-rename <calculation or folder> <new name>

Move calculations (or folders) into an existing folder of the same data store,
or give one a new name, with the Organizer's own move, so its tree is updated
at once. Never move them with `mv` while ECCE is running: the Organizer keeps
stale nodes. Refused, with the reason: a calculation whose job is Submitted,
Running or Waiting for Login, or a folder holding one (the others still move,
exit 1); a name that already exists in the target (nothing is overwritten); a
system folder. The folder may be in another tree (Local data, `sftp://` SSH
folder, ECCE server; give its URL): the move is then copy, verify file count
and sizes, remove the source, and a failure removes the partial copy and
leaves the source. `ecce-copy` copies (a running calculation may be copied).
Output: `name: copied to folder`, `name: moved to folder`, `name: renamed to new name`, or
`name: not moved: reason` / `name: not renamed: reason`. Without a running
ECCE nothing is done (exit 2).

    ecce-move proj/calc-1 proj/calc-2 archive
    ecce-rename proj/calc-1 calc-1-b3lyp

### Run folders are copies of the calculation

A job launched to a remote machine turns its run folder into a marked copy
of the calculation: at launch the folder gets the calculation's `.ecce-meta`
(state Submitted), `Parameters/` and `Inputs/`; the job monitor sets the state
there (Running, then Complete, Killed or Failed); after the job store has
stored the job, the stored state, `Props/` and `Outputs/` are sent there too
(an output file over 50 MB stays out: the code's own copy is in the folder).
The copy's root carries `ecce:copyOf` (the original's URL), `ecce:copyOrigin`
(the launching host), `ecce:copyOriginRoot` (its Local data folder or server)
and `ecce:copyMadeAt`. The original stays authoritative; later edits do not
reach the copy. Browse the cluster folder as an SSH folder to open copies;
the tree labels them `name  (copy of <original> on <host>)` and the context
menu has **Open the Original**. Not done for a calculation stored on an SSH
folder, for a run on this computer, or with `ECCE_RUN_FOLDER_COPY=0`.
Run folders from before this change have no copy (Import as calculation is
not implemented yet).

### ecce-mkdir

    ecce-mkdir [-p] [--json] <project or folder>...

Makes a project or folder with the Organizer's own New Project, so its tree
shows it at once; then `ecce-move` can put calculations into it. The parent
must exist unless `-p` is given, which makes the missing parents too and is
not an error when the folder already exists. Output: `path: created`,
`path: exists` (with `-p`), or `path: not created: reason` (exists without
`-p`, missing parent, invalid name, outside the data folder, inside a
calculation); with `--json` an array of `{"path", "ok", "created", "url"}` or
`{"path", "ok": false, "reason"}`. Exit codes as ecce-move: 0 all done, 1 any
refusal, 2 no running session, 4 no answer in time, 5 the Organizer ended
before answering, 64 usage.

    ecce-mkdir -p proj/series/step-1
    ecce-move proj/calc-1 proj/series/step-1

### ecce-reconnect

    ecce-reconnect <calculation>...
    ecce-reconnect <calculation> jobid=N

Reconnects calculations that were left Waiting for Login, or Submitted or
Running with nothing following the job (ECCE restarted, connection lost).
Reconnecting reads the job's output again from the start. `jobid=N` (one
calculation, N digits only) attaches queue job N, found after a launch that
ended `submitted?`, to that calculation. A machine that needs
a password asks for it in the Organizer window. Output: `name: reconnected,
job id N` or `name: not reconnected: reason`.

    ecce-reconnect proj/calc-1

### ecce-reparse

    ecce-reparse [--json] <calculation>...

Runs the Organizer's Run Mgmt > Re-Parse Outputs: the current parsers read the
outputs stored with each finished calculation again, with no login to the
machine. This is how an existing calculation picks up a parser fix. The
properties are replaced; state, dates and the run log stay. An imported calculation with no theory, or with no basis set although its theory needs one (an ORCA -3c composite imported before #898), also gets its setup again from the output's import script, so its orbitals can be computed (#1436). The command waits
until the last calculation has been parsed. Output per calculation: `name:
done`, `name: failed: reason`, or `name: refused: reason` (a Submitted,
Running or Waiting job, GROMACS and NWChemMD, no stored output, or not a
calculation). `--json` prints an array of `{"name","status","reason"}`. Exit 0
only if all are done; 2 without a running ECCE.

    ecce-reparse proj/calc-1 proj/calc-2

### ecce-fetch

    ecce-fetch [--list] <calculation> [pattern ...]

Copies files from the run directory into the calculation's `Outputs/`, for a
job whose automatic copy-back missed them. Works on finished calculations
too. Patterns are file-name patterns relative to the run directory; the
default is `*.cube *.cub *.pdos`. `--list` lists the run directory and stores
nothing. Output per file: `name: fetched (N bytes)`, `pattern: no file
matched`, or `name: not fetched: reason`. Exit 0 needs at least one file
fetched (or listed) and nothing refused.

    ecce-fetch --list proj/calc-1
    ecce-fetch proj/calc-1 '*.hess'

### ecce-remote

    ecce-remote put [--force] [--to FOLDER] <calculation> <file> ...
    ecce-remote run [--force] [--timeout SECONDS] <calculation> -- <command> [arg ...]

Puts local files into the calculation's run directory on its compute machine,
or runs a command there (#1002); the way to fill a machine's pseudopotential
or basis folder is a calculation on that machine, not a separate login. Use
it only when the user asked for the action. Same login as `ecce-fetch`
(a password is asked for in the Organizer). Everything stays inside the run
directory: `--to` names a folder in it, a path with `..`, an absolute path or
a symbolic link that leads out is refused, as is a name with a line break. `put` never replaces a file and
`run`/`put` never touch a Submitted, Running or Waiting job unless `--force`
is given (`--force` also replaces a file, but never a symbolic link). `run`
starts `sh -c` on the arguments joined with spaces (quote for the remote
shell), prints the command's output and error output unchanged on stdout and
stderr and exits with its exit code; the time limit is 60 s by default
(`--timeout`), exit 124 then. Output is cut at 256 KiB each. Refusals go to
stderr, exit 65; 2: no ECCE; 3: the Organizer is busy with a Launch Selected
batch; 4: no answer in time; 5: the Organizer ended before answering; 64: usage. Each
request, and each refusal, is added to the calculation's run log.

    ecce-machine-put [--force] [--mkdir] <machine> <file> ... <directory>
    ecce-machine-run [--timeout SECONDS] <machine> <command> [arg ...]

The same on a machine registered in ECCE (#1002), outside any calculation: for
example to fill the pseudopotential directory named in a machine's setup
(`ecce-remote put --machine M ...` and `ecce-remote run --machine M -- ...`
are the same commands). **Use them only when the user asked for the action.**
They act only on machines registered in ECCE, with the login ECCE holds (a
password is asked for in the Organizer). `put` puts the files in `<directory>`
(the last argument; `~/x` starts at the login's home) and refuses a directory
that does not exist unless `--mkdir`, and a file that exists unless `--force`
(never a symbolic link). `run` starts `sh -c` in the home directory with the
same output, exit code (124: time limit, 60 s default) and refusal rules as
`ecce-remote run`. Every use and refusal is added to
`~/.ECCE/machine_remote.log` (there is no run log without a calculation).

    ecce-remote put proj/calc-1 --to Inputs data.dat
    ecce-remote run proj/calc-1 -- ls -l

### ecce-exclude-nodes

    ecce-exclude-nodes <machine> [<list> | --none | --site]

Shows or sets the compute nodes that jobs on a Slurm machine must not run on
(#1401), in the user's `CONFIG.<machine>`. `<list>`: names separated by commas,
ranges in brackets; quote it. `--none` excludes no node, also where the site
has a list; `--site` drops the user's own list, so the site's applies again.
Prints `<machine>: <list>` or `<machine>: none`. Needs no running ECCE; the
next launch uses it. Exit 1: refused (not a node list, not a Slurm machine) or
not written; 2: no such machine; 64: usage. The names are not checked against
the cluster: Slurm refuses every job that excludes a node it does not know
("Invalid node name specified"), so take a name off when its node is gone. The
failed launch then shows the list.

    ecce-exclude-nodes Kebnekaise 'b-cn[1706-1708],b-cn1801'

### ecce-contacts

    ecce-contacts [--format text|csv|json] [--hbonds] [--group] [--cutoff-extra A]
                  [--hbond-distance A] [--hbond-angle DEG] <file>

Reads a structure or an ensemble file and prints coordination shells,
hydrogen bonds and, for an ensemble, a pattern key per frame (`--group` keeps
one representative per pattern with its count). It reads files and talks to no
ECCE session. A hydrogen bond follows the one rule of `include/util/HBondRule.H`
(#693), the same as View > Hydrogen Bonds and the Contacts panel: donor N, O, F
or S (each H belongs to its nearest heavy atom in covalent range), acceptor N, O,
F or S, or a Cl or Br with no covalent bond; D...A at most `--hbond-distance`
(default 3.5 A) and the angle H-D...A at most `--hbond-angle` (default 30
degrees). The command knows no cell, so it finds no bond across a periodic face.
The hydrogen-bond columns are `donor h acceptor dist_HA dist_DA angle_HDA`.

    ecce-contacts --hbonds --format json solvated.xyz
    ecce-contacts --group --hbonds trajectory.xyz

In the window: **Properties > Geometry > Contacts** (class `ContactsPanel`) shows
the same contacts of the structure and frame shown, or those of one selected
atom, with Copy and Export .csv; a selected row marks the atoms and draws the
distance (D...A for a hydrogen bond). Its hydrogen bonds are those the view draws:
the user's criteria (`hbonds DIST ANGLE`), the drawn bonds, the cell (bonds across
its faces to the nearest image), and no hidden atom; coordination is not looked
for across a face. `ECCE_BUILDER_SCRIPT`: `panel Contacts`, then `contacts
all|metals|hbonds|atom N|row N|csv FILE|state`; `state` prints the table between
`BUILDER: contacts rows=` and `BUILDER: contacts end`. The rules are in
`src/util/genutil/Contacts.C`. Tests: `contacts`, `contacts_parity`,
`contacts_table`, `apps_contacts_panel`, `apps_contacts_hbond_rule`. The script
command `hbonds` prints `BUILDER: hbond_pairs D,H,A ...` (labels as in the table,
up to 2000 bonds) after its count.

Exit code 0 on success; anything else is an error message on stderr.

### ecce-rate

    ecce-rate REACTANT[,REACTANT2] TS [PRODUCT[,PRODUCT2]] [--T 298.15 | --T LOW:HIGH:STEP] [--standard-state 1M|1atm] [--treatment SPEC] [--sigma N] [--tunnelling none|wigner|eckart|all] [--json] [--csv FILE]

Conventional TST rate constant k = kappa sigma (kB T/h) c0^(1-m) exp(-dG‡/RT)
from stored calculations; dG‡, dH‡, dS‡ and the ZPE-corrected barriers come from
`ecce-thermo` (same `--treatment`, default `qrrho-grimme:100`). The TS must have
exactly one imaginary mode (otherwise exit 1 with the reason); reactants and
products with imaginary modes give a warning. kappa is none, Wigner or Eckart
(unsymmetric, from the imaginary frequency and the ZPE-corrected forward and
reverse barriers; symmetric with a note when no product is given). With a
product: reverse k and K_eq consistent with dG_rxn. Over a `--T` range:
Arrhenius (A, Ea) and Eyring (dH‡, dS‡) fits, and in `--json` `arrhenius_plot`:
per method `x_1000_per_T`, `ln_k` and the ends of the fitted line (`fit_x`,
`fit_ln_k`). `--csv FILE` also writes the temperatures, an empty line and the fits,
with the units in the headers (`k Eckart (s^-1)`). At most 500 temperatures. Units are in the output
(`unit` in `--json`): s^-1, M^-1 s^-1 or cm^3 molecule^-1 s^-1. Half-life is
ln2/k, pseudo-first order at the standard concentration for two reactants.
Formulas in `ecce-rate --help`. Exit 0 done, 1 refused or failed. In the GUI, Compare Energies > Reaction overview shows the same per reaction; **Copy Details** copies its Details text as plain text. In the workflow view the Rate box's **T / K** field takes a temperature or LOW:HIGH:STEP, and **Temperature range...** opens the Arrhenius plot, the table and the fits of a range, with **Save as CSV...** (the file of `--csv`).

    ecce-rate proj/complex proj/ts proj/product --T 250:400:25 --json --csv rates.csv

### ecce-ensemble

    ecce-ensemble pick <crest calc> [n=N] [window=E] [--rmsd A] [--skip-failed] [--create TEMPLATE FOLDER] [--json]
    ecce-ensemble minimum <calculation|folder|pattern>... [--treatment SPEC] [--json]
    ecce-ensemble benchmark <spec file> [--treatment SPEC] [--T K] [--save NAME] [--dir DIR] [--json]

Reads stored calculations; talks to no ECCE session. `pick` lists the N
(default 5) lowest distinct members of a CREST ensemble: members with the same
protonation and a heavy-atom RMSD below `--rmsd` (default 0.50 A, after a
fit, atoms in stored order) are merged. `window=E` (kcal/mol; `window=3kcal`,
`window=12.5kJ`) keeps only members within E of the lowest member of the
ensemble (stored energies); `n=` then caps the count, and a window without
`n=` is not capped. Order: merge, window, n. JSON has `window_kcal_mol`, and
each pick's `energy_rank` is its row in the Builder's ensemble table
(**Select Distinct...** selects exactly these rows).
Each pick is checked against the
input structure: protonation unchanged, every ion that is bound in the input
still bound, metal-N/O/S contacts listed with distances (cutoffs in `--help`).
`--create` makes one calculation per pick through `ecce-series` from the
setup of a template calculation, without launching. `minimum` gives the
lowest-G calculation without imaginary modes; calculations with imaginary
modes, without frequencies or without G are listed and excluded, and
calculations of different methods are refused. `benchmark` reads reactions
over species (several calculations per species: the lowest-G minimum is used),
and gives dG with the 1 M standard state (as `ecce-thermo`), log K,
experimental log K with its source and calc - exp; `--save NAME` stores
`NAME.benchmark.json` next to the spec file. The spec file format is in
`ecce-ensemble --help`. Exit 0 all done, 1 something not done.

    ecce-ensemble pick proj/crest-run n=5 --json
    ecce-ensemble minimum 'proj/conformers/*' --treatment qrrho-grimme:100
    ecce-ensemble benchmark proj/logk.txt --save logk-set1

Thermochemistry contributions and reaction H/G at another temperature
(#1044). `ecce-thermo CALC --json` carries, for each treatment, the
translational, rotational, vibrational and electronic contributions to U
(kJ/mol, without ZPE; `ZPE` separately), S and C_V, plus `Cv` and
`Cp` = Cv + R (J/mol/K); a single atom has no rotation. The sigma ECCE-QM
prints (`symmetry_number`) is stored as THERMOSIGMA and used, as for ORCA and
Gaussian. The Thermochemistry panel shows the same numbers in a second table;
the Builder script command `thermo <treatment> [T] [1atm|1M]` also prints
`BUILDER: thermocontrib <row>|U|U+ZPE|S|Cv|Cp` for the five rows. In the
Energy Calculator, the `ECCE_TEST_ORGANIZER` hook
`compareenergies <A> <B> <treatment|stored> <T>` recomputes the H and G rows at
T (with `stored`, Grimme qRRHO 100 cm-1), and `comparedialog <A> <B> <png|-> <T>`
sets the dialog's T / K field (`-` leaves it).
`comparedialog <A> <B> <png|-> <T|-> <treatment|-> <n> [units]` sets
**Electrons transferred, n** and **Formula units** (#181): the table then has
the lines `Voltage` (-(B - A of E)/(nF), in V) and `E per formula unit`. The dialog uses the shared
treatment (below), `compareenergies` only the one it is given; both print how
low frequencies were treated and the program's own delta G. The table then has an `S (T K)` row,
(dH - dG)/T in J/(K mol), dH being that of the treatment (the H row stays the
program's own at the stored T). The notes warn when the code, method, density
functional (`ES.Theory.DFT.XCFunctionals`), basis set or dispersion correction
(any sensitive `ES.Theory.*.Dispersion`) differs between the calculations, and
name a calculation with imaginary frequencies (its H and G leave them out).

    ecce-thermo proj/N2 --treatment rrho --T 723 --json
    ecce-thermo proj/N2 --treatment rrho --contributions

`ecce-thermo --reactions FILE` (one `a + 2*b -> c` per line) gives dE, dH, dS and
dG for each reaction; `--format csv|json`. The CSV has `dH_kJ_mol` and
`dS_J_mol_K` as its last columns.

### ecce-batch-smiles

    ecce-batch-smiles [--template CALC] [--name COL] [--smiles COL] [--response COL]... [--no-responses] [--header yes|no] [--replace] [--dry-run] [--launch] [--json] <folder> <table.csv|.tsv|->

Makes one calculation per row of a table of names, SMILES and measured values
in `<folder>`, as **Tools > Batch Add from SMILES** does: the structure comes
from the SMILES (formal charges give the charge) and is cleaned, and the setup
is that of `--template` (default: xTB GFN2-xTB optimisation). `-` reads the
table from standard input. Columns are given by header or 1-based number;
without `--name`, `--smiles` and `--response` they are guessed, and `--header`
says whether the first line is a header. The measured values are stored on each
calculation (`ecce:qsar.measured`, JSON keyed by the column header). `--replace`
makes again the calculations of the same name that were never launched;
`--dry-run` only reads the table and reports the rows; `--launch` runs
`ecce-launch` on the new calculations and needs a running ECCE. Output per
row: `name: made <url> (charge N)` or `name: not made: reason`. Exit 0 all
made, 1 some not, 2 no folder or table, 64 usage error.

A **Vina calculation as the template makes a docking series** (#1373): the row's
molecule becomes the ligand, the template's receptor and its search box, its
exhaustiveness and the rest of its set-up are kept, and the box is never
recomputed, since affinities from different boxes do not compare. Every member
carries the box as a placed one (`ES.Runtype.Vina.BoxAuto` 0) and its ligand
starts at the box centre. A template whose box is **automatic** would give each
member a box centred on its own ligand, so the box is worked out once from the
template's ligand, by ai.vina's rule (the bounding box plus the margin on each
side, at least 16 A), and frozen on every member; the row's note says so. A
template whose automatic box was **never placed** (`ES.Runtype.Vina.BoxUnplaced`
1, how Docking set-up leaves it) is refused for every row: that box follows the
ligand parked clear of the receptor, not a binding site, so place a box on the
template first (Builder, Tools > Docking Box Around Selection).
`ES.Runtype.Docking.LigandAtoms` is the row's own ligand and `LigandCharge` its
net formal charge; where the bonding does not decide the charge the template's
value stays and the row's note says so. A row whose molecule cannot be prepared
drops out with its reason and the others are made. The note of a docking row is
the receptor/ligand summary line, not a Series note.

    ecce-batch-smiles --dry-run proj/series logk.csv
    ecce-batch-smiles --template proj/xtb-template proj/series logk.csv
    ecce-batch-smiles --template proj/1iep-vina proj/candidates candidates.csv

Once the members have run, **`ecce-dock-compare` reads the series back** (#1373
part 2): one row per ligand, best affinity first, with the poses within a
window of the best, the residues the best pose touches, its hydrogen bonds and
salt bridges, and any measured value the table carried. It reads the search box
of every member and marks one that was docked in a different box, since only a
shared box makes the scores comparable at all; and it prints, wherever the
score is read, that a Vina score ranks the poses of one ligand well and
different ligands poorly. The box it reports is the one most members agree on,
so one outlier -- or a member that has not run -- cannot make itself the
standard. `--csv` feeds `ecce-qsar`, `--json` a script.

    ecce-dock-compare proj/candidates
    ecce-dock-compare --window 2 --csv proj/candidates > series.csv
    ecce-dock-compare --hbond-distance 3.2 --hbond-angle 25 proj/candidates

Its hydrogen bonds follow the one rule (`include/util/HBondRule.H`, #693) with
3.5 A and 30 degrees unless `--hbond-distance` and `--hbond-angle` say otherwise;
S accepts since #693.

The Organizer shows the same rows: select the folder of the series (or one of
its calculations) and **Tools > Compare Docking...** opens one window per
folder with the table in a grid, the shared box and the caveat beside it. A
heading sorts by its column, the same heading again reverses it, and a ligand
with no score stays at the foot either way; the spin control changes the
window the "within" column counts and re-reads the series, keeping the order
chosen. The marks the command prints become a Note column (`a different box`,
`ligand guessed`, why contacts could not be read, or the state of a member
that has not finished), and a row that carries one of them is tinted rather
than listed as if it were comparable. Copy table and Save as CSV... give the
table as shown.

Its **Measured page** plots the best score of each ligand against a measured
column, for the question the series is run to answer: whether the ranking
agrees with the assay. Only a column that holds a number for at least two
scored ligands can be plotted. Under the picture stands the number of points
and Spearman's rank agreement between the two (+1 they rank alike, -1 one
rises as the other falls), who was left out and why -- no score, no value, or
docked in a different box, which cannot be compared on that axis -- and, with
fewer than five ligands, that a rank agreement over so few means little. A
point clicked shows its row in the table.

### ecce-surface

    ecce-surface FILE|CALCULATION... [--radii ecce|bondi] [--probe A] [--points N]
                 [--spacing A] [--select 1-12,15] [--keep-water] [--atoms]
                 [--residues] [--sas-only] [--json]

Solvent-accessible (SAS) and solvent-excluded (SES) area (A^2) and volume (A^3)
of .pdb, .cif, .xyz, .mvm, .car and .gro files, or of a calculation folder's
last geometry; needs no session and changes nothing. Gives the total, the
polar part (N, O and the H bonded to them; S and P count as apolar) and the
area per element; `--atoms` and `--residues` (SAS) list the parts. `--select`
gives the SAS of some atoms in the structure, alone, and the difference (what
is buried). `--radii ecce` (default) is the periodic-table tool's table, which
a user can change; `bondi` is fixed: use it to compare with published areas.
The set and the radii are in the output, with a warning for elements the set
lacks. Water in a structure with residues is left out unless `--keep-water`.
SAS: points on spheres (`--points`, 960), voids that hold a probe count.
SES: a grid (`--spacing`, 0.2 A, coarser for large structures), voids are
filled. SES areas of a protein are several % too small on the default grid
(0.4 A); `--spacing 0.2` takes ten times as long. `--sas-only` skips the grid.
Exit 1 if a path failed; the others are still reported. Library:
`include/tdat/SurfaceArea.H`; tests `surfacearea`, `surface_cli`.

### ecce-qsar

    ecce-qsar table <folder|calc>... [--groups G,...] [--no-qm] [--csv FILE] [--json]
    ecce-qsar table --from-csv FILE [--smiles-col N] [--name-col N] ...
    ecce-qsar pca TABLE.csv [--y COL]... [--exclude COL]... [--scale uv|pareto|ctr|none] [--components N] [--cv G] [--outdir DIR] [--json]
    ecce-qsar pls TABLE.csv --y COL [--exclude COL]... [--scale uv|pareto|ctr|none] [--components N] [--cv G] [--test-names A,B | --test-fraction F --seed S] [--permutations N] [--save-model FILE] [--outdir DIR] [--json]
    ecce-qsar predict MODEL.json TABLE.csv [--csv FILE]
    ecce-qsar columns TABLE.csv
    ecce-qsar groups

Reads stored calculations and table files; talks to no ECCE session and
changes no calculation. The group `surface` (`SAS_area`, `SAS_polar`,
`SES_volume`, from the last geometry through `ecce-surface`) is not in the
default table; name it: `--groups counts,models,surface`. `table` makes one row per calculation of a folder made
by Batch Add from SMILES: name, state, measured values, descriptors computed
from the SMILES, and the calculation's own results (HOMO, LUMO, dipole,
charges); calculations whose optimisation did not converge are flagged in the
columns `opt_converged` and `problems`. A measured column with the name of a
computed one becomes `measured NAME`. `pca` and `pls` fit a model to such a
table, `predict` applies a saved model, `columns` lists a table's columns and
`groups` the descriptor groups. `ecce-qsar --help` has the rest.
The script needs no numpy: `pca` and `pls` run their sums in `ecce-numerics
qsar-pca|pls|permute` (looked for as for `ecce-xrd`). A `--seed` picks the same
test molecules and permutations as in versions that used numpy. `pca` gives no
more components than the table has independent directions. Test: `qsar_reference`.

### ecce-umbrella

    ecce-umbrella windows <pull calc> [--spacing 0.1] [--from D] [--to D]
    ecce-umbrella extract <pull calc> --out DIR [same choices]
    ecce-umbrella wham <window calc>... [--bins 200] [--temp K] [--begin PS] [--zero end|min|none] [--jacobian] [--engine own|gmx]

Umbrella sampling from a stored GROMACS pull run; talks to no ECCE session.
`windows` lists the frames of the pull trajectory at the chosen spacing of the
pull coordinate (frame, time, distance); `extract` writes `window_NN.gro` (the
whole system, box included, molecules cut by the box as `gmx trjconv -dump`
leaves them) into `DIR`; both need no gmx when the run has `ecce_pp.top` (#1146); `wham` prints the PMF
(kJ/mol) and the histograms, with overlap warnings. It is ECCE's own WHAM on the
windows' `pullx.xvg` and `pullf.xvg` (or the stored PULLTIME, PULLDIST,
PULLFORCE) and needs neither gmx nor numpy: the numbers come from `ecce-numerics wham`
(text in, text out; `ecce-numerics --help`; `ECCE_NUMERICS` names another copy). The spring comes from the forces against
the distances (JSON `springs`: `k` in kJ/mol/nm², `centre` in nm), or from the
window's `gromacs.mdp` when there are no distances. `--temp` is by default the
`ref-t` of the windows' `.mdp`, else 300 K. The error is one standard deviation
from blocks of the runs: JSON `pmf.error` beside `pmf.pmf` (null where not
known), `error` of each minimum (against the zero) and barrier (against the
deepest minimum), and `error_text` with the block lengths; CSV column
`pmf_error_kJ_per_mol`. JSON `notes`: gaps (neighbours sharing under 1 %; the
height across a gap is not known), windows not used and why, a temperature that
differs from the runs'. `pmf.pmf` is null in bins without data. `--progress`
names on stderr the window being read. `--engine gmx` runs `gmx wham` on
`topol.tpr` and `pullf.xvg` instead, without errors. `--begin PS` leaves out the first PS ps of each window,
counted from that window's own start whatever its clock (0, everything, by
default). For each window it gives the mean distance, the spread (standard
deviation) and the shift of the mean from the first half of the run to the
second (JSON `drift`, one entry per window; CSV columns `window`,
`left_out_ps`, `mean_nm`, `spread_nm`, `shift_nm`, `still_moving` beside the
first rows); a window whose mean shifts by more than its spread is still moving
and is named in JSON `moving`. In the Builder script:
`umbrellawham [jacobian] [noise=<kJ/mol>] [begin=<ps>]`. In a study a window's property `ecce:umbrella.pull` is
the NAME of its pull run in the same study (older ones hold a full address, of
which only the name counts), so a study can be moved or copied. Files are looked for in a calculation's `Outputs`
folder, then in the folder itself. `gmx` is `--gmx`, else `$ECCE_GROMACS`,
else `gmx` or `gmx_mpi` on PATH. `--json` is available for the Builder panel's
use.

**All windows in one job** (#1506). `Run all windows` on the Umbrella sampling
page makes `<pull>-windows` in the pull run's study: a GROMACS Dynamics task
whose input is `gromacs.gmxwin` with `window_starts.gmxtgz` (written by
`ecce-umbrella pack`), launched like any other (`ecce-launch`). One job runs the
windows one after the other, so the wall time must cover all of them; the task's
property `ecce:launch.note` gives the sum of ps. Do not write a `gromacs.mdp`
into it. In a script:

- Organizer hook `umbrellarunall <pull url> <spacing> <from|-> <to|-> <eq steps>
  <production steps>`: answers `ok <windows> | <url> | <sentence>`;
  `umbrellawindows` with the same words makes one pair of tasks per window
  instead. Asked again with the same settings it returns the same calculation,
  Ready, for the unfinished windows only; the url is `-` when nothing is left to
  run (all finished, or in a job that has not ended). Other settings make
  `<pull>-windows-2` with all windows.
- Running it again (Reset for Rerun, then `ecce-launch`) and Reconnect keep the
  finished windows' results and compute only the others, from their checkpoints
  if the run folder is still there. **Duplicate** computes all of them.
  Re-Parse Outputs refuses it, as any GROMACS run.
- `arrived short` in the status names a window's file that was not stored:
  Reconnect or launch again, which copies it without computing.
  `arrived damaged` names any job's file whose copy is larger than the host's.
- Builder script, Pull Force panel open: `umbrellarunall <eq> <prod> [open]`
  (range from the page's fields, which `umbrellafind <spacing> [<from> <to>]`
  fills as a person would; `open`: with the Launcher) and `umbrellaruns`,
  the table as `number;distance;state;progress;reason;calculation`, rows
  separated by ` | `.
- State of each window without a window open: the calculation's property
  `WINDOWSTATE` (`Props/WINDOWSTATE`), windows separated by `|`, each `number
  distance state phase ps of-ps [reason]`, state waiting, running, done or
  failed. With the job over, `running` means stopped at that ps, `waiting` never
  run. A run with any window not done ends Incomplete.
- Results: `Outputs/wNN_topol.tpr`, `wNN_pullf.xvg`, `wNN_pullx.xvg`,
  `wNN_confout.gro`, `wNN_md.log`. `umbrellawham` takes the finished windows of
  both kinds and names those left out.

### ecce-workflow

    ecce-workflow make <calculation> [name]
    ecce-workflow move <calculation> <workflow>
    ecce-workflow create <workflow-or-new-name> <calculation>... [--link A:B[=role]]... [--auto-links]

**Workflow > Make Workflow...** and **Workflow > Move into NAME** of the Organizer: `make`
moves a calculation into a new workflow of its folder as a step, `move` into an
existing one, and `create` does this for several calculations of one folder
with the links given (A and B are calculation names) or, with `--auto-links`,
the links the dialog would propose. Like `ecce-launch` it asks the running
Organizer, so ECCE has to be running. Output: `ok: <workflow URL>` or
`error: reason`. Exit 0 done, 1 refused or no answer, 2 ECCE is not running,
64 usage error.

### ecce-xrd

    ecce-xrd fibre STRUCTURE [--select LIST] [--axis auto|selection|x,y,z] [--transform auto|helical|finite] [--map film|rz] [--out FILE]... [--json] ...
    ecce-xrd powder STRUCTURE [--source cu|mo|co] [--tt-min D] [--tt-max D] [--fwhm D] [--measured FILE] [--table FILE.csv] [--out FILE]... [--json] ...
    ecce-xrd reflection STRUCTURE H K L [--source cu|mo|co] [--wavelength A] [--B A2] [--ions none|auto|K=1,Cl=-1] [--out FILE] [--json]
    ecce-xrd factors [STRUCTURE] [--ions none|auto|K=1,Cl=-1] [--species Na+,Cl-,O2-] [--source cu|mo|co] [--wavelength A] [--tt-min D] [--tt-max D] [--step D] [--out FILE.csv] [--json]
    ecce-xrd debye STRUCTURE [--select LIST] [--source cu|mo|co] [--wavelength A] [--no-doublet] [--tt-min D] [--tt-max D] [--step D] [--B A2] [--measured FILE] [--out FILE]... [--json]
    ecce-xrd layer STRUCTURE (--zone h=N|k=N|l=N | --normal U V W [--offset N]) [--resolution D] [--out FILE]... [--json] ...
    ecce-xrd frame STRUCTURE [--source cu|mo|co] [--phi D] [--osc D] [--distance MM] [--label N] [--out FILE]... [--json] ...

Calculates X-ray diffraction patterns of a structure file (.xyz, .pdb or
.mvm; `--select` takes atom numbers from 1, such as `1-40,57`); talks to no
ECCE session. `fibre` is the pattern of molecules aligned on one axis and
rotated about it, as a film or an (R, Z) map. `powder`, `layer` and `frame`
need a periodic structure: a .cif, an .mvm with lattice vectors, or an .xyz
whose comment line has `Lattice="ax ay az bx by bz cx cy cz"`. `powder` gives
intensity against 2θ with the K-alpha1/K-alpha2 doublet when `--source` is
given, and draws a measured pattern (text columns, .xrdml or .brml) as a
second curve with `--measured`. `layer` is a reciprocal-lattice layer (hk0,
h0l, 0kl or a higher layer) with spots sized by |F|^2. `frame` is the
detector frame of a rotating crystal. `--out` takes `.png`, `.csv` or, for
`fibre` and `frame`, `.npy`, and may be repeated. Wavelengths and cell
lengths are in Å, angles in degrees. `ecce-xrd <subcommand> --help` lists
every option; the help page **Diffraction** describes the views.
The script needs no numpy: the sums come from `ecce-numerics xrd-...`, looked
for beside the script, in `$ECCE_HOME/bin` and on PATH (`ECCE_NUMERICS` names
another copy). `frame --seed N` (counting noise) and `--orient random:SEED` give
the same result for the same seed on every system; versions before 9.8 gave
other numbers for it. The axis `fibre` prints has y negative (without a y
component, its largest component is positive); both directions of an axis give
the same pattern.

`ecce-xrd reflection` works one reflection out step by step (#992): d from the
cell, sin θ/λ and 2θ with the numbers filled in; for each atom of the cell the
form factor f, hx + ky + lz, the phase and the parts A and B; their sum, |F|²,
the multiplicity, the Lorentz-polarisation factor and the powder intensity.
For an absent reflection it names the centring, screw axis or glide plane that
forbids it (`reason` in `--json`), found from the atoms, so a structure without
a space group works too; `absent` true with `reason` null means that the atoms
cancel without such an operation (222 of diamond). h k l belong to the cell in
the file: a primitive cell has other indices than the conventional one.

`--ions` (powder, reflection, layer, frame, factors) swaps the neutral-atom form factors
for those of ions: `auto` reads the charge from the file (CIF type symbol such
as `Na1+`, `O2-`; PDB columns 79-80), `K=1,Cl=-1` types it, `none` is the default.
Table: Li+, Na+, K+, Mg2+, Ca2+, O2-, F-, Cl-, Br- (IT92 via gemmi); any other
charge falls back to the neutral atom. With K+/Cl- the KCl 111 line is below 0.5 %
of 200.

`ecce-xrd factors` prints (with `--out`, only writes) f(2θ) and sin θ/λ for atoms or ions (`Na+`, `Cl-`, `O2-`,
`Mg2+`, `Fe`; an ion missing from the table falls back to the neutral atom with a
note on stderr) and the Lorentz-polarisation factors: single crystal
(1 + cos² 2θ)/sin 2θ, powder (1 + cos² 2θ)/(sin² θ cos θ), the latter exactly the
LP of the powder table. `--json` gives `columns` and `rows`; `--out F.csv` the same
as CSV. 2θ must lie between 0 and 180 (exclusive).

`debye` needs no lattice. It calculates the orientational average
`I(q) = sum_i f_i(q)^2 + 2 sum_{i<j} f_i(q) f_j(q) sinc(q r_ij)`, with
`sinc(x) = sin(x)/x`, `sinc(0) = 1` and `q = 4*pi*sin(theta)/lambda` in Å⁻¹.
The neutral-atom IT92 factors and B damping are shared with Powder; no
Lorentz/polarisation factor is added. Periodic inputs contribute the cell
contents once, without images. At most 300 atoms use exact distances;
larger inputs use an element-pair histogram of 0.002 Å bins (a 1441-atom protein
in seconds rather than minutes). Pair generation
is O(N²) for both methods.
In the Builder, Diffraction is never the pane a structure opens on and never computes
until selected. A run longer than 2 s shows a progress bar with Cancel in the pane;
Builder script hooks `xrd cancel` and `xrd progress` do the same. The CLI summary and JSON state which was used.
JSON includes q, raw intensity and relative intensity arrays; `.csv` holds
`two_theta,intensity` (maximum 100 in the requested range), and `.png` plots
the same curve. With `--source`, the default doublet sums Ka1 and Ka2 in a
2:1 ratio. There is no Bragg reflection table or peak-width option.
The Builder script hook `debye OUT.png OUT.csv STRUCTURE.xyz [SOURCE [DOUBLET]]`
exports its current structure, switches from the initial view to Debye, and
saves the curve through the dialog. SOURCE is 0 Cu, 1 Mo, 2 Co or 3 custom;
DOUBLET is 0 off or 1 on. This hook supports isolated GUI tests.

Fibre **Transform** / `--transform auto|helical|finite` defaults to Auto:
fit a screw from consecutive backbone P or peptide N atoms in file order
(at least six, rigid-fit RMSD < 0.15 Å), rationalize the twist to t/u turns
(u <= 20, within 1°), and calculate only orders with l - n t divisible by u
on Z = l/c, c = u times the measured rise. Interior steps are folded and
averaged into a screw unit. Auto falls back to the finite-model sum when the
fit fails; forced Helical errors. Select one regular helix in a mixed model.
Finite model is available for other fibres. `--json` reports `transform` and
`helix` parameters; `--geometry FILE` writes `repeat C` (0 for finite).
The window fills **Repeat** from that result. Length broadening is Gaussian
FWHM 1/length, followed by angular misalignment and the existing display.
Teaching B-DNA: 10 units/turn, rise 3.387 Å, c 33.867 Å; polyalanine:
18 units/5 turns, rise 1.503 Å, c 27.061 Å, pitch 5.412 Å.
The DNA fourth layer is suppressed by motif interference, not forced to zero.

    ecce-xrd fibre helix.mvm --map rz --rmax 0.7 --zmax 0.7 --out rz.png
    ecce-xrd powder nacl.cif --source cu --measured scan.xy --out powder.png
    ecce-xrd reflection nacl.cif 1 1 1 --source cu
    ecce-xrd debye molecule.xyz --source cu --out debye.csv --out debye.png --json

### Other command-line tools

On Linux these commands are on PATH. In the macOS app they are in
`ECCE.app/Contents/Resources/bin`; add that folder to PATH to use them from a
terminal. The Windows package currently supplies only the main `ecce.cmd`
launcher, without command wrappers for these tools.

| Command | Purpose |
|---|---|
| `ecce-localdata` | Print the local data folder |
| `ecce-series` | Work with a series of calculations (the Organizer does the same with Tools > New Calculations in Another Code) |
| `ecce-check-props` | Check stored property dimensions; list Geometry Constraints that an optimisation did not hold |
| `ecce-si-export` | Export structures and a Supporting Information table; `--checks` makes the Checks table (with core-hours), `--rank` the Compare Energies table. Command line only |
| `ecce-displacement` | Compare geometries and aligned RMSD |
| `ecce-bandshift` | Match vibrational bands and report shifts |
| `ecce-spectrum` | Process spectral curves. `--exp FILE` and `--parse-exp FILE` read the experimental spectrum as text columns or JCAMP-DX (`.jdx`, `.dx`, `.jcamp`; units from the file, so `--exp-kind` is ignored for JCAMP; NMR/MS files give a one-line error); `--parse-exp` prints `kind`, a `label` line (title, state, origin) and the points. The reader alone: `python3 scripts/jcampdx.py FILE` (#986) |
| `ecce-displace` | Displace a structure along a normal mode. Without `--amplitude` the largest atom moves 0.1 Å, or 0.6 Å for a mode below 200 cm-1 (with `--imaginary`, when the softest imaginary mode is; #1072); the Displace... dialog leaves the field empty for that, and the Builder hook `vibdisplace <mode|all> <amplitude|auto> <sign>` takes `auto`. The Vibrational Frequencies panel of a GeoVib run with imaginary modes below 100 cm-1 shows a note that the optimisation stopped at a saddle (Builder script hook `vibnote` prints it; #1042). The Builder's Properties list groups its rows as Vibrational spectra, Electronic spectra, Magnetic resonance and Diffraction and scattering (#1079); the Builder script command `plist` prints the list as `GROUP/NAME` lines |
| `ecce-thermo` | Recompute thermochemistry from stored results; `--json` gives per treatment H, S, G and the contributions `U_trans/U_rot/U_vib/U_elec`, `ZPE` (kJ/mol), `S_*`, `Cv_*`, `Cv`, `Cp` (J/mol/K); `--contributions` prints them as text `--reaction "A + B -> C"` prints ΔG, ΔH and ΔS (`--json`: `deltaG`, `deltaH` in hartree, `deltaS_J_mol_K`) |
| `ecce-rate` | TST rate constants with Wigner/Eckart tunnelling from reactant, TS and product calculations |
| `ecce-force-compare` | Compare stored forces (command line only) |
| `ecce-periodic` | Density of states by element, site or shell; charge difference per atom between two periodic calculations |
| `ecce-mlp` | Run an ML potential job from its input file (Python environment) |
| `ecce-ml` | Energy, forces and stress of an XYZ file from a MACE model file: `ecce-ml MODEL FILE.xyz [--single] [--threads N] [--energy]`; `ECCE_ML_SIMD=base` uses the inner loops without AVX2 (same results, two to three times slower). The cell is `Lattice="..."` in the second line, with quotation marks. Exit status 1 and one sentence for a damaged model or an impossible structure |
| `ecce-fetch-structure` | Find and download structures from the PDB and the COD |
| `ecce-confsearch` | Run a simple conformer search from its input file |
| `ecce-qm` | Run the bundled quantum chemistry program, when built |
| `ecce-results` | Convert and inspect results files, when built with HDF5 |
| `ecce-fragorb` | Fragment-orbital analysis (`analyse <complex> <fragment>...`) and PDOS/OPDOS (`dos`) from results.h5 files of a complex and its fragment calculations at one geometry; `--json`, `--help` has the syntax. In the window: Fragment orbitals box, **Details...** (Diagram with zoom, sortable tables, PDOS/OPDOS) |
| `ecce-npa` | Natural population analysis (Reed–Weinstock–Weinhold NPA) computed by ECCE from a calculation's results.h5 (`ecce-npa <calc URL\|folder\|results.h5> [--json]`): natural charges, core/valence/Rydberg populations, spin populations (open shell), natural electron configuration; agrees with NBO 7's NPA within 0.005 e; refuses semiempirical, periodic and Cartesian-d/f calculations with a one-line reason; the Viewer's Properties list has the same charges as **Natural (NPA) Charges, computed by ECCE** (property key `NPAECCE`, computed on first selection and stored in results.h5 as `charges/npa_ecce`), beside the code's own NBO row **Natural (NPA) Charges** (key `NPA`). results.h5 now records ECP cores (`ecp` group: atom, name, ncore; `nucleus/charge`) from the stored basis or the ORCA/Gaussian output; an ORCA basis named only on the route card now also gets a results.h5 (the generated deck carries `PrintBasis`, and the basis is read from the printed block; ORCA runs made before this have no block and get no file) |
| `ecce-morse` | Morse fit of a stored bond-length scan: De, a, re, ω_e, ω_e x_e, D0 (`ecce-morse <calc> [--window KJ_PER_MOL] [--atoms I,J] [--masses M1,M2] [--json]`) |
| Builder panel `Isotope Pattern` (Properties, Mass spectrometry) | Formula and charge of the structure shown (editable), adduct, resolving power, sticks or peaks, Export .csv/.png (the last under Options), table; it runs `ecce-isotopes --json`. Class `IsotopePanel`, no result needed; offered unchecked in the Properties menu for every structure and made when chosen (`property Isotope Pattern` or `panel Isotope Pattern`), so no Mass spectrometry heading until then. Builder script: `isotope type FORMULA\|charge N\|from\|csv FILE\|state`, `propertyitem NAME` (menu item present/checked, panel made); an export takes what stands in the fields |
| `ecce-isotopes` | Isotope pattern (mass spectrum) of a formula: exact masses and relative intensities (`ecce-isotopes FORMULA [--charge N] [--adduct H,Na,-H,2H] [--resolution R] [--min-intensity PERCENT] [--fwhm DA\|--sigma DA] [--csv FILE] [--json]`). Formula with brackets, hydrate dots, isotopes (`D`, `13C`, `[13C]`) and a charge (`[Fe(CN)6]3-`); sticks closer than m/R are merged; data in `config/IsotopeData.csv` |
| `ecce-gmxanalysis` | GROMACS analysis of a stored GROMACS calculation, as text, CSV or JSON: `<calc> groups`, `rdf`, `energy`, `rms`, `rmsf`, `gyrate`, `density`, `hbond`, and those of packs (`membrane`); selections like `"residue:SOL & element:O"`, `protein`, `molecule:Protein_chain_A`. The atoms come from `ecce_pp.top` and the frames from `mdanalysis`, so `gmx` is needed only for `rdf --surf`, `density --dens charge`, a box not periodic in x, y and z, and a run stored without `ecce_pp.top` (#1146): without gmx, `groups --json` has `needs_gmx` (`{analysis: reason}`, `density:charge` for one kind), the analysis ends with that reason, and in the panel Run is grey (`gmxa state`: `run=0`, the reason in `status`). `gyrate` and `rms` of several chains: whole molecules, next to each other in the first frame (the pull groups at the distance GROMACS holds them), then followed; equal to `gmx gyrate` and `gmx rms` after `gmx trjconv -pbc cluster` or `-pbc nojump`. `rdf --ref SEL --sel SEL [--rmax NM] [--bin NM]` and `density --group SEL [--axis x\|y\|z] [--slices N] [--dens number\|mass]` are computed by ECCE's `mdanalysis` (#1484), pairs within a molecule included as in `gmx rdf`; `energy` and `viscosity` read `ener.edr` with `mdanalysis --edr FILE [--terms N,N] [--from PS] [--to PS]` (without `--terms`: the numbered list), averages defined as in `gmx energy`, a cut or damaged file up to that place with a line in `notes`; `--surf`, `--dens charge` and a run `mdanalysis` cannot read go to gmx, the last with a line in `notes`. `chains --group SEL [--begin PS] [--end PS]` (#1208, GROMACS, ECCE-MD and LAMMPS): each molecule of SEL is a chain; `series` the mean over the chains of the mass-weighted radius of gyration and of the end-to-end distance (first to last atom of the chain in SEL) per frame, `summary` `chains`, `mean Rg`, `s.d. of Rg`, `mean end-to-end distance`, `s.d. of end-to-end distance` (over chains and frames) and `<Ree²>/<Rg²>` (6 ideal, 12 rod), in the units of the run; molecules with one atom in SEL are left out with a `notes` line; whole along the bonds of ecce_pp.top, for ECCE-MD and LAMMPS from each atom to the next (`mdanalysis --chains atoms.txt --traj F [--system S]`); panel: **Chain size: Rg and end-to-end distance**, `gmxa analysis chains`. `rms --group SEL [--fit SEL] [--against start|frame|average|calc] [--refframe PS] [--refcalc FOLDER] [--begin PS] [--end PS]` (#822): mass-weighted RMSD in nm after a fit, by `mdanalysis --rmsd atoms.txt --ref ref.trr --traj whole.trr [--ref-frame PS|--ref-average]`; the series is named after its reference; panel: **Compared with**, `gmxa set against start|frame|average|calc`, `gmxa set againsttext VALUE`. `rmsf --group SEL [--fit SEL] [--per atom\|residue] [--begin PS] [--end PS]` (#822): fluctuation in nm about the average structure after a mass-weighted fit on the starting structure, molecules made whole and followed across the box; per residue the mass-weighted root mean square of its atoms; `--csv` names every atom or residue, `--json` adds `atoms` (`total`, `numbers`, `values`). `hbond --ref SEL [--sel SEL] [--distance NM] [--angle DEG] [--pairs N] [--donors "N O"] [--acceptors "N O"] [--begin PS] [--end PS]` (#822): hydrogen bonds within one group or between two (defaults 0.35 nm, 30°, 100 rows): `series` the number per frame, `table` (`columns`, `rows` by falling occupancy, `total` pairs) with occupancy in %, mean distance and angle and the atom numbers, `correlation` C(t), `lifetime` (`state` value\|shorter\|longer\|none, `value` in ps: C(t) = 1/e, intermittent definition, so a bond broken and formed again counts as present); `--csv` puts the three side by side. `viscosity [--plateau A,B] [--begin PS] [--end PS]` (#1484, GROMACS and LAMMPS): shear viscosity in mPa s (reduced units for a bead model) by Green-Kubo from the pressure tensor in `ener.edr` or the LAMMPS table; `summary` value, error of 5 blocks, Einstein check, plateau; `series` the running integral; `plateau` its two times; needs energies every few fs at constant volume, `notes` warn otherwise (`mdanalysis --viscosity pressures.txt`); panel: **Viscosity**, `gmxa analysis viscosity`, `gmxa set rmax A,B` for the plateau. `residence --ref SEL --sel SEL [--cutoff NM] [--tstar PS] [--begin PS] [--end PS]` (#483): residence time of the `--sel` atoms (one per solvent molecule) in the shell of `--ref`, from C(t), the share still in the shell a time t later, an absence of up to t* ps allowed (Impey, Madden, McDonald); cut-off from the first minimum of g(r) when not given; `series` C(t), `summary` `mean residence time` (ps), `fit range`, molecules, mean number in the shell; `notes` warn when the frame spacing is too coarse or the run too short (`mdanalysis --residence groups.txt --traj F --cutoff NM --tstar PS`). In the panel: **Residence time in a shell**, script `gmxa analysis residence`, `gmxa set cutoff|tstar`, `gmxa run`; **Add to plot** keeps the earlier g(r) curves of the calculation (`gmxa add`, `gmxa csv` has all). `rmsf` and `hbond` also need ECCE's `mdanalysis` (`ECCE_MDANALYSIS`, `$ECCE_HOME/bin`, or beside the command). `conductivity --ref SEL --sel SEL --temperature K [--charge-ref E] [--charge-sel E] [--begin PS] [--end PS]` (#484): ionic conductivity in S/m (`--ref` cations, `--sel` anions; an ion is the chosen atoms of one molecule, moving as their centre of mass; its charge is the sum over those atoms in the topology of the run, rounded to a whole number when the force field scales charges, else +1/-1 as assumed; `--charge-ref`/`--charge-sel` in e override, and a `notes` line says which charges were used and whether from the topology, typed or assumed; GROMACS runs give charges from the topology, LAMMPS runs from the Atoms section of the data file, atom styles `full` and `charge`, summed per molecule: `lammps_mdsystem.py deck --charges` prints `charge ID Q`, asked for by `charges yes` in `lammps.mdsystem`), two ways from their mean-square displacements: `Nernst-Einstein` (each kind of ion alone) and `collective` (displacement of the total charge, cross terms included, noisier), each with an error from 5 blocks, plus transference numbers, diffusion coefficients (10^-5 cm^2/s), `series` the three MSD curves; `notes` warn on a run too short for the fit, under 10 ions of a kind and frames too far apart (`mdanalysis --conductivity groups.txt --traj F --temperature K`); in the panel **Ionic conductivity**, `gmxa analysis conductivity`, `gmxa set temperature K`, `gmxa set chargeref|chargesel E`; `mdanalysis --conductivity ... --ions FILE`, one ion per line `ref|sel charge atom mass [atom mass ...]`. In the MD Analysis panel: **RMSF per atom or residue**, with **Colour atoms by RMSF** for the structure, and **Hydrogen bonds** with the table; script fields `gmxa set distance\|angle`, `gmxa set plot correlation`, and `gmxa dump` writes the table as `#table` lines. ECCE-MD (`rdf`, `energy`, `density`, `chains`) and LAMMPS (`rdf`, `energy`, `density`, `chains`, `rms`, `rmsf`, `gyrate`, `hbond`, with `viscosity`, `elastic`, `heat`) runs need no `gmx`; the panel offers the same, and ECCE fetches `lammps.lammpstrj` with the run (#1484) |
| `ecce-mocomp` | Atomic-orbital composition of one molecular orbital (`CALC --mo N\|homo\|lumo [--beta] [--method mulliken\|c2] [--min PCT] [--by ao,shell,type,atom] [--tsv]`), `--list` the orbitals, `--spin` Mulliken spin populations |
| `ecce-density-field` | ELF, LOL, reduced density gradient, sign(λ2)ρ or density from a calculation's stored orbitals as a cube file (`CALC --field F [--spacing A] [--margin A] [--threads N] -o out.cube`), or all fields at points (`CALC --at X,Y,Z`). `--field deformation`: the molecule minus neutral, spherical Hartree-Fock atoms in the same basis; prints its integral, which is minus the charge; refused with a core potential or when the orbitals don't fit the stored basis. Fukui functions: `--field fplus-lumo\|fminus-homo`, or `fplus\|fminus\|dual` with `--added CALC --removed CALC`; `--condensed` gives them per atom. Make the two ions with `ecce-series --fukui CALC` (Organizer: Follow-up Calculations > Fukui Calculations (N±1); test hook `fukui URL`), launch them and keep the names `<name>_electron_added`, `<name>_electron_removed`: the Surfaces panel finds them by name. Local data |
| `ecce-pdbqt` | Prepare AutoDock PDBQT files for docking: (a ligand gets missing polar hydrogens atom by atom, also when it already has nonpolar ones, #1360) `--frag FILE --atoms LIST --as ligand\|receptor -o OUT`, `--ligand FILE.sdf`, `--receptor FILE.pdb [--keep-residue A,B]` (the protein is always kept; the named HETATM residues, waters too if named, are added to it, #1363), `--info FILE`. A ligand's formal charges are the input file's (SDF charge column / `M  CHG`) when it states any, otherwise derived from bond orders and valence (a `--frag` ligand always takes this route); if they cannot be derived the atoms stay neutral. One plain line `ecce-pdbqt: formal charges: ...` says which route was taken: on stdout with `-o`, on stderr otherwise (#1313) |
| `ecce-pockets` | Binding-pocket detection on a PDB file (#1320, core only; not yet installed or in a menu): `FILE.pdb [--spacing A] [--margin A] [--probe A] [--max-ray A] [--min-score N] [--min-volume A3] [--lining A] [--top N] [--keep-water] [--keep-ligands] [--rank volume\|descriptors\|linear] [--w-apolar X] [--w-enclosure X] [--w-mouth X] [--w-size X] [--w-spread X] [--w-volume X] [--w-open X]`. `--rank descriptors` orders pockets by score x apolar-fraction^wA x enclosure^wE x (1 - mouth-fraction)^wM (exponents default 1; 0 drops a descriptor). `--rank linear` orders by a weighted sum of four descriptors -- point count, spread, volume and open surface -- each min-max normalised across the pockets of that one structure, which is how fpocket's own score works; the weights default to 0.48, 0.09, 0.04 and -0.40 (open surface counts against). The default `volume` order is unchanged. The listing adds apolar, mouth and rank per pocket. Prints each pocket's score, volume, centre, extent and lining residues; waters and residue-name-classified ligands are ignored by default. Warns when an element had no van der Waals radius |
| `ecce-docksplit` | The docking receptor/ligand split (#1335), which `ai.vina`, `ai.xtb` and the Builder's Vina box use: `(FILE.pdb \| --frag FILE.frag) [--atoms LIST] [--print ligand\|receptor\|both\|report] [--no-residues] [--prog NAME]`; `ECCE_DOCKSPLIT` names the binary for the ai scripts. Prints the ligand (or receptor) atoms as 1-based ranges; the automatic-choice notes go to stderr; exit 1 with `docking error: ...` when the system is one molecule or the atoms are bad |
| `ecce-dock-compare` | The comparison view of a docking series (#1373): `[--window KCAL] [--hbond-distance A] [--hbond-angle DEG] [--csv | --json] <folder or calculation>`. One row per ligand of the folder's Vina calculations, best affinity first: best score (kcal/mol), how many poses lie within `--window` of it (default 1), the pose count, the contacted residues of the best pose (the contact ranking's own top few, which is what the counts of hydrogen bonds and salt bridges are over), and any `ecce:qsar.measured` value the batch table carried. A row whose ligand had to be guessed from the poses is marked `[ligand guessed]`, since its contacts rest on that guess. The members share one receptor and one search box, so a member docked in a different box is marked `[a different box]` and the report is flagged not comparable. Every output repeats what a Vina score is worth: it ranks the poses of one ligand well and different ligands poorly. Exit 1 when the folder holds no docking calculation |
| `ecce-site-screen` | Interstitial or vacancy site screening of a periodic host: `make <template> interstitial\|vacancy --element X`, then `results <folder>` for E - E(host) in eV |

See the matching help page for inputs, options and units.

### Administration

These run on the machine that hosts or connects to a data server, not on a
calculation.

| Command | Purpose |
|---|---|
| `ecce-diagnose [-o directory] [run-directory]` | Collects what is needed to diagnose a problem into one text file, `ecce-diagnostics-<time>.txt`; it needs no running ECCE. Windows: `ecce-diagnose.cmd [-o directory]` in the installation folder (desktop by default). On macOS it also copies the newest five crash reports of ECCE's programs from the last 7 days (`~/Library/Logs/DiagnosticReports`, `/Library/Logs/DiagnosticReports`) into `crash-reports/` beside it. Help > Report a Problem... logs each step on stderr as `Report a Problem: ...` (Organizer hook `reportproblem`); without an archive it says why and where the files are, and leaves no empty folder. Changes nothing; sends nothing. `bin/ecce_report.py` replaces passwords, keys and tokens by `<masked>`, and user, computer, calculation and project names, addresses and folders by `<user>`, `<computer>`, `<name>`, `<address>`, `<path>`, in this file, in Report a Problem and in `ecce --bug`; if it cannot, no file or archive is made. The environment and shell startup files are not copied. It cannot find every name: a person must read the file before attaching it to an issue. `ecce --bug` runs it too |
| `ecce-remote-setup <server-host> [data-port]` | Points this client installation at a central server; run once per client installation, as the owner of the installation. Users then start `ecce -remote` |
| `ecce-dataserver-start`, `ecce-dataserver-status`, `ecce-dataserver-stop` | Start, check and stop this user's data server (`ecce-dataserver-stop --if-unused` refuses while another session or a job still uses it). A per-user data server is deprecated since 9.7.1 and will be removed in 9.9 (still present in 9.8): the start prints a warning to stderr each time and leaves `~/.ECCE/dataserver-notice` for the Gateway to show once (marker `~/.ECCE/dataserver-notice-shown`; `ECCE_NO_DATASERVER_NOTICE=1` leaves no notice, as the isolated tests do). A central server (`~/.ECCE/mosquitto.server`, an 8.x `activemq/server`, a non-loopback listen setting or TLS) and a shared-broker install get neither, and the Gateway shows it only in a session on the per-user data server (#1465) |
| `ecce-dataserver-adduser` | Add an account to this user's data server (`-b USER PASS [FIRST] [LAST]` or `--stdin USER [FIRST] [LAST]` without prompts); `--passwd USER` changes an existing account's password from stdin or interactively |
| `ecce-site-publish [DIR]` | Copy this install's site machine list to where the data server serves it to `-remote` clients |

## Checking a result

In this order:

1. **State.** `.ecce-meta` `state`: Completed means the code finished
   normally, not that the result is right. For Killed, Incomplete, Monitor
   Error or System Error read `runStatusReason`.
2. **The run log.** `Outputs/eccejobstorelog.ecce_run_log` shows submit,
   queue and monitor events; a failed submit leaves the calculation Ready with
   the reason there.
3. **The output.** The end of `Outputs/` file and the code's own convergence
   lines.
4. **The parsed properties.** Read `Props/` first, units are in the XML. A
   scalar is `<value name="TE" units="Hartree">...</value>`, a vector
   `<vector name="VIBFREQ" rows="30" units="cm-1">...</vector>`; orbitals and
   geometry traces are tables.
5. **The chemistry.** An optimisation converged by the code's criteria rather
   than stopped; 0 imaginary frequencies for a minimum and exactly 1 for a
   transition state, along the intended coordinate; the same method, basis,
   dispersion, density fitting and solvent model before energies are compared; electronic,
   ZPE-corrected and Gibbs energies not mixed; open shells with spin
   multiplicity as intended and S2 near its ideal value; the basis set listed
   once; the geometry sensible (bond lengths, nothing dissociated); for MD,
   equilibration reached before averages are taken.

State what was checked and what was not. Do not claim agreement with the
literature or another program without having compared.

### Gaussian 16 importer byte contract

`Gaussian-16.expt <output>` runs with Python 3 and writes `.frag`, `.param`
and, when available, `.gbs` beside the output. `gaussian-942std` remains a
separate translator invoked by path. `ctest --test-dir build-cmake -R
'^parsers_expt_g16_bytes$'` replays real outputs, the #107 partial-output
fractions and crafted route, theory, geometry, GEN-basis and byte cases
against original-Perl goldens.
The Gaussian 16 route `/GEN` always carries `5D 7F` or `6D 10F` (the d/f choice), also when every set is named (#856); `tests/parsers/g16_name_vs_exponents_test.py` runs g16 (skips without it) and checks that a set by its built-in name and ECCE's exponents agree to 1e-7 Eh in both conventions (Pople, Dunning, def2, def2 with an ECP on I). To audit with an original script directory:
`python3 tests/parsers/expt_port_test.py --code g16 --oracle-dir DIR
--artifacts DIR2`; each stdout, stderr, status and written file is compared
with `cmp` and `sha256sum`. `--self-test` deliberately corrupts stdout and
must fail.

### Properties

`Props/<KEY>` files. Common keys:

- Energies: TE (Hartree), TEVEC (per optimisation step), DELTAE, EGIBBS, ETIME.
- Geometry: GEOMTRACE (per step); SCANENERGY, SCANGEOM, SCANCOORD (relaxed
  scans); IRCCOORD, IRCENERGY, IRCGEOM (IRC path). The Builder lists
  Geometry Trace when GEOMTRACE is stored, and Geometry Step Plots (per-step
  vectors such as TEVEC, PRESSVEC) when it is not (GROMACS tasks) or when the
  cell or the stress changes from step to step.
- SCF per step (#706): SCFITERVEC (SCF iterations of each geometry step) and
  SCFCONVVEC (1 = that step's SCF converged, 0 = not), unit NA, same length
  as TEVEC when both are stored. Written for ORCA, CP2K (all inner SCF runs
  of a step added up), Quantum ESPRESSO, ECCE-QM (`scf_iterations N` and
  `scf_converged 1|0` after `energy_step`), Gaussian 16 (one per `SCF Done`) and
  NWChem (all SCF iterations since the last gradient; a failed SCF ends the run,
  so the vectors are then one longer than TEVEC). A script reads them as it reads
  TEVEC: `Props/SCFITERVEC` and `Props/SCFCONVVEC` are vector files (layout:
  `scripts/ecce-check-props`); there is no `ecce props` command in this
  tree. The Geometry Trace and Geometry Step Plots list both as series and
  name the steps with SCFCONVVEC 0 under the plot; a large cross marks them on
  any series drawn against the step.
- Gradient: EGRAD, EGRADVEC.
- Comparing spectra (#562): in the Spectrum window, Compare... opens a window
  beside the plot; tick up to five other calculations of the folder to draw
  their spectra (scripts: `vibspectrum <csv> <calc1,calc2,...|-> <diff> <file|-> <zoom|->`
  takes several comma-separated names; none or all of them are applied).
- Vibrational spectrum files (#986): the Spectrum panel's Experimental...
  (script `vibspectrum <csv> <calc|-> <diff> <file|-> <zoom|->`,
  `ECCE_SPECTRUM_EXPERIMENTAL=<file>`) accepts JCAMP-DX besides text columns.
  Export .csv... writes JCAMP-DX when the file name ends in `.jdx`, `.dx` or
  `.jcamp` (`spectrumcsv`, `ECCE_SPECTRUM_CSV=<path>.jdx`, or the first
  argument of `vibspectrum`): one LINK file, block 1 the broadened curve
  (XYDATA, width and scaling factor in `##$` lines), block 2 the sticks
  (PEAK TABLE, mode number as a `$$` comment); width 0 gives the peak block
  only. Reading it back takes the first block, the curve.
- Vibrations: VIBFREQ (cm-1; leading near-zeros are translations and
  rotations), VIBIR (km/mol), VIBRAM, VIBRAMDEPOL (panel "Raman Depolarization Ratios"), VIBSYM.
- Orbitals: MO, ORBENG, ORBOCC, MOAOORDER; LOCMO, LOCMOENG, LOCMOOCC,
  LOCMOLABEL (localised orbitals, ECCE-QM; e.g. `sigma C1-C2 (sp1.6/sp1.6)`,
  `lone pair O2 (sp1.2)`, and `(d)`/`(f)` on a metal centre whose d/f share
  exceeds its s+p, e.g. `sigma Ti1-H2 (d/s)`).
- Charges: MULLIKEN, LOEWDIN, HIRSHFELD, CHELPG, MK, APT where computed.
- ORCA EPR: EPRG (one row: g1, g2, g3, g_iso, dimensionless), EPRA
  (per requested nucleus: A1, A2, A3, A_iso in MHz), EPRQ (per nucleus
  with a quadrupole result: Cq, Q1, Q2, Q3 in MHz). In the Builder's
  Magnetic resonance group these are **EPR g-tensor**, **EPR Hyperfine
  Couplings**, and **EPR Quadrupole Couplings**. Nuclear row labels retain
  ORCA's zero-based output indices and element symbols; only computed nuclei
  appear. Q1..Q3 use ORCA's printed spin-Hamiltonian prefactor and eta.
  Import or reparse an ORCA output containing EPR sections to populate them.
  See the help page `orca-epr` for conventions and the required input.
- Other: DIPOLE, S2; for MD TIMEVEC, TEMPVEC, PRESSVEC, MDPEVEC, MDKEVEC (one
  value per energy row, at TIMEVEC) and FRAMETIME (ps, one per GEOMTRACE frame):
  pair energies and frames by time, never by number. Quantum ESPRESSO `Dynamics`
  also stores FRAMETIME (the `time =` line of pw.x, published with each frame).

The full list with units is `data/client/config/properties` in the ECCE
source. A Quantum ESPRESSO or ECCE-PW run stores its cell, energy, forces, stress,
`bands` (path), `bands_scf` and `dos` in `results.h5`, in atomic units
(`ecce-results dump results.h5` prints them); the Band Structure panel reads
KPOINTS, KEIGEN, BANDPATH, BANDS, BANDSBETA, BANDFILL, BANDFILLBETA, BANDGAP,
EFERMI, DOS, DOSALPHA, DOSBETA, VALENCETOP and CONDUCTIONBOTTOM from it when
the calculation does not have them otherwise.
`ecce-results` converts orbitals and Hessians from Molden, fchk and
ORCA files, and CP2K's Molden file plus its output (`ecce-results convert
cp2k-MOS-1_0.molden r.h5`, then `ecce-results convert cp2k.out r.h5`; the
orbitals are valence only and the file records the GTH core charges), into one
HDF5 file with the electrons a core potential replaces, per atom, and checks the conversion (help page "The
results file format").

## Documentation shipped with ECCE

The help pages are in `<install>/doc/help/` (sources `help/src/*.md` in the
repository). Read the page before explaining a feature, for example
`launch-selected`, `reconnect-selected`, `run-states`, `ecce-qm-files`,
`machines`, `register-machines`, `importing-a-calculation`. Do not guess menu
names.

## Keeping this file current

A new command or option is added to this file in the same change that adds it,
as for the help pages. `tests/ai/agents_md_test.py` fails when a command
named under "Commands" is not in the build.

### NMR chemical shifts (#384)

Builder **Properties > Magnetic resonance > NMR spectrum** uses `ISOSHIELD`
(ppm; isotropic shielding from the parsed tensors). Choose H (1H), C (13C)
or another element and supply its reference shielding. Defaults are empty;
there is no implicit TMS value. `delta_ppm = sigma_reference - sigma_atom`.
Reference calculation chooses a sibling calculation in the project folder
and averages its shieldings of the selected element. Use the same method,
basis and solvent; ECCE does not verify this. References are separate per
element and live only as long as the panel. The reversed ppm plot groups
atoms whose shifts span at most 0.01 ppm, at their mean shift, with atom
count as stick height. Clicking selects the group's atoms (1-based numbers
in the table and exports). J-couplings are outside this view.

With `ECCE_BUILDER_SCRIPT`, after `property NMR spectrum`:

- `nmr element H|C|SYMBOL` selects an element present in the structure.
- `nmr reference VALUE|empty` enters a shielding in ppm or clears it.
- `nmr calculation NAME` takes that element's mean shielding from a sibling
  calculation with the given name.
- `nmr width PPM` sets Lorentzian FWHM (0: sticks only).
- `nmr click N` clicks group N, numbered from 1, and logs selected atoms.
- `nmr csv PATH` exports reference provenance, grouped and per-atom data,
  plus an area-normalised envelope in nuclei per ppm when width is positive.
- `nmr png PATH` exports the current plot at 1200 by 760 pixels.
- `nmr status` prints element, reference, width, axis direction and groups.

The script logs `NMR: ok=0|1`; export is refused without a reference. Put
`background 1 1 1` before screenshots. Help: [NMR spectrum](../help/src/importing-a-calculation.md#nmr-spectrum).

## Scripted large ECCE-QM launches

The stand-alone Launcher asks **Large ECCE-QM calculation** in a wx modal
dialog. Its `ECCE_LAUNCHER_SCRIPT` hook accepts `answer yes` after
`launch` (or `sizecheck`) to choose **Launch anyway**; `answer cancel`
keeps the calculation Ready. The memory part of the warning counts the fitted
integrals when Density fitting is on (from about 300 functions);
`sizetext ATOMS FUNCTIONS fitted|full` prints it, and `sizefitted` prints
whether the opened calculation's stored settings ask for density fitting
(yes/no). `answer ok` and `answer no` handle other
wx modal dialogs. Commands run in order, including while a dialog is open.
`layout` FAILs for every pair of visible sibling controls that overlap and
every control outside its parent's client area, after idle layout (#1438).

`ecce-launch --accept-large-qm CALCULATION` explicitly accepts the size
warning. The Organizer's batch submission already proceeds without this
question, including when the option is omitted. `ecce-launch --help` lists
the option. This does not change the calculation's resource settings.

## Writing a GUI test script: counted checks

A test script states how many checks it runs, so a run that skipped its
body cannot report PASS (#1309):

```python
import checks                        # tests/apps/checks.py
CHECKS = checks.Checks(12, "ssh listing async")
check = CHECKS                       # check(ok, what, detail="") -> bool
failures = CHECKS.failures           # for scripts that append their own
...
return CHECKS.report()               # 0 pass, 1 fail, 77 skip
```

- A script that keeps its own `check()` states the floor in one comment line,
  `# ecce-checks: N`; `tests/guard` then fails a run with fewer checks (calls
  of a check, asserts, `if`s that record a failure) than N.
- `CHECKS.expect(n)` raises the count once the work is known (one case per
  example folder, say). The declared count can never be zero.
- `CHECKS.skip(reason)` states a skip; without it, a run that recorded no
  check fails with "only 0 of N checks ran".
- A script that drives `run_tests.main()` with its own `checkApp` ends with
  `CHECKS.recordOn(results)` instead of its own `results.fail(...)`.
- `run_tests.py` itself fails a run that swept no app and ran no check
  module, and a `--check MODULE` that recorded nothing.
- `ctest -R apps_checks_helper` (`tests/apps/checks_test.py`) covers the
  helper; it needs no install, display or services.

MO Diagram size rule (#1561, `frontierOnly()` in MoDiagramPanel.C): the
correlation diagram for at most six atoms other than H, or for a point group
other than C1/Cs/Ci/C2 (the group the panel finds, the skeleton's for a
complex); otherwise the frontier levels HOMO-5..LUMO+5 only (no fragment
columns, no lines, no core), said in the text under the diagram. An atom or
bond pick (`ECCE_MODIAGRAM_PICK`) always gets the full diagram. **Show core
orbitals** is on by default for up to five atoms (the stored choice, kept per size class, wins).
Builder script: `modiagram <name> frontier 0` writes `frontier=0|1 levels=N
fragments=N links=N core=N`. Test: `tests/apps/modiagram_frontier_test.py`.

Builder script: `modiagram <name> exportsvg|exportpng <n>` writes the MO
diagram as the window draws it, calculation column included (no hint lines), to `<name>.svg` or
`<name>.png`; for PNG, `n` (1 to 4) is the size as a multiple of the window.
`modiagram <name> export <path> [scale]` writes to any path (`.svg`, or `.png`
at `scale` 1 to 4, default 1). The panel's **Export...** button does the same
and remembers the last folder. In a low or narrow window close levels share a
label line ("7a1g, 5eu"), `+N` stands for N labels that did not fit and `σ(…)`
for a construction label without its orbitals: enlarge the window before
reading labels from a picture. `tests/look/modiagramlabels.py` checks this.

Builder script: `modiagram <name> zoom <n>` opens the enlarged phase sketch
(#370) of the n-th small sketch drawn (0-based; `-1` closes it),
`modiagram <name> zoomangle <deg>` sets its turn about the vertical axis and
holds it, `modiagram <name> zoompng 0` writes its picture to `<name>.png`,
`modiagram <name> zoomstate 0` only reports. Each answers in `<name>.txt` with
`sketches=`, `open=`, `planar=`, `angle=` and `timer=` (1 while it turns).
In the panel a click on a small sketch opens it, Esc or a click outside closes
it. `tests/apps/modiagram_sketch_zoom_test.py` covers it.

Builder script: `modiagram <name> core 0|1` sets **Show core orbitals** and
writes the core levels drawn to `<name>.txt`; `modiagram <name> coreshown 0`
only reports, `showcore 0|1`. The checkbox is on by default for molecules of
up to five atoms; a choice is saved separately for those and for larger ones.
`tests/apps/modiagram_core_pref_test.py` covers it.

`ECCE_AUFBAU_ONLY=<atom>` in `tests/apps/modiagram_aufbau_test.py` now
selects the cases before the count is declared, so a name that matches
nothing fails the run instead of passing it.

## Docking: the search box is measured (#1411)

Verify reports the box at both ends, as `boxsize` findings (UNSURE, warn
never block): above 27 000 A^3, the threshold Vina itself warns at, because
the search covers the whole box; and below the ligand's own span, measured
as the largest distance between two of its atoms, because the ligand is
docked in every orientation and most will not fit.  The separate `box`
finding (#1296) is the other question -- whether the box holds any receptor
at all.  File > Add Structure now also sets `ES.Runtype.Vina.BoxUnplaced`,
as docking set-up does: that path parks the ligand clear of the receptor in
the same way, so the automatic box follows it off the protein, and until now
the "box has not been placed" warning was skipped there entirely.

## Docking: a repeated deck comment (#1446)

A deck may carry more than one `#| LIGAND_ATOMS=`, `#| RECEPTOR_ATOMS=` or
`#| FLEXIBLE_AMIDES=` after a hand edit in Final Edit.  **The last line wins**,
everywhere: that is what the editor's `vinaDeckBox` already did, what this
parser does for Vina's own box keys, and what `gensub` now does -- its three
`sed -n` extractions end in `tail -n 1`.  Before that the shell variable held
every matching line at once, so the job prepared an atom list the editor never
showed, and a repeated `FLEXIBLE_AMIDES=1` became `1\n1`, which fails the
`= 1` test and silently turned flexible amides off.  Verify also names the
repeat, as a `duplicate` finding: UNSURE when the lines agree, BAD when they
do not, saying which value is used.  Do not add a second reader for these
comments without matching that rule.

## Docking: what the structure still needs (#1442)

`DockSetup::preparationNote` (wx-free, `tdat`) returns one sentence when the
receptor still holds crystal waters or either structure has no hydrogens, and
an empty string when there is nothing to say.  It is shown under the pickers
in New > Docking (Vina) and as a `preparation` finding (UNSURE) in the
Calculation Editor's Verify.  ECCE never changes the stored structure.  It does
not say the donors go unscored, because launch does add the polar hydrogens
to the PDBQT it writes (`ecce-pdbqt`, unless `--no-add-hydrogens`); what the
note says is that those are placed from the geometry alone and not kept, so
adding them in the Builder is what lets you see and keep them.  When there
are waters it advises deleting the solvent first, then Tools > Add Hydrogens.

The Calculation Editor's "Not ready" line for a structure with open bonds
(nubs) names them: `Not ready: 6 open bonds (on HOH 401, LYS 23 NZ, and 4
more), drawn as orange balls. In the Builder, close them with Add H, or select
the balls and delete them.` It is the first note in the editor and part of the
message after Save. The Organizer's summary has a **Not ready** row for a Created
calculation, and `ecce-launch` gives the open bonds as its reason (residue name and number,
plus the atom name except for water; element and index when there is no
residue; five named at most). The same list ends the Builder script hook
`addhydrogens` line (`BUILDER: addhydrogens h=H added=A nubs=N in <list>`);
the Calculation Editor hooks print the line as `notready=`.

## Docking set-up: other copies of the ligand (#1444)

A crystal structure usually holds the ligand in every chain.  After the
protein-and-ligand question, set-up asks whether the other copies are taken
out of the receptor; removing them is the recommended default, since a copy
left behind is reported as a contacting residue and fills a second copy of
the site.  The question is asked only when the ligand is a single residue of
its own kind (LigandSelect::RES_OTHER) and the candidate is a whole molecule
of its own -- every atom of it carries the ligand's residue name, it hangs
together by itself (`DockSplit::components`), and it weighs the same as the
chosen ligand.  Residue name and atom count alone are not enough: an N-linked
glycan, a phosphoserine, a residue split by an insertion code or an alternate
location all match that way while being bonded into the protein, and removing
them would cut the receptor apart.  Script hook: `docksetup copies yes|no` (before the Open File...
that triggers the split), and `docksetup info` now ends with `ratoms=<n>`,
the receptor's atom count.

## The Vina scripts are Python (#868)

`scripts/parsers/ai.vina`, `dock.poses` and `vina.launchpp` are Python 3
(stdlib only, element table from `pertab.py`); nothing in the docking path
needs Perl at runtime.  `ai.vina` is built on `ai_common.Generator` like the
other input generators.  Parity with the Perl they replace is held by
`parsers_ai_inputs` (24 `vina/*` cases: every deck, side file, stdout, stderr
and exit code) and `parsers_vina_port` (17 cases for the two helpers, run
against the originals kept in `tests/parsers/perl/` whenever perl is there).

## Example set of the LAMMPS pack: Reactive Molecular Dynamics (#1177)

`packs/LAMMPS/examples/reactive-dynamics/lammps-hydrogen-burning`, a stored ReaxFF
run (SPECIESTAB, TEVEC, GEOMTRACE). It was made with
`tools/examples/make_launched_example.py --build BUILD packs/LAMMPS/examples/hydrogen-burning`,
which launches the example's own deck through ECCE with a program that replays
the stored output; use the same tool for any other long run.

### Low frequencies in Gibbs energies (#1512)

One per-user setting (`Display/GibbsTreatment` in `wxbuilder.ini`, unset:
`qrrho-grimme:100`) for Energy Calculator, Reaction overview, the
Thermochemistry and Reaction Energies panels and a workflow's key data and rates;
a change in one window redraws the others. Organizer script command
`gibbstreatment [name]` prints it, after setting it when an `ecce-thermo` name is
given. `ecce-thermo`, `ecce-rate` and `ecce-ensemble` do not read the setting: they
default to `qrrho-grimme:100` and take `--treatment` (`--chosen` for a list of
reactions). Properties, exports and `ecce-si-export` give the program's own G.
With the same treatment, the Energy Calculator and the Reaction overview give
the same ΔG, and for ORCA (Grimme qRRHO at 100 cm⁻¹ is its own) it equals the
sum of the stored EGIBBS once every calculation stores its THERMOSIGMA. A
calculation without THERMOSIGMA or PNTGRP gets σ = 1 (the `symmetry` line of
`ecce-thermo --json` says "assumed"); the stored ORCA examples carry ORCA's σ.
`tests/apps/gibbs_one_reaction_test.py` checks both windows against the hand sum
for butadiene + ethylene → cyclohexene.

### Energy unit (#520)

One per-user setting, `Display/EnergyUnit` in `wxbuilder.ini` (`kJ/mol`,
`kcal/mol` or `Hartree`; absent = kJ/mol). Relaxed Scan, IRC Path, Reaction
Energies, Geometry Trace (with its conformer table) and the step plots read and
write it, and every open one is redrawn when it changes. Scan, IRC and Reaction
draw differences; the trace and step plots draw kJ/mol and kcal/mol relative to
step 1 and Hartree as stored.

Scripts never see the setting: `scancsv`, `ircpath` and `rxnenergies PATH
[kcal|hartree]` write kJ/mol unless a unit is named, and the column header names
the unit (`relative_energy_kJ/mol`); the pattern rows of the trace stay in
kcal/mol, stored properties and absolute energies in their own units (Eh).
`energyunit [kJ/mol|kcal/mol|Hartree]` picks the unit in an open panel (stored
for the user) and prints `BUILDER: energyunit PANEL | UNIT | AXIS | HIGHEST` per
plot.

Reaction Overview keeps its rows in kJ/mol and converts what it shows; the
Organizer test command `reactionoverview FILE TREATMENT PNG CSV T SHOT
[kcal|hartree]` prints the shown table (`shown`), the copied text (`copied`) and
writes the CSV in the named unit (`dG_kcal_mol`, `dG_hartree`), its `reaction`
lines always in kJ/mol.

Thermochemistry: the contributions table (U, U + ZPE) follows the setting, H and
G stay in Hartree; the `thermo` command prints the column names with their units
in a `thermocontrib columns|...` line.

Umbrella sampling: the PMF plot, its text, Details and the Noise field follow the
setting; `umbrellawham noise=` is always kJ/mol, and `umbrellaexport PATH
[kcal|hartree]` writes `pmf_kJ_per_mol` unless a unit is named. WHAM itself runs
in kJ/mol; `ecce-umbrella` has no unit option.

MD Analysis and NWChem MD Plots: every value whose unit is kJ/mol or kcal/mol
follows the setting (energies of the whole box); other and reduced units stay.
`gmxa csv PATH [kcal|hartree]` writes kJ/mol unless a unit is named, `mdfiles csv`
always kJ/mol; `ecce-gmxanalysis` has no unit option.

Fixed units: pull force and force constants (kJ/mol/nm), Key data, rates in kJ/mol; Vina scores, docking interaction energies, NWChem
metadynamics in kcal/mol; the MLP site screen in eV. The Conformers panel and
its relatives follow the setting; `gtencsv FILE [kcal|hartree]` writes kJ/mol
unless a unit is named (column `energy_kJ_per_mol`); Energy Sums shows Eh, kJ/mol, kcal/mol and eV side by side.

- Geometry Step Plots derives cell lengths, angles and volume from LATTICEVEC when it has
  more than one step (`src/apps/builder/CellStepSeries.H`, keys `cell:a` ...), and shows a
  start/final/reference table (reference step chosen by the user). CP2K: `cp2k.latvec` reads the
  "CELL|" block per step (a block equal to the one before is dropped: CELL_OPT prints the start
  cell twice; a single point keeps its one cell; fixture `si8_cellopt.cp2kout`, a real run) and
  `cp2k.pressure` reads "OPT| Internal pressure [bar]" as PRESSVEC (Bar, one per step, the
  start included). Per-step pressure also exists for GROMACS, LAMMPS
  and ECCE-MD (PRESSVEC); QE and ECCE-PW store only the final STRESS/PRESSURE.

ORCA Cartesian optimisation: `ES.Runtype.GeomOpt.Coordinates=Cartesian` (Runtype
Details, "Optimise in:", Geometry/GeoVib, Find: Minimum only) writes `! COpt` instead of
`Opt`. Absent or `Internal`: the input is unchanged. With bond/angle/torsion constraints or a
scan ai.orca writes `Opt` and a `[COpt]` warning (ORCA 6.1.1 refuses COPT there; frozen atoms
are fine). OptTS is never changed (ORCA needs `%geom Step GMF` for a Cartesian TS search).
verifyinput adds an UNSURE `coordinates` note when an ORCA input with `Opt` has an angle
within 5 degrees of 180 between bonded atoms. Test: `orca_copt`.

ORCA (#282, #471): `ES.Runtype.ORCA.UsePolarizability=1` writes `%elprop Polar 1`
for any run type; `orca.polar` stores POLARIZ (XX XY XZ YY YZ ZZ, a.u.). Run types
`Transition State (NEB)` and `(NEB-CI)` beside `(NEB-TS)`; the final PATH SUMMARY
(`orca.nebpath`) and `orca.orcain_MEP_trj.xyz` (`orca.nebgeom`) fill IRCCOORD,
IRCENERGY and IRCGEOM, so the IRC Path panel shows the path. The energy of an NEB
or NEB-CI calculation (any code) is that of its highest image between the ends. If
an end is as high as every image, there is no TS energy: "the highest point of the
band is its end: no barrier was found".

CP2K (#591): the same two run types, `Transition State (NEB)` (IT-NEB) and
`(NEB-CI)` (CI-NEB), with the same keys: `ES.Runtype.NEB.Images` (between the ends;
CP2K gets Images + 2 replicas), `.Spring` (Ha/bohr^2), `.PreoptEnds`
(Automatic/Yes/No, as for ORCA) and `.MaxIter`; reactant, product and guess as above,
`ai.cp2k` writes `RUN_TYPE BAND` and `&MOTION/&BAND` with the structures as `&REPLICA`.
`cp2k.bandpath` (through `cp2k.wholeout`) takes the last frame of each `<project>-pos-Replica_nr_N-*.xyz` into
IRCCOORD, IRCENERGY and IRCGEOM. `verifyinput -c CP2K` checks that every replica has
the atoms of the structure.

Quantum ESPRESSO (#182): the same two run types, run by the `neb.x` beside the registered
`pw.x`. `(NEB)` has no climbing image, `(NEB-CI)` has `CI_scheme = 'auto'`. Keys:
`ES.Runtype.NEB.Images` (between the ends, default 5; neb.x gets Images + 2), `.MaxIter` (100),
`.PreoptEnds` (as above; `first_last_opt`), `ES.Runtype.PW.NebPathThr` (eV/Angstrom, 0.05),
`ES.Runtype.PW.NebSpringMax` and `.NebSpringMin` (Ha/bohr^2, 0.1 each). `ai.qe` refuses ends that
differ in number or order of atoms, or in the cell when the comment line of `neb_product.xyz` has
`Lattice="..."`; an atom that crosses the cell boundary is taken the shortest way and named on
stderr. `qe.nebpath` reads `<prefix>.path` into IRCCOORD, IRCENERGY and IRCGEOM.
`verifyinput -c QuantumESPRESSO` checks `&PATH`, the atoms of every image and the pw.x part.

Ends of a path in a crystal (codes with `<Periodic>true</Periodic>`, a structure with a cell): atoms are
moved by whole lattice vectors only, never rotated or shifted. ECCE writes the product's cell as
`Lattice="..."` into `neb_product.xyz`; `ai.qe` and `ai.cp2k` refuse a cell that differs by more than
0.001 Angstrom. A common displacement of most atoms above 0.3 Angstrom gives a warning and is kept.

Molecular and solvent-accessible surface (#969): the Surfaces list has "Molecular surface"
and "Solvent-accessible surface" for every calculation, no wavefunction needed. Builder
script: `molsurface show molecular|accessible|density` (density: the MOs panel only), `molsurface hide`, `molsurface close` (as closing the pane), `molsurface probe <A>`
(0 to 5, default 1.4), `molsurface colour one|element|charge [n]`, `molsurface clear <percent>` (the
Clear box, 0 opaque to 95), `molsurface wait`
(returns when the surface is computed), `molsurface state`. `state` (and every command but
`show`) prints `BUILDER: molsurface shown=<0|1> kind=<name> probe=<A> colour=<one|element|chargeN>
area=<A^2> volume=<A^3> polar=<A^2 on N, O and their H> atoms=<N> busy=<0|1> drawn=<nodes in the scene> controls=<0|1>`. Drive it: `show`, `wait`, `state`.
A structure with a cell (#1551) gets the surface of the periodic solid: the cell's atoms and
their images, only the part inside the cell drawn, area and volume per cell; `state` adds
`cell=1 spheres=<atoms with images>`, and `atoms` stays the cell's atoms. A solid the probe
cannot enter (dense metals at 1.4 Angstrom) gives area 0 and the cell's volume, with a note in
the panel; a smaller probe shows the gaps between the atoms.
**Surface of** (#1555): "all atoms", "the selected atoms", "all but the selected atoms" or
"the protein" (amino and nucleic acid residues by name, as Tools > Receptor Surface takes
them; nothing for a structure without residues). Choosing "the selected atoms" or "all but"
takes the viewer's selection at that moment (atom indices); a frame change, an edit that
moves atoms or a later click keeps that part, and **Use selection** takes the selection
again. With nothing selected when chosen, the part taken before stays. Script:
`molsurface of all|selected|unselected|protein`, `molsurface useselection` (select the atoms
first with `select`, `select_ligand`, ...), then `molsurface wait`. `state` adds
`of=<all|selected|unselected|protein> selected=<atoms taken>`; `atoms` is the number in
the surface. The panel's text says "Of N selected atoms", "Of N atoms, all but the M
selected" or "Of the protein's N atoms".

## Hessian of a frequency run (#486)
A frequency run stores its Hessian as the result `HESSIAN`: the upper triangle
of the symmetric 3N x 3N Cartesian matrix, row by row, in Hartree/Bohr**2,
atoms and orientation as in the run's geometry (Gaussian: Input orientation).
It has no Properties panel and is not written above 200 atoms. Readers:
ORCA `<job>.hess`, NWChem `<name>.hess`, Gaussian 16 archive force constants,
ECCE-QM `begin hessian` block. `tests/parsers/hessian_test.py` checks that the
projected, mass-weighted matrix gives the printed frequencies within 0.5 cm-1.

The table of the Vibrational Frequencies panel hides the rows of translations and rotations until **Show
translations and rotations** is ticked; mode numbers still count them.

A calculation with frequencies but no infrared or Raman intensities (none stored, or all zero) opens the Vibrational
Frequencies panel on the Table, not the Spectrum; the hook `vibnote` prints `view=table` or `view=spectrum` (#1558).

When the panel is too low for the spectrum (a Viewer of about 1000 x 635), it shows the Table with the line "Not enough
room for the spectrum" above it, without changing the remembered Spectrum/Table choice; the spectrum returns when the
panel grows, and a click on **Spectrum** shows it anyway. The hook `vibvisible` prints `view=table|spectrum`, the panel
size, `room=` (the height the other controls leave; under 110 px is "too low") and `freqs=`, the frequencies whose
rows are seen without a click or a scroll (#1568).

The Vibrational Frequencies panel uses the Hessian (#486): with `HESSIAN` stored,
**Composition...**, the Mode column and the amber highlight of selected atoms
all show the potential energy distribution of `VibPed` (shares are the
diagonal terms, not renormalised; a "Cross terms %" column and the first
sentence of the window say so). Without it, or when `VibPed` refuses the
structure, they show the kinetic energy distribution and the window says why.
A calculation stored before `HESSIAN` existed has none until its output is read
again. Builder hooks for scripts and tests: `ECCE_NMODE_COMPOSITION_GRID`
(adds a `note` line with that sentence), `ECCE_NMODE_TABLE_DUMP`,
`ECCE_NMODE_HIGHLIGHT`; `tests/apps/nmode_ped_test.py` runs them.

## Psi4 (code pack `Psi4`)

Theories `SCF:RHF`, `SCF:UHF`, `DFT:RDFT`, `DFT:UDFT`, `MP2:RMP2`, `MP2:UMP2` (Energy, Geometry, Vibration, GeoVib) and
`SAPT:SAPT0` (Energy). SAPT0 needs a structure with exactly two fragments (Tools > Fragments), every atom in
one of them, closed shells; otherwise the input is not written and the message says why. Its basis set is
the setting `ES.Theory.SAPT.Basis` (default jun-cc-pVDZ), not ECCE's basis set. Memory
(`ES.Theory.SCF.Memory`) is in GB for the whole job. Results: `SAPTELST`, `SAPTEXCH`, `SAPTIND`, `SAPTDISP`
and the sum `SAPTTOT`; a SAPT0 run has no total energy `TE`. There are no orbitals.
Vibration and GeoVib (`frequency()`, after `optimize()` for GeoVib): `VIBFREQ` (cm-1), `VIBIR` (km/mol, when
Psi4 has the dipole derivatives) and `VIB`, all 3N rows with the translations and rotations first at 0, as
ORCA and ECCE-QM store them; `EZEROPT`, `ETHERM`, `ENTHALPY`, `ENTROPY` (T·S), `EGIBBS` in hartree,
`THERMOTEMP`, `THERMOPRES` (atm), `THERMOSIGMA`. Temperature and pressure: `ES.Runtype.Vibration.Temperature` (K,
default 298.15) and `ES.Runtype.Vibration.Pressure` (atm, default 1).
Coupled cluster (`CC:RCCSD`, `CC:RCCSD(T)`, `CC:UCCSD`, `CC:UCCSD(T)`, Energy only): `ES.Theory.CC.Integrals` =
`Conventional` (default), `Density fitting` or `Cholesky`; the SCF uses the same kind (`scf_type pk`/`df`/`cd`,
`cc_type conv`/`df`/`cd`). UCCSD is always conventional (Psi4 has DF/CD CC for RHF only). Core electrons are
frozen by default (`ES.Theory.SCF.FreezeCore`). Results, in hartree, from Psi4's variables: `ESCF`, `EMP2` (when
Psi4 computed it), `CORRELTN` (the CCSD correlation energy), `ECCSD`, `ECCSDTCORR` (the (T) correction, a key of
the pack, Components group) and `ECCSDTPERT`; `TE` is the highest level. An output made outside ECCE gives none of these.
Excited states (`SCF:*` and `DFT:*`, Energy or Geometry; `tdscf_excitations` at the final structure):
`ES.Theory.TDDFT.Use` = 1, `ES.Theory.TDDFT.NStates` (default 10), `ES.Theory.TDDFT.Spin` = `Singlets`, `Triplets`
or `Singlets and triplets` (N of each; RHF/RDFT only, ignored for UHF/UDFT), `ES.Theory.TDDFT.TDA` = 1 for
Tamm-Dancoff (CIS with HF), 0 for full TD-DFT/TD-HF. The molecule is run in C1 (`symmetry c1`) so the states
are the lowest N of every symmetry. TPSS and wB97X-V are refused (Psi4's kernel has no meta-GGA or VV10);
the setting is ignored for other run types and theories. Results, for the UV/Vis Spectrum panel: `EXCIENERGY`
(eV), `EXCIOSC` (length form), `EXCISYM` (spin; `-` for UHF/UDFT) and `EXCITRANS` (`occ>vir:coefficient`, 1-based MOs; `a`/`b`
suffix for an unrestricted reference; the excitations Psi4 prints, coefficient above 0.1, without the
de-excitations of full TD-DFT). Lower-case `singlet`/`triplet`: Psi4's squares add up to 1. An output
made outside ECCE in a point group keeps its states but has no `EXCITRANS` (Psi4 numbers orbitals per irrep).
Basis sets (other theories): a set from Psi4's library is named in the input, per element when the
elements have different sets (a def2 set brings its core potential); any other set is written out, and must
then have no core potential. A set for a single atom is refused.
Progress (`ecce:progress`): `scf`, `opt step=` (sent when the step is finished) and
`SAPT0 point=4/7 part=electrostatics` (parts `dimer`, `monomer-A`, `monomer-B`, `electrostatics`, `exchange`,
`induction`, `dispersion`; `done=yes` at the end).
The program is the one registered for the machine, or `ECCE_PSI4`. Help: `psi4.md`.

## OpenMolcas (code pack `OpenMolcas`)

Theories `SCF:RHF`, `SCF:UHF` (Energy, Geometry), `Multiconfigurational:CASSCF` (Energy, Geometry) and
`Multiconfigurational:CASPT2` (Energy only; a CASPT2 geometry is refused, optimise with CASSCF). The basis
set is the setting `ES.Theory.OpenMolcas.Basis`, a name of OpenMolcas's library (default ANO-RCC-VDZP),
not ECCE's basis set. Active space: `ES.Theory.CAS.Electrons`, `.Orbitals`, `.Roots` (states of the
state average); the other electrons are doubly occupied. `ES.Theory.CAS.Spectrum` (check box "UV-vis spectrum of the states
(RASSI)", default 1) adds `&RASSI` after the last module when `.Roots` is 2 or more (after `>>> END DO` in an
optimisation; for CASPT2 the JobMix file with `EJob`, so the energies are the SS/MS/XMS-CASPT2 ones). `ES.Theory.CASPT2.Kind` is `SS-CASPT2`,
`MS-CASPT2` or `XMS-CASPT2`, with `.IPEA` and `.Imaginary` shifts (hartree). Dialog labels: Electrons in the active orbitals, Active
orbitals, States averaged (equal weights), UV-vis spectrum of the states (RASSI), With several states, IPEA shift, Imaginary shift. No symmetry is used. Memory
(`ES.Theory.SCF.Memory`) is in GB for the whole job; the input sets `MOLCAS_MEM` in MB. The input
is refused, with the reason, for an RHF doublet, a wrong electron parity or an active space that does not
fit the electrons. Results: `TE` (CASPT2, else CASSCF, else SCF), `ESCF`, `ECAS`, `ECASPT2` (first state),
the tables `MCSTATES` and `CASPT2STATES` (one row per state) and `NOOCC` (first state), with RASSI the UV-vis Spectrum vectors `EXCIENERGY` (eV, each state
above the lowest), `EXCIOSC` (length gauge; a pair RASSI does not list, below 1e-5, is 0) and `EXCISYM`
(Singlet, Doublet, ...), and for a
geometry run `GEOMTRACE` and `TEVEC`, one entry for each step after the first (the geometry that
SLAPAF proposes, with the energy computed there). There are no orbitals or frequencies yet.
Progress (`ecce:progress`): `scf` and `opt step=`. The program is the one registered for the machine
(`pymolcas`), or `ECCE_OPENMOLCAS`. Help: `openmolcas.md`.

## GPAW (code pack `GPAW`)

Theories `DFT:PW` (plane waves), `DFT:LCAO` (atomic orbitals) and `DFT:FD` (real-space grid), all Energy and Geometry, for a
molecule or a periodic cell: a structure with lattice vectors is periodic in all three directions, one
without is a molecule in a box. The input is a Python script, `gpaw.gpawpy`, the output GPAW's log
`gpaw.gpawout`; a script edited by hand runs as it is and its settings are not read back. Settings
(`ES.Theory.GPAW.*`): `Functional` (LDA, PBE, RPBE, PBEsol; default PBE), `Cutoff` (PW only, eV, default 400),
`Basis` (LCAO only: dzp, szp, sz; default dzp), `GridSpacing` (FD only, Angstrom, default 0.2), `Kpoints` (cell only, `2 2 2`), `SmearingCell` (eV, 0.1) and
`SmearingMolecule` (eV, 0.01) as Fermi-Dirac widths, `Vacuum` (Angstrom, 5, molecule only), `Iterations`
(300). Geometry: `ES.Runtype.GeomOpt.Iterations` (steps, 100) and `.Fmax` (eV/Angstrom, 0.05), ASE BFGS, cell
fixed. Dialog labels: Functional, Plane-wave cutoff, LCAO basis, Grid spacing, k-points (a b c), Smearing width, periodic
cell, Smearing width, molecule, Vacuum around the molecule, Max. Iterations, Force criterion. A
multiplicity above 1 is spin-polarised with starting moments adding up to multiplicity - 1, kept fixed for a
molecule; a molecule whose electron count does not fit its multiplicity, an unknown functional or basis and
k-points that are not three whole numbers are refused with the reason. Memory is not a setting. Results:
`TE` (hartree, the PAW reference energy of the atoms added back), `EGRADVEC` (hartree/bohr), `EFERMI` (eV),
`MAGMOM` (muB, pack property, spin-polarised runs), and `GEOMTRACE` and `TEVEC`, one entry per SCF (an Energy
run has one). Progress (`ecce:progress`): `scf` and `opt step=`. The program is the one registered for the
machine (`gpaw`), or `ECCE_GPAW`; with several processors it is started as `gpaw -P n python`. GPAW is not
shipped: Debian `apt install gpaw gpaw-data`, or conda-forge. A log made outside ECCE is imported (PW, LCAO and FD
modes). Constant electrode potential (GPAW's SJM, LCAO or FD and a periodic slab, written with pbc only along
the first two lattice vectors; Energy and Geometry):
`ES.Theory.GPAW.SJM` (1 = on, default 0), `SJMPotential` (V vs SHE, default 0), `SJMSHE` (absolute potential of SHE,
V, default 4.44, stored with the calculation), `SJMSolvent` (Water 78.36, Acetonitrile 35.94, Propylene carbonate
64.92; only water's cavity is tested in GPAW); the script gets `target_potential` = `SJMSHE` + `SJMPotential`,
everything else SJM's defaults; PW or a molecule is refused. Under SJM `TE` is the grand potential
(GPAW's `(Grand) extrapolated`, plus the reference), `ECANON` the canonical energy (pack property, Energies
panel), `SJMPOT` the absolute potential reached (V) and `SJMEXCESS` the excess electrons (panel Constant
Electrode Potential), all of the last attempt; no `TEVEC` (one block per potential attempt). Dialog labels: Constant electrode potential, Potential
vs SHE, Absolute potential of SHE, Solvent. Not yet offered: DFT+U, GW/BSE, frequencies, orbitals. Help:
`gpaw.md`.
