# The Organizer's right-click menus

The menu bar, the toolbar and the Preferences window are described in
[The Organizer's menu bar](organizer-menubar.md).

## What the menus hold

Right-click an item in the tree, or rows of the project table. The menu
depends on what is selected, and the tree and the table give the same menu for
the same calculation. A calculation's menu has at most ten entries; the
rest are inside submenus, one level deep.

- **Move or Copy** holds **Cut**, **Copy**, **Paste**, **Move to...** and
  **Copy to...**. Cut, Copy and Paste work as in the **Edit** menu; **Paste**
  is grey when nothing has been cut or copied, and for a system folder
  **Cut** is grey. **Move to...** and **Copy to...** open a list of folders and
  put the selection in the one you choose, as Cut or Copy followed by Paste
  would. The folder the item is in is selected to begin with, and **OK** stays
  grey for a folder that cannot take it, with the reason below the list. The
  list shows every tree the Organizer shows, so it can also move work to a
  server.
- **Rename** and **Delete** work as in the **Edit** menu, and come last, away
  from **Duplicate** and **Launch...**. For a system folder both are grey.
  With several items selected there is no **Rename**.

## A project or folder

**New...** offers what can be made in the nearest project or folder, as
**File > New**, and below a separator **Import Calculation from Output
File...**. It is grey where nothing can be made. After it come **Import as
Calculation...** (for a run folder or output the importer recognises),
**Compare Energies...**, **Site Screening Results** where it applies,
**Paste**, **Move or Copy**, **Rename** and **Delete**. A server root that
you added also has **Connect** or **Disconnect** and **Remove from list** at
the top.

## Viewing a file

Double-click a file in the folder table or tree, or right-click it and choose
**View**, to open a read-only text window. This works in Local data, SSH
folders and ECCE servers. Large files open at the end (the last 64 KiB);
**Load more** adds the preceding 64 KiB and stops Follow. **Find next** searches
the loaded text and wraps to its start; load more to search earlier output.
**Follow** refreshes the last 64 KiB every three seconds, including after a
file is truncated or replaced. **Open in editor** downloads a separate text
copy and opens the system application for text files; edits to that copy do
not update the original. Files with a NUL byte in the first 8 KiB show their
size and filename extension instead of contents. The current text range
interface supports files smaller than 2 GiB; larger files can still be opened
as a downloaded editor copy.

## A calculation

- **Duplicate**: a copy with the same structure and settings, reset and ready
  to launch. When the calculation changed the geometry, it asks whether the copy
  gets the **Starting Structure** or the **Last Geometry**.
- **Duplicate with Final Geometry**: a copy that starts from the geometry the
  calculation ended on.
  After a finished transition-state search from a reactant and a product, the
  copy is an ordinary calculation of the transition state: reactant and
  product are not carried over, and the run type is IRC when the frequencies
  are known, otherwise Vibration. NEB and NEB-CI give the highest
  image between the ends; if an end is as high, no barrier was found and no
  copy is made.
- **Duplicate with Final Orbitals**: as **Duplicate with Final Geometry**, and
  the new calculation also starts from the final orbitals. It is grey when the
  code or the stored results cannot give a starting guess; the tooltip says
  why. Supported codes are ORCA, Gaussian 16, NWChem, ECCE-QM, MOPAC, CP2K and
  Quantum ESPRESSO. See
  [Starting from earlier orbitals](calculation-steps.md#starting-from-the-orbitals-of-an-earlier-calculation)
  for basis and atom compatibility.
- **Follow-up Calculations** holds what is made from a finished calculation:
  - **Fukui Calculations (N±1)**, for a calculation that is not periodic: two
    calculations of the same molecule with one electron more and one fewer. It
    is grey, with the reason, until the calculation is finished and has
    orbitals; see [Electron density views](electron-density-views.md).
  - **Refine Ensemble with ECCE-QM...**, for a calculation that holds a stored
    ensemble (conformers or tautomers): single-point energies of every member,
    in a new calculation you set up.
  - **Screen Adsorption Sites (MACE)...**, for a periodic calculation: one MLP
    calculation for each interstitial site or vacancy pair of the host; see
    [MLP (MACE)](mlp.md).
- **Run Control** collects what is done with the job: **Launch...**,
  **Reconnect...**, **Terminate**, then **Reset for Rerun** and **Re-Parse
  Outputs**, then **Shell in Run Directory**. Items
  that do not fit the state of the calculation are grey. Reconnect is
  available when the job was started from this installation and has a job id
  and a run directory. With one calculation selected, **Launch...** opens
  that calculation's editor tab (or switches to it) with the Launch panel
  on the right; with several selected it opens the Launcher.
- **Workflow** holds **Make Workflow...**, which moves the calculation into a
  new workflow as its first step (grey, with the reason, when the calculation
  cannot be moved), and below a separator **Move into** each workflow of the
  same folder. See [Workflows](workflows.md).
- **Open the Original**, for a copy made from a run folder, selects the stored
  calculation it was made from.
- **Site Screening Results**, in the folder of a site screen.
- **Move or Copy**, **Rename** and **Delete**, as above.

New calculations of the folder, and **Import as Calculation...**, are on the
menu of the folder (and **File > New**), not of a calculation. To make the
same setup in another code, duplicate the calculation and change the code in
the Calculation Editor's code bar, or select several calculations (below).

The Builder, the Electronic Structure Editor (**Tools > Electronic Structure
Editor...**, Ctrl+E), its basis panel and the Viewer are opened from the
toolbar and the **Tools** menu; while a tool starts the Organizer shows a busy
cursor and "Opening the Viewer for ..." in its status line, a small
"Starting ..." window if that takes more than a moment, and a second click on the
same tool for the same calculation does not start a second copy; the status
line then says that the tool is already opening. On a busy computer it may say
"is still starting"; only a tool that has ended, or gives no sign for half a
minute, is reported as not started. A finished calculation without
a stored structure opens an empty Viewer, and its message line says so; open it
again once the results are stored and it shows them.

## A task of an MD study

**Duplicate** makes a copy of the task that keeps its place in the study.
**Run Control** holds **Launch...**, **Reconnect...**, **Terminate
Calculation...** (grey when the task is not running), **Re-Parse Outputs** and,
in the states where it applies, **Shell in Calculation Run Directory...**.
Then **Move or Copy**, **Rename** and **Delete**.

## A file

**View**, **Import as Calculation...** for recognised output, **Download
File...**, **Move or Copy**, **Rename** and **Delete**.

## Several calculations, or a folder

A right-click on one calculation in the project table opens the same menu as
in the tree.

With two or more calculations selected in the project table, the menu begins
with **Compare Energies...**, which lists their energies relative to each
other (see [Compare Energies](compare-energies.md)), and **New Calculations in
Another Code...**: one new calculation in another code from each selected
calculation, with a setup you make once; see [New Series](new-series.md). Also
**Tools > New Calculations in Another Code...**. A folder selected in the tree
has **Compare Energies...** too.

With two or more calculations selected, **Run Control** holds **Launch
Selected...**, **Reconnect Selected...**, **Terminate Selected...** and
**Re-Parse Outputs**. **Workflow** holds **Make Workflow from Selected...**,
which moves them into a new workflow, with links between them, and **Move
Selected into** each workflow of the folder. Then **Move or Copy** and
**Delete**. When files or folders are selected with the calculations, only
**Move or Copy** and **Delete** (and **Import as Calculation...** when all are
importable) are offered.

In the folder of a site screen, which holds a calculation named `host`,
**Site Screening Results** lists E - E(host) of the finished site
calculations, as an ensemble to show in the Builder. **Tools > Energy
Calculator...** is a different window, for the energy of sums of calculations
such as a reaction; see [Energy Calculator](energy-calculator.md).

## The project table

The table shows the type and application of each calculation in one column
(**Type**), its name, state, progress, **Total energy**, dates, formula,
theory, run type and machine. **Total energy** is the final energy of a
finished calculation in Eh, as the Progress box shows it; it is empty
when the calculation has none, and for a MOPAC calculation, whose result is a
heat of formation. In a folder on a data server the table appears first and
the energies follow, those in view before the others.

Some functions are only on the command line; see
[Scripting and AI assistants](scripting-and-ai.md).

## Run folders as copies

A job launched to another machine makes its run folder there a copy of the
calculation, with its settings, input, and, once the job is stored, its
results. Add the cluster folder as an SSH folder to open these copies from
any ECCE. The tree shows a copy as **name (copy of original on host)**.
Right-click it for **Open the Original**, which selects the stored
calculation when its Local data or server is a tree in this Organizer.

The original stays the reference. A later annotation, rerun or correction
does not reach the copy, and deleting the run folder loses nothing stored.

## Servers on the toolbar

The **Servers** button lists your remembered SSH folders and ECCE servers.
A tick means connected. Tick an entry to connect; clear its tick to disconnect.
**Add Server...** remembers another location. **Manage Servers...** opens
**Preferences > Data**, where you can edit the list.

Right-click a remembered server's tree root for **Connect** or **Disconnect**
and **Remove from list**. Disconnect closes the Organizer's logins and folds
its tree. Jobs launched from there keep their monitors. Remove forgets the
entry without deleting its data. The configured central server belongs to
the session and is not offered in this menu.

In **Add Server** and **Edit Server**, **Connect at start** chooses whether
to connect automatically when the Organizer starts. New entries start with
this option off; existing entries default to on. With it off, choose the
server in the Servers menu or use **Connect** on its tree root.

### Opening a folder on a slow SSH link

Clicking a folder in an SSH tree lists it in the background, so the Organizer
keeps answering. The folder's name reads "(loading...)" until the listing
arrives, and the folder does not expand before then; an expand you ask for
meanwhile happens when the listing is in. If the listing takes longer than
about a second, a strip with a moving bar and a **Cancel** button appears above
the status line at the bottom of the window. **Cancel** drops the listing and
leaves the folder as it was. Clicking another folder does the same. The
Organizer uses only a login that is already open; if there is none, choose
**Connect** on the tree root.
