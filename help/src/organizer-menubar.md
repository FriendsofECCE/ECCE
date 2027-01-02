# The Organizer's menu bar, toolbar and Preferences

This page lists, menu by menu, what the Organizer's menu bar and toolbar
offer, and the tabs of the Preferences window. The right-click menus of the
tree and the project table are on
[The Organizer's right-click menus](organizer-menus.md).

Several menus are rebuilt each time the selection changes, so what they offer,
and which items are grey, depends on what is selected and, for a calculation,
on its run state.

## File

- **New**: what can be made in the nearest project or folder at or above the
  selection, or in the home folder when nothing is selected: a project, a
  calculation for each registered code, an MD study, a workflow.
- **Upload File...**: copies a file from this computer into the selected
  calculation. Offered when a calculation is selected.
- **Download File...**: saves the selected file to this computer. Offered
  when a file is selected.
- **New Structure...** (Ctrl+N): opens an empty Builder.
- **Import Calculation from Output File...**: makes a calculation from the
  output of a run made outside ECCE; see
  [Importing a calculation](importing-a-calculation.md).
- **Import GROMACS Run...**: makes a GROMACS study from the run directory of
  a GROMACS simulation made outside ECCE.
- **Import Files into Study...**: with a GROMACS study selected, makes one of
  its tasks (Minimisation, Equilibrate or Dynamics) from your own `.mdp`,
  `.gro` and `.top` files instead of Prepare.
- **Open Example Calculations**: shows the example calculations that come
  with ECCE; see [Example calculations](example-calculations.md).
  A newer version of ECCE replaces an example only if you have not changed or
  run it. One that is yours is kept, and the message names it; to get the new
  example as well, rename yours and open the set again.
  A copy of an example the new version no longer ships is removed only when
  you have not run or changed it.
- **Export > Supporting Information...**: writes the selected calculations
  as one multi-structure XYZ file, with an optional CSV or LaTeX table; see
  [Export for Supporting Information](si-export.md).
- **Quit** (Ctrl+Q): closes the Organizer and ends the session, asking first
  when **Ask for confirmation on exit** is set in Preferences.

## Edit

The first three commands are the same as at the top of the right-click menu of a
calculation.

- **Duplicate**: a copy of the selected calculation with the same structure and
  settings, ready to launch. When the calculation changed the geometry, it asks
  whether the copy gets the **Starting Structure** or the **Last Geometry**.
- **Duplicate with Final Geometry**: a copy that starts from the geometry the
  calculation ended on.
  After a finished transition-state search from a reactant and a product, the
  copy is an ordinary calculation of the transition state: reactant and
  product are not carried over, and the run type is IRC when the frequencies
  are known, otherwise Vibration. NEB and NEB-CI give the highest
  image between the ends; if an end is as high, no barrier was found and no
  copy is made.
- **Duplicate with Final Orbitals**: as the previous item, and the copy also
  starts from the final orbitals.
- **Cut** (Ctrl+X), **Copy** (Ctrl+C), **Paste** (Ctrl+V): move or copy the
  selection into the selected project or folder.
- **Rename**: renames the selected item; one item only.
- **Delete** (Del): deletes the selection, asking first when **Confirm
  Deletes** is on. In the tree, Backspace does the same.
- **Annotation...**: edits the annotation, a free-text note, of the selected
  item.
- **Find...** (Ctrl+F): lists the items below the folder in **From** whose
  name, or the path to them from that folder, contains the text typed
  (upper and lower case differ). **Open** selects the chosen result in the
  tree.
- **Change Access Control...**: sets who may read or change a project on a
  data server. It is grey for a local folder, which has one user, and with
  more than one item selected.
- **Preferences...**: opens the Preferences window (below).

## Options

The check items are kept between sessions; (on) marks those on by default.

- **Show Toolbar** (on), **Show Run State Legend** (on): show or hide them.
- **Show Lines in Tree View** (on): draws the lines that join the items of
  the tree.
- **Show Run States in Tree** (on): shows the run-state icon of each
  calculation in the tree.
- **Show ECCE Internal Files**: shows the files ECCE keeps inside a
  calculation for its own use.
- **Set Home as Root**: makes your home folder the top of the tree.
- **Ask for File Name at Creation** (on): asks for a name when an item is
  made; when off, the item is named after its type.
- **Open New Calculations in the Editor**: opens a new calculation in its
  editor as soon as it is made (the MD editor for an MD task).
- **Confirm Deletes** (on): asks before **Delete** removes anything.
- **Confirm Resets** (on): asks before an editor resets a calculation to
  rerun, which removes the output of the previous run.
- **Sort Tree by**: **Type**, **Name** or **Date**, each also reversed.
- **Project View**: the columns of the project table: **Basic Properties**,
  **Setup Properties**, **Launch Properties** or **All Properties**.

## Go

- **Home** (Alt+Home): selects your home folder on the current server.
- **Up** (Alt+Up): selects the folder above the selection.
- **Back** (Alt+Left), **Forward** (Alt+Right): move through the places
  selected before.
- Below a separator, the last 15 places selected, newest first; choosing
  one selects it.

## Bookmarks

- **Add to Bookmarks** (Ctrl+D): bookmarks the selected item.
- **Manage Bookmarks...**: opens the Bookmark Editor, where a bookmark's
  name and URL are edited, and **Add**, **Delete**, **Move Up** and **Move
  Down** change the list.
- Below a separator, one item per bookmark; choosing one selects that item
  in the tree.

## Run Mgmt

The menu acts on the selected calculation, and its items depend on the run
state; see [Run states](run-states.md). With several calculations selected
it holds only **Launch Selected...**, **Reconnect Selected...**, **Terminate
Selected...** and **Re-Parse Outputs**.

- **Tail -f on Output File...** (Alt+L): a terminal that follows the output
  file as the job writes it.
- **Shell in Calculation Run Directory...** (Alt+S): a terminal in the run
  directory on the compute machine.
- **Terminate Calculation...**: stops the job on the compute machine.
- **Check Job Monitoring**: says whether the job monitor of the calculation
  is still running.
- **Check Job on Machine**: asks the compute machine whether the process or
  queue job is still there and when the output was last written. It only
  reports; it does not change the state.
- **Reconnect Job Monitoring**: starts a new job monitor for a job started
  earlier; grey, with the reason as its help text, when the job cannot be
  reconnected.
- **Force State to Failed**: sets the state of a submitted, running or
  waiting job to failed, without touching the job itself.
- **Reset for Rerun** (Alt+R): resets a finished calculation so that it can
  be launched again; the outputs of the previous run are removed. Imported
  calculations are skipped, since the reset would delete the only copy of
  their results; use **Edit > Duplicate** for them.
- **Reset for Restart**: sets the state back to ready; the outputs stay.
- **Reset State**: changes the state alone, to completed, incomplete,
  imported or killed.
- **Mark as Reviewed**, **Mark as Unreviewed**: set or remove the reviewed
  mark and its date.
- **Cleanup Run Directory Files**: removes the files of the calculation from
  its run directory on the compute machine.
- **View Run Log...**: the log ECCE kept of the launch and the monitoring of
  the job.
- **View Input file...** (Alt+I), **View Output File...** (Alt+O): open the
  file in the editor set in Preferences.
- **Launch Selected...**: see [Launch Selected](launch-selected.md).
- **Reconnect Selected...**: see [Reconnect Selected](reconnect-selected.md).
- **Terminate Selected...**: stops the jobs of the selected calculations.
- **Re-Parse Outputs**: see [Re-Parse Outputs](reparse-outputs.md).

## Tools

The upper part is the same whatever is selected. The lower part lists the
tools of the selected item under the heading **For** *name*. With two
calculations selected only the upper part is shown; with more than two the
menu is grey.

- **Register Machines...**: defines a compute machine; see
  [Registering machines](register-machines.md).
- **Machine Browser...**: shows the registered machines.
- **Allocations...**: see [Allocations](allocations.md).
- **Periodic Table...** (Ctrl+P): a tab of the main window, or a window of
  its own with the Windowed layout.
- **Energy Calculator...**: see [Energy Calculator](energy-calculator.md).
- **New Calculations in Another Code...**: one new calculation in another
  code from each selected calculation, with a setup you make once; see
  [New Series](new-series.md).
- **Batch Add from SMILES...**: see
  [Batch Add from SMILES](batch-from-smiles.md).
- **QSAR...**: see [QSAR](qsar.md).
- **Seed Editor...**: makes a seed for a course. Tick what the course shows
  under **Codes**, **Results** and **Tools**, give it a name and a
  description, and read the **Preview** of what is shown and hidden. Single
  items go in the box below, one a line: `add menu Isotope Pattern` shows an
  item whose group is hidden, `remove panel Bond Orders` hides one whose
  group is shown. **Save** writes the seed to `~/.ECCE/seeds/` and shows its
  id (beginning with Z); **Open a Seed...** shows what any seed does. See
  [Seed](#seed) under Preferences.
- **Builder**: shown when the selection has no tools of its own; opens an
  empty Builder.
- **Electronic Structure Editor...** (Ctrl+E): the Calculation Editor of the
  selected calculation.
- **Builder...** (Ctrl+B): the structure of the selected calculation in the
  Builder.
- The calculation's **Basis Set** button opens its Calculation Editor at
  the basis panel (see the Set-up tab below).
- **Launcher...** (Ctrl+L): from the ready state on.
- **Viewer...** (Ctrl+R): the results of the selected calculation.
- For an MD task, the editor of its kind (Prepare, Optimize, Energy or
  Dynamics), named after the code of the task.

## Help

- **ECCE Help** (Ctrl+H): these pages, in the browser set in Preferences.
- **Running Codes on This Computer**: the help page for your system, such
  as [Running codes on Linux](running-codes-on-linux.md).
- **Report a Problem...**: collects diagnostics into a zip archive in your
  home folder; ECCE sends nothing itself. See
  [Reporting a problem](installation.md#reporting-a-problem).
- **How to Cite ECCE...**: see [Citing ECCE](citing-ecce.md).
- **About ECCE...**: the version of ECCE and, for a development build, its
  commit.

## Developer

Shown only when the environment variable `ECCE_DEVELOPER` is set.

- **Generate Theory/RunType Test Suite**: makes a project *name*_TestSuite
  beside the selected calculation, with one calculation for each combination
  of theory and run type of its code.
- **View Properties...**: the stored properties of the selected item.
- **Manage Data Servers...**: opens the list of data servers; the tree is
  rebuilt when it is closed.

## Toolbar

From left to right, named by the tooltip of each button:

- **Go to user home on current server**, **Go up**, **Go back**, **Go
  forward**: as in the **Go** menu.
- **Cut**, **Copy**, **Paste**, **Rename**, **Delete**: as in the **Edit**
  menu.
- **Search File...**: as **Edit > Find...**.
- **Refresh**: reads the selected part of the tree again.
- **Upload File...**, **Download File...**: as in the **File** menu.
- **View Properties...**: as **Developer > View Properties...**, and here
  also without `ECCE_DEVELOPER`.
- **Servers**: your remembered SSH folders and ECCE servers; see
  [Servers on the toolbar](organizer-menus.md#servers-on-the-toolbar).

## Preferences

**Edit > Preferences...** opens the Preferences window. Each change is saved
as it is made; **Close** hides the window and **Reset All** returns every
setting to its default. The settings apply to all ECCE programs.

### General

- **Font Size**: Small, Medium, Large or Extra Large.
- **Use the system font size**: the desktop's font size instead of ECCE's
  10 pt; applies when the programs are next started.
- **Date Format**, **Time Format**: how dates and times are written.
- **Units**: the units in which energies, lengths and angles are shown:
  AU (hartree, bohr, radian), CGS (kcal/mol, Å, degree) or SI (kJ/mol, nm,
  radian). Unit labels next to input fields follow the same symbols.
- **Beep on errors**, **Beep on warnings**.
- **Focus follows mouse over input fields**: a field takes the keyboard when
  the pointer is over it.
- **Ask for confirmation on exit**: asks before the session ends.
- **Close remote shells on exit**: closes the terminals opened on compute
  machines when the session ends.
- **Save data and compute server passwords between sessions**.
- **Check for new releases**: at most once a day asks GitHub which releases
  exist, sending only ECCE's version; nothing is downloaded or installed.
- **Also tell me about previews (alpha and beta releases)**.
- **Quick transparency**: draws transparent orbitals and isosurfaces faster,
  and less accurately where lobes overlap.
- **Show the MO diagram for ECCE-QM calculations**: for the other codes it
  is always offered.

#### Seed

A seed is a short id from a teacher, such as `0001-2`, that shows only what a
course uses: the other codes leave File > New, and the other menu items and
Properties panels are hidden. Nothing is blocked: a calculation of a hidden
code still opens, and scripts work as before.

- **Seed:** type the id; letters may be lower case, and O, I and L are read
  as 0, 1 and 1. The seed's name appears as soon as the id is complete. A
  mistyped id (one wrong character or two swapped) is refused with a
  message, and the seed in use stays.
- **Show everything**: clears the seed.
- Open windows follow at once; a calculation's Builder or Viewer that is
  already open shows the change when it is opened again.
- A configuration file (Load Configuration) can carry a seed.
- Seeds shipped with ECCE: `0001-2` Lab 1: Diatomic molecules (ECCE-QM on
  this computer: orbitals, MO diagram, charges and vibrations).
- A teacher's own seeds begin with Z: made with Tools > Seed Editor, they
  are files in `~/.ECCE/seeds/` that can be copied to the students'
  computers (or to a folder named in `ECCE_SEED_PATH`).

### Colours

- **Colour scheme**: Jmol or ECCE (classic), the element colours of the 3-D
  view, the periodic table and thumbnails.
- **Style**: Flat or Shaded run-state icons in the tree and legend.

### External programs

Each row offers presets and **Other**, which takes a command with its
arguments. `ECCE_EDITOR`, `ECCE_TERMINAL`, `ECCE_BROWSER` and `ECCE_POVRAY`,
when set, win over these settings, and the tab says so.

- **Editor**: for input and output files. **Default** uses `VISUAL` or
  `EDITOR` when set, otherwise `vi` (`open -t` on macOS).
- **Terminal**: for terminal editors and for the shells the programs open.
  **Default** is `xterm` on Linux and Terminal on macOS.
- **Web browser**: for Help. **Automatic** uses `xdg-open`,
  `x-www-browser` or `sensible-browser`, whichever is found first.
- **POV-Ray**: renders the `.pov` files the Builder saves (see
  [Importing a structure](importing-a-structure.md)). **Automatic** uses
  `povray` on PATH; on macOS also the Homebrew and MacPorts folders. On Windows
  choose **Other** and give the full path of a command-line POV-Ray.
- **Save Configuration...** writes your data servers and machines to one file,
  for example for the students of a course: the machines as in Register
  Machines, with queues, codes, modules, set-up commands and job submission
  settings. Your user names on the machines, project numbers and passwords are
  not in it; the run directory is written with the words USER and PROJECT in
  their place. Your user name on the data servers is saved only if you tick it.
  ECCE lists what it left out, also a machine that is this computer or whose
  name has a blank, or a data server whose address does not start with
  `https://`. ECCE can't recognise every password in a command: read the
  file before you give it to others.
- **Load Configuration...** says how many data servers and machines the file
  has, and asks:
    - **Merge** adds what is in the file to your settings; the rest of your
      settings stay.
    - **Replace** does the same, and also removes your other ECCE data servers
      and your settings of these machines that the file does not have.

  A machine that can't be used, such as this computer, is left out and named;
  the others are loaded. If something in the file is wrong, nothing is changed.
  SSH folders and your other machines stay in both cases. ECCE then asks for
  your **user name**, **project (account)** and **run directory** on each
  machine; the run directory is filled in as you type. Machines on the same
  host can share one set of answers. **Later**, or an empty box, is fine: fill
  it in under **Tools > Register Machines...** before you launch a job. The
  Launcher says what is missing. New data servers are not connected at once.
  The [server administration tool](server-administration.md) reads and writes
  the same files.

### Data

- **Folder**: where the calculations on this computer are kept. **Change...**
  picks another folder; **Open** shows it in the file manager.
- **Servers**: the remembered servers. **Add Server...** and **Edit...** open
  the server dialog, whose **Connect at start** chooses whether the Organizer
  connects when it starts; **Remove** takes a server out of the list without
  deleting anything on it.
- For an ECCE server, **Username** remembers the account (letters and numbers)
  and **Certificate** selects a public PEM certificate for that HTTPS origin.
  Connecting still asks for the password; without a pin ECCE uses system trust
  and checks the host name.
- **Discard the programs' own binary files once results.h5 is written**:
  for jobs that finish afterwards, and for Gaussian 16 checkpoint files only;
  see [The results file](results-file-format.md).

### Codes

Codes you have not ticked are hidden when you make a new calculation. Until
you choose, only ECCE's own programs are ticked (ECCE-QM, ECCE-SE, ECCE-MD,
ECCE-PW and the machine-learned potentials). The code packs that come with
ECCE (MOPAC, LAMMPS, ORCA and others) and AutoDock Vina stay hidden until you
tick them. Psi4, OpenMolcas and GPAW are code packs to download: `ecce-pack
install Psi4` fetches one from the release page. A code pack you install
yourself with `ecce-pack install`, or one
the administrator installs for every account, is ticked by the install: it
is offered in **File > New** the next time ECCE starts. Removing that pack
takes the tick away again; a pack you untick stays unticked. Each list that
hides some ends
with the entry **To activate more codes, go to Edit > Preferences...**
(the Calculation Editor's code bar ends with **+9 hidden**), which opens this
tab with the hidden codes at the top; tick a code and it is offered at once,
with no restart.

If you used ECCE 9.4 to 9.7 and never chose, the first start of this
version ticks every code that version offered you, so an upgrade takes
nothing away; it does this once, and a code you untick afterwards stays
unticked.

The tick decides only what is offered for a **new** calculation: **File >
New**, the right-click **New** menu, **Tools > New Calculations in Another
Code...**, the workflow view's new-step buttons and the Calculation Editor's
code bar. A calculation of a hidden code still opens, reruns and is analysed
as before. **Register Machines** also leaves hidden codes out of its list;
its **Show hidden codes** box lists them all, and saving a machine with a
program for a hidden code ticks that code here.

A new installation offers ECCE's own programs and the code packs installed
by hand (a site may set another default in `siteconfig/Codes`). **Show all** ticks every
code; **Only registered** ticks ECCE-QM and the codes registered on a
machine. This tab lists every supported code, hidden or not, grouped by
type under a heading each and alphabetical within a group:

- **Molecular quantum chemistry**: ECCE-QM (built in; nothing to install),
  Gaussian 16, NWChem, ORCA; Psi4 and OpenMolcas once installed.
- **Semi-empirical and tight binding**: ECCE-SE, MOPAC, xTB.
- **Periodic (solids and surfaces)**: CP2K, ECCE-PW, Quantum ESPRESSO; GPAW
  once installed.
- **Molecular dynamics**: ECCE-MD, GROMACS, LAMMPS.
- **Machine-learned potentials**: MLP (MACE).
- **Conformer search**: CREST.
- **Docking**: AutoDock Vina.
- **Older versions**: retired codes such as Gaussian-09, for calculations
  stored earlier.

A code pack can bring a group of its own, listed after these; a code that
names no group is under **Other**, last. Each row says what the code does,
and experimental codes say so after their name.

### Windows and tabs

Whether the tools open as tabs of the Organizer's window or each in a
window of its own. This needs the tools to run in one program
(the default); with `ECCE_ONE_PROCESS=0` in the environment every tool opens
in its own window and the tab says so.

A tab is named after its calculation and the tool, for example
**H2_cation – Viewer**. Hold the pointer over the tab to see the whole path.
If calculations of the same name in two folders are open, the folder follows
the name: **H2_cation (monday) – Viewer**. A long name is shortened in the
middle.

Opening the Builder, Viewer, Calculation Editor or Launcher again for a
calculation that already has that tool open switches to its tab; Viewers
of different calculations open side by side. A calculation that has run
can no longer be edited, so its Builder button opens its Viewer: both
buttons lead to the same Viewer tab. A tab shows the tool's name;
rest the pointer on it to see the calculation's full path and the tool,
for example `(HOME)/Solids/urea_r2 – Viewer`. Closing a tool's tab
closes only that tool. While a tool starts or a job is submitted, clicks
and keys are ignored and the cursor shows the wait; the controls are not
greyed out.

- **Layout**: **Normal** (the default), tools as tabs, and the Calculation Editor's tab
  is a Set-up tab: the editor on the left, a detail area on the right.
  **Theory Details...** and **Runtype Details...** fill that area instead of
  opening a window (the button whose details are shown is in bold); the
  area scrolls when they do not fit. With no detail chosen it shows the
  input file: after an unsaved change it shows the file the current
  settings would give, half a second after the last change, with a note
  that Save writes it (a change of structure or basis set shows once
  saved). If the window is narrower than about 1100 pixels, opening the
  Set-up tab widens it, within the screen. The ◀ button at the top of the area folds the
  area's content away to the left and ▶ opens it again; the editor keeps
  its width either way, and Launch or another set-up view opens the area
  too. The divider between them can be
  dragged. The **Basis Set** button shows the basis panel in the same area:
  the basis-set library as a list you narrow by typing in the filter box,
  the chosen set's elements (the ones of your chemical system it does not
  cover are marked, and **Use for all atoms** is then off), **Use for all
  atoms** to assign the set to the whole system and save it, and the current
  assignment, one line per element when the elements differ. To give
  different elements different sets, check the elements in the Elements
  list (all are checked at first) and use **Assign to checked elements**;
  a set that lacks one of them cannot be assigned. The library list also
  holds the ECPs and the charge and exchange fitting sets: pick one and the
  button becomes **Add ECP to checked elements** or **Add fitting set to
  checked elements**, which adds it to the elements it covers (a fitting
  set needs an orbital set on the element first). When you assign an orbital
  set that was built around an ECP, the panel offers the matching ECP and
  the elements that need it, with an **Add** button; it is never added
  unasked. Every element needs a set, so one that has none yet takes the
  set chosen for **Use for all atoms** (else the set you assign), if it
  covers it; check it and assign another to change it. The ECP list offers
  an ECP on the elements that have a core in it (Def2-ECP starts at Rb, so
  it is not offered on O or H). Charge and exchange fitting sets are
  listed only when the code and theory use them (ORCA with an RI
  approximation, DFT in NWChem); otherwise a line under the list says why
  they are hidden. The library also lists augmenting sets (polarization,
  diffuse, Rydberg), added to an element that has an orbital set. To
  assign to single atoms, type their names (H1,H2) in the **Atoms** box:
  the buttons then act on those atoms and the element's set stays for the
  others of that element. **Functions** adds tight or diffuse functions
  to a numbered shell of the first checked element's orbital set. Picking an ECP shows
  the elements it has a core for and the ones that stay all-electron. The
  **Edit contractions...** opens the contraction editor: for each element,
  the contracted functions of its sets, each with an **Uncontract** and a
  **Delete** box (a function whose primitives are not contracted cannot be
  uncontracted), and a summary per angular momentum of the number of
  primitives and contracted functions, and of the tight and diffuse
  functions added. A change is saved to the calculation at once and shows in
  the input file. **Show exponents and coefficients** lists the exponents
  and coefficients of the current assignment as the chosen code's input
  gives them; it follows the assignment while it is open. **Plot functions...**
  draws the radial functions of one element in the picked set, against the
  distance from the nucleus: thick lines for the functions the calculation
  uses, faint lines for the single Gaussians they are made of. **Compare with**
  puts a second set beside it or in the same plot, and the text below says what
  the larger set adds, such as polarisation or diffuse functions. It needs no
  finished calculation, and any element can be typed. **About this set** (folded) gives
  the library's description and literature reference of the picked set.
  **Remove ECP**, **Remove fitting sets** and **Remove augmenting sets** take
  what was added off the checked elements or the named atoms, and **Clear all**
  removes the whole basis; each is saved at once, like an assignment. Codes whose details exist only in the older form (NWChem,
  Quantum ESPRESSO, CP2K, GROMACS and others) still open those
  details in a window, and the area says so. **Small**: one
  tool per tab, each the full width of the window, for small screens and X
  forwarding. **Windowed**: every tool in a window of its own, as
  in earlier versions, for large or several monitors. **Custom** is shown
  once the table below has been changed.
- **Window menu**: with tools as tabs, every tab's menu bar has a **Window**
  menu (before **Help**). **Next Tab** (Ctrl+Tab or Ctrl+Page Down) and
  **Previous Tab** (Ctrl+Shift+Tab or Ctrl+Page Up) go through the tabs and
  wrap around from the last to the first; on macOS the keys are Cmd+Shift+]
  and Cmd+Shift+[, or Control+Tab and Control+Shift+Tab. Below them the menu lists the open
  tabs in strip order as the tool and the calculation's path, for example
  **Viewer – (HOME)/Solids/urea_r2** (a very long path is shortened in the
  middle, so the calculation's name always shows); the active tab is ticked
  and choosing one switches to it.
  The window's title names the tab you are on. **Quit**, **Preferences** and
  **About** are the Organizer's whichever tab is active, so Quit from a
  Builder tab asks "Quit ECCE" for the whole session.
- **Customize...**: one row per tool (Builder / Viewer, Calculation Editor,
  Basis Set Tool, MD editors, MD Prepare, Launcher, Periodic Table), each
  **Tab** or **Window**,
  filled from the chosen layout. Changing a row and pressing **OK** makes
  the layout Custom.
- Below the dropdown: which tools are tabs and which are windows.
  **Launch...** shows the Launcher in the same area, with the machine, the
  number of processors, the queue or priority the machine needs, and the
  run directory (**Advanced** is folded). A warning before the launch, such
  as a large calculation or a missing MPI program, appears in the panel and
  the button becomes **Launch anyway**; nothing blocks the launch. Close it
  from the Launcher's own menu or by choosing Theory, Runtype or Basis Set
  Details again. Once the job is submitted, the editor's **Launch...** is
  off, the Launch panel is not offered again, and the fields stay as they were
  (greyed). Under the buttons a **Results** box appears. It has the Viewer
  icon at the left, which opens the calculation's Viewer (the job's progress
  and, when it ends, its results). At the right it has **Terminate...** while
  the job is submitted or running, and, once it has ended, **Duplicate**
  (with Duplicate with Final Geometry and Duplicate with Final Orbitals, as in
  the Organizer) and **Reset for Rerun...**, which asks before it removes the
  outputs. The area on the right has an **Input file | Output file** switch
  in place of its title. After a launch it opens on **Output file**, at the
  end, and follows a running job. **Open in editor** shows the file that is
  on display in your text editor. The tab of the editor and the tab of the
  calculation's Viewer show the calculation's run-state icon in place of the
  coloured dot; the Organizer, a Builder without a calculation and the other
  tools keep their dots.

A change applies to tools opened afterwards. The tab strip is made when the
Organizer starts: after changing from Windowed to a layout with tabs, start
ECCE again. Right-click on a tool's tab: **Open in Window** moves it into a
window this time; **Always open in a window** does that and sets its row
to Window (the layout becomes Custom). **Window > Move to Tabs** in the
tool's window puts it back into a tab.

### Advanced

Switches for testing and troubleshooting; see
[Installation](installation.md). A variable already set in the environment
wins, and the tab says so.

- **OpenGL drawing**: Automatic, Software-safe or Hardware.
- **Native (C++) Details dialogs**: the theory Details dialogs from the C++
  code instead of the Python one.
- **Per-pixel lighting off**: for when the 3-D picture is wrong or blank.
- **No progress records for older calculations**: the Organizer does not
  work out a progress record for a calculation that has none.
- **3-D view diagnostics**, **Window and panel diagnostics**: write details
  to the error output.
- **MO-diagram symmetry log**, **Data-server login log**: append details to
  the file given.
- **Remembered ssh logins**: the hosts whose SSH passwords are kept;
  **Forget** removes one. Shown where a password store is available.

#### MOPAC native Details dialogs

MOPAC's **Theory Details...** and **Runtype Details...** also have native
C++ versions, shown in the Set-up tab's detail area in **Normal** layout.
They offer the same settings and defaults as the Python versions, including
COSMO solvent and custom dielectric constant, SCF and thread settings,
geometry steps and gradient norm (kcal/mol/Å), and thermochemistry.
Energy and Gradient have no run type settings. To use the Python versions instead, set
`ECCE_PYTHON_DIALOGS=1`. They need wxPython (Debian: `python3-wxgtk4.0`);
without it, and always on Windows and macOS, the C++ versions open.

#### CREST and MLP (MACE) native Runtype Details

CREST and MLP (MACE) **Runtype Details...** have native C++ versions in
the Set-up tab's detail area in **Normal** layout. `ECCE_PYTHON_DIALOGS=1` selects the Python versions instead. Both keep the Python
settings, defaults and units: CREST's conformer search, solvation shell,
protonation sites and tautomers; MLP's geometry optimization, vibrations
and molecular dynamics. MLP Energy has no run type settings.
Their **Theory Details...** continue to use Python.

### Gateway window

Present only when the Gateway window is in use (`ECCE_GATEWAY_WINDOW=1`).

- **Show system busy icon** (on): the ECCE icon of the Gateway window moves
  while work is going on.
- **Always on top**: the window manager may override it.
- **Left click invokes new tool**: swaps what a click on a tool button does,
  between bringing up the open copy of the tool and starting a new one.
- **Horizontal Orientation** or **Vertical Orientation**: the tool buttons
  in a row or in a column.
