# Importing a structure

You can use ECCE without a compute machine and without any computational
chemistry code installed. This page shows how to open a structure you
already have, or take one from the Structure Library, in the Builder,
which you also use in [Your first calculation](first-calculation.md). To
look at the results of a calculation that was run elsewhere, see
[Importing a calculation](importing-a-calculation.md).

You need ECCE started with `ecce` (see [Installation](installation.md)).

## Open a structure file

The Builder reads structure files in these formats:

| Format | File extensions |
|---|---|
| XYZ | `.xyz` |
| PDB | `.pdb`, `.ent` |
| Biosym/Accelrys CAR | `.car` |
| Crystallographic Information File (CIF) | `.cif` |
| PDBx/mmCIF | `.cif` |
| ECCE MVM (ECCE's own format) | `.mvm` |
| MDL molfile / SDF (V2000) | `.sdf`, `.mol`, `.sd` |
| Tripos MOL2 | `.mol2` |
| AutoDock PDBQT | `.pdbqt` |

SDF, MOL2 and PDBQT are read by ECCE itself, on every platform. A file
with several structures (a multi-record SDF, a MOL2 with several molecules,
a PDBQT with several MODEL records such as Vina's poses) opens its first
structure. A MOL2 or PDBQT atom's partial charge is kept. PDBQT carries no
bonds, so ECCE finds them from the distances. A molfile in the V3000
dialect needs Open Babel (below).

### Other formats, with Open Babel

If [Open Babel](https://openbabel.org) is installed (its `obabel` program is
on the `PATH`, or the environment variable `ECCE_OBABEL` names it), ECCE can
also open the other formats it reads, such as `.cml` and `.smi`, and molfiles in the
V3000 dialect. The file window then has an extra entry,
"Other formats (Open Babel)". ECCE runs `obabel` as a separate program and
reads the first structure it returns; a SMILES string, which has no
coordinates, is given a 3D geometry with hydrogens by Open Babel. Without
Open Babel, those formats are not offered.

### Coarse-grained files

A Martini `.gro` or `.pdb` (bead names such as P5, C1, W, NC3, PO4, residues
POPC and W) opens as beads, with the sizes and colours of the bead types. If an
`.itp` or `.top` of the same name (or `topol.top`) is beside the file, its bead
types and bonds are used, also when they are in files it includes. Without one, the residue and atom names decide, and
the beads have no bonds. A name such as C1 or W is never taken for carbon or
tungsten. The message area says what was decided. A `.gro` or `.pdb` of a
protein or of water opens as before. Saving writes the names back unchanged.

A LAMMPS data file (`.data`, `.lmpdata`, `.lammps`) opens with each atom type as
a bead of its own colour and with the bonds of the file; it cannot be saved
back to that format.

### Start the Builder without a calculation

1. In the Organizer, choose **File > New Structure...** (Ctrl+N).

The Builder opens on an empty structure that belongs to no calculation.
You can also open the Builder on a calculation, as in
[Your first calculation](first-calculation.md).

### Load a file into the Builder

1. In the Builder, choose **File > Add Structure > From This Computer...**.
2. Your desktop's own file window opens, in the folder you last used for
   this (the home folder the first time), with its bookmarks, recent files
   and search. The file-type list offers the formats above; "All Supported
   Types" shows all of them.
3. Select the file and click **Open**.

For a file on a registered machine or a data server, choose **File > Add
Structure from Remote Machine...** instead: ECCE's own file window, with the
machines and data servers in the list at the top-left. **File > Open from
Remote Machine...** is the same for **Open...**.

The structure is added to what is already in the Builder, so start from an
empty structure if you want only the file.

What happens next depends on the format:

- XYZ: ECCE asks for the units of the coordinates (the file does not
  record them): Ångströms, Bohr, picometers or nanometers.
- PDB: if the file has several models or alternate locations, the window
  "ECCE PDB Reader" asks which to use: **Read which model:**, **Alternate
  location:** and **Select chain:** (`All` reads every chain). A file with
  a single model and no alternate locations, such as glycine, loads without
  a question.
- PDB opened directly (from the file manager, or as the Builder's file
  argument): the structure can be edited like any other, with undo. If the
  file holds records ECCE does not write (HEADER, REMARK, CRYST1 and so on),
  **File > Save** asks for a new file name, so the original file is never
  overwritten; the message area says so when the file opens.
- PDBx/mmCIF: loaded like a PDB file, and the window "ECCE PDB Reader" asks
  which model, alternate location and chain to use when the file offers a
  choice. This is the format the
  RCSB's Download button gives you, and the only one for entries too large
  for the legacy PDB format; ECCE tells the two CIFs apart by their contents,
  not by the extension they share. The residues, chains and the
  protein/ligand distinction come across, so a structure downloaded this way
  can be used for docking exactly like the entry's PDB file. ECCE does not
  write mmCIF, so **File > Save** asks for a new file name and the file you
  downloaded is never overwritten.
- CIF: loaded without a question unless the file leaves something open
  (see [Disorder in a CIF](#disorder-in-a-cif)). ECCE builds the whole unit cell (1 x 1 x 1)
  from the atoms and symmetry operations in the file, or from the space-group
  name when the file lists no operations. A position the file has rounded, such
  as 0.3333 or 0.66667, becomes the exact fraction (1/3, 2/3, 1/6 or 5/6), with
  a line in the message area; a value with an uncertainty, such as 0.3336(5),
  stays as it is. A site shared by several species
  keeps the one with the highest occupancy. The Builder's message area warns
  about partially occupied sites, about a structure without hydrogen atoms,
  and when the file has more than one data block (only the first is read). A
  file that cannot be read gives an error message. **File > Save As...** with
  the type CIF, P1 writes the cell and every atom as P1, which reads back as the
  same structure.
- CAR and MVM: loaded without a question. A CAR file such as `benzene.car`
  (12 atoms) loads directly.

The unit cell of a periodic CAR file is not drawn when you open the file.
Choose **Tools > Periodic Builder**; **Show Lattice** is ticked there by
default and draws the cell.

### Keep the shape of a cell

In a tetragonal crystal a and b are equal and all angles are 90°. Choose the
crystal system in **Keep cell:** of the Periodic Builder, and the values that
belong together change together. Those that follow another value are grey.

| Keep cell | You type | The rest follows |
| --- | --- | --- |
| Free (triclinic) | all six | nothing |
| Monoclinic | a, b, c, beta | alpha = gamma = 90° |
| Orthorhombic | a, b, c | all angles 90° |
| Tetragonal | a, c | b = a, all angles 90° |
| Hexagonal | a, c | b = a, alpha = beta = 90°, gamma = 120° |
| Rhombohedral | a, alpha | b = c = a, beta = gamma = alpha |
| Cubic | a | b = c = a, all angles 90° |

The text box below the cell says which system the numbers of a loaded cell
fit, within 0.005 Å and 0.05°. Opening a structure never changes its cell. If
the cell does not fit the system you choose, the Builder shows what would
change and asks first. **Edit > Undo** brings the old cell and its
**Keep cell:** choice back, and **Edit > Redo** the new ones.

**Keep atom positions** decides what the atoms do: ticked, they stay where they
are; unticked, they move with the cell.

With **Free (triclinic)** and a space group in **Sym. Group**, an edit of the
cell follows the crystal system of the space group. **Generate** always does.
The space groups that begin with R can be written in two ways, so they fix
nothing: choose Rhombohedral or Hexagonal yourself.

### The smallest cell of a crystal

**Primitive Cell**, beside **Unit Cell** in the Periodic Builder, turns the cell
shown into the smallest one that repeats to the same crystal. Band structures
need it: in a larger cell the bands are folded on top of each other. It works for
a crystal made with **Generate**, for one from a file, and for a replicated one.

| Crystal | Cell with all right angles | Primitive cell |
| --- | --- | --- |
| Silicon | 8 atoms | 2 atoms, a = b = c, angles 60° |
| Aluminium | 4 atoms | 1 atom, a = b = c, angles 60° |
| Sodium chloride | 8 atoms | 2 atoms, a = b = c, angles 60° |
| Iron (bcc) | 2 atoms | 1 atom, a = b = c, angles 109.47° |

The text box in the panel says how many atoms are left, or that the cell is
already the smallest; then nothing changes. **Edit > Undo** brings the large cell
back.

- Atoms may be up to 0.02 Å from their ideal places. If one atom is further away,
  or is another element or missing, the crystal needs its large cell and keeps it.
- The new cell may be turned in space: a lies along x and b in the xy plane.
- **Sym. Group** becomes `P1`, because the space group's name belongs to the large
  cell. The crystal has the same symmetry as before.
- The energy of the calculation is that of fewer atoms. Compare energies per atom.
- A total magnetic moment or a number of bands typed in the calculation's settings
  belongs to the large cell: enter it again for the small one.
- For an antiferromagnet keep the large cell. ECCE compares elements and places,
  not the directions of the spins.

### Disorder in a CIF

A crystal structure can hold alternatives for the same place: a side chain in
two orientations, or a solvent molecule on two sites. The CIF then lists the
atoms of both, in numbered disorder groups, and reading all of them would give
overlapping atoms. When a file has such groups, the window **ECCE CIF Reader**
asks which group to keep. Groups that belong together form an assembly, and
there is one choice for each assembly. The group with the highest occupancy is
selected from the start. The message area says which group was kept and which
was left out.

To compare the alternatives, import the file once for each group and calculate
the energy of each.

A molecule can also lie across a symmetry element, so that the symmetry
operations put its images on top of each other. If the file marks this with a
negative group number, ECCE keeps one orientation and says so.

### Partly occupied sites in a CIF

Some sites hold two elements, or are occupied only part of the time (a site at
50 %, or 25 % vacancies). By default ECCE keeps the species of the highest
occupancy at every such site and says so. The window **ECCE CIF Reader** also
offers **Partly occupied sites**: an ordered cell in which every site holds one
species. ECCE builds the smallest cell of up to 8 unit cells that fits the
occupancies (for example 2 x 1 x 1 for a site at 50 %) and lists the
arrangements with the lowest energy, first the lowest. Each entry gives the
cell, the energy above the lowest in eV, and how many arrangements have that
energy.

The energy is that of point charges (Ewald sum). ECCE takes the charges from
the CIF's oxidation numbers, or from the type symbol (Na1+, O2-), and shows them
in the message area. If a species has no charge, or two species on one site have
the same, ECCE spreads like species as evenly as it can and gives no unit. The
ranking is a guide for choosing which arrangement to calculate, not a
calculated energy. If there are more than 20000 arrangements, ECCE tries 300
random starting points and lists the best it found. If no cell of up to 8 unit
cells fits, ECCE says so and keeps the highest occupancy. A file that gives only
a space-group name cannot be ordered.

Neutron structures often list deuterium (D). ECCE reads it as hydrogen, since
the calculation codes know it as a hydrogen atom, and says so in the message
area. Isotopes are not kept, so calculated frequencies are those of ordinary
hydrogen.

For XYZ, PDB and CAR files ECCE works out which atoms are bonded from the
coordinates. MVM files carry their own bonds. Every bond is drawn as a single
stick whatever order a file gives it; see [Bonds in the
Builder](bonds-and-clean.md). Two hydrogen atoms get a bond when they are at
most 0.88 Å apart and neither has another neighbour, as in H₂. Li₂ and LiH
get one as single
molecules. Ion pairs such as NaCl, and H₂⁺ with its long bond (1.06 Å),
are drawn without a bond.

To work on a file directly instead of adding it to a structure, choose
**File > Open...** (Ctrl+O) and pick the file the same way. The Builder
opens it as its own structure. The **Open structures** panel at the top
right lists every structure that is open; click an entry to switch to it.
**File > New** starts another empty structure and **File > Close** closes
the current one.

The same window also lists `.cube` and `.trj` files. A Gaussian cube file
opens as a structure, with a **Cube File** panel that shows its grids.
A trajectory (`.trj` or multi-frame `.xyz`) also opens with **File >
Open...**; **Add Structure > From This Computer...** reads only the four
formats in the table.

### Water without hydrogens in a CIF

X-ray structures of hydrates and minerals often list only the oxygen atoms of
the water. When a file has oxygen atoms with no hydrogen and no bond to a
non-metal, the window **ECCE CIF Reader** gives their number and their names in
the file, and asks what they are:

- **Leave as in the file** adds nothing. This is selected from the start.
- **Water** adds two hydrogens to each of them.
- **Hydroxide** adds one hydrogen to each of them.

ECCE does not decide this for you, but it shows the valence that the surrounding
metal atoms give the oxygen, calculated from the bond lengths. The valence is
near 0 to 0.5 for water and near 1 for a hydroxide ion. An oxide ion, as in MgO,
has a valence near 2 and is not listed. If the file holds atoms of both kinds,
there is one choice for each. If you select another disorder group or an ordered
cell above, the list is calculated again for that structure and starts from
**Leave as in the file**.

Some oxygen atoms are never offered hydrogens. An oxygen with a bond shorter than
a single bond, as in chromate, permanganate or the uranyl ion, needs none. For
these ECCE offers none because the answer is uncertain, and tells you so:

- The oxygen or a metal next to it is partly occupied, or shares its position
  with another element. Select an ordered cell if the window lists one.
- Another oxygen lies within 2.2 Å. The two are alternatives and cannot both be
  present.
- ECCE has no bond-valence parameter for a metal next to the oxygen.

Compare your answer with the chemical formula, and
check that the charges add up.

The O-H distance is 0.96 Å and the H-O-H angle is 104.5°. The hydrogens point
to the nearest hydrogen-bond acceptors at 2.5 to 3.2 Å, also those in
neighbouring cells, and stay at least 1.5 Å from all other atoms. If an oxygen
has no such place, it gets no hydrogens and the message area says so. The
positions are a starting geometry: optimise the hydrogens before you calculate
other properties. They can also lower the symmetry of the crystal. The hydrogens
belong to the import, so one **Undo** removes both. To choose again, import the
file once more.

### Atoms with too few or too many bonds in a CIF

After the import ECCE counts the bonds of the H, C, N, O and F atoms. Bonds to
atoms in neighbouring cells count, so a molecule that is cut by the edge of the
cell is complete. The message area names carbon atoms that lack hydrogens,
hydrogen atoms without a neighbour, and atoms with more bonds than the element
can form, which is often a sign of disorder that the file does not mark.

### Get a structure from a database

**File > Add Structure > From a Database...** finds and downloads a structure
from one of two open databases:

- the **Protein Data Bank** (PDB): proteins, DNA and RNA;
- the **Crystallography Open Database** (COD): crystals of small molecules,
  minerals and metals.

1. Choose the database and what to search by: a name, words from the title or
   the identifier (1CRN, 9008667), or a formula. In the PDB the formula is that
   of a ligand. The COD also finds crystals by their elements.
2. Click **Search**. The list shows up to 50 entries. Select one to see the
   publication it comes from.
3. For a PDB entry, **Take** offers the asymmetric unit (what the file of the
   entry holds) or a biological assembly (the complex as it works in nature).
4. Click **Open**. The structure is added as a file from your computer would
   be, with the same questions about chains or disorder.

ECCE keeps the file in `.ECCE/structures` in your home folder. Its first lines
give the source, the publication to cite and the terms of use.

The search sends what you typed to the database, and nothing else about you or
your computer. It needs a network connection. The COD is sometimes slow: ECCE
tries again for up to a minute, and **Stop** ends the wait.

The same from a terminal:

    ecce-fetch-structure search cod ferrocene
    ecce-fetch-structure get cod 9008667
    ecce-fetch-structure get pdb 1CRN --assembly 1

### Build from the structure library

The Structure Library holds ready-made molecules and fragments. It has the
libraries `Small_organic_molecules` (organised by compound class, for example
`Alicycles`, `Arenes`, `Heterocycles`), `Natural_products_and_drugs` (`Alkaloids`,
`Antibiotics`, `Sugars`, `Vitamins`), `Biomolecules` (`Amino_acids`, `DNA`, `RNA`),
`Inorganic` (`Ligands`, `Polyoxometalates`) and `Teaching` (see [Molecules for teaching](molecules-for-teaching.md)). Use it as in step 3 of
[The steps of a calculation](calculation-steps.md#3-build-the-molecule):

1. Choose **Mode > Add Structure** (Ctrl+7).
2. In the **Structure Library** panel, open a folder and click a
   structure. A preview appears.
   To find a molecule in any library, type in **Search all libraries**
   above the list: part of the name or folder, or the start of the
   formula (`C6H6`). With several words, all must match (`acetic acid`,
   `steroids C27H46O`). Common short names work too: `acac`, `bipy`, `en`, `Cp*`, `COD`, `dba`,
   `phen`, `py`, `Cp`, `ox`, `DMSO`, `MeOH`. The list changes as you type and gives each
   structure with its formula and folder. Empty the field to return to
   the folder.
3. Click in the empty 3D view to add it. To attach it to a structure that
   is already there, first select the site to bond it to (see below).

A fragment needs a free site. In benzene every carbon is saturated, so
select the hydrogen that the fragment should replace before you click.
Otherwise ECCE says "Cannot unambiguously connect fragments. Please select
the sites that should be bonded."

You can draw atoms with **Mode > Atom** (Ctrl+5), and finish with **Build >
Add Hydrogen** and **Build > Clean**, as in the first calculation.

A structure from a PDB file has no free sites, so **Build > Add Hydrogen**
adds hydrogens to its amino-acid and nucleotide residues from the residue
templates. The status line gives the number of hydrogens added and names the
residues that got none (water). A ligand without a template, such as benzene,
gets its hydrogens from its geometry (aromatic rings are recognised by their
bond lengths).

A structure with no residues and no free sites, such as heavy atoms read from
an XYZ or CIF file, gets its hydrogens the same way from its geometry. If you
draw a fragment with free sites onto a PDB structure, **Add Hydrogen** fills
those sites and the residues in one step; Ctrl+Z undoes both.

## Select parts of a system

The **Edit** menu selects parts of a large system, such as a protein in
water from GROMACS:

- **Select All** (Ctrl+A) selects every atom.
- **Select Molecule** selects each molecule that has a selected atom. With
  nothing selected, it selects the solute: every atom that is neither
  solvent nor an ion.
- **Select Solvent** selects the water molecules. Water is recognised by
  its residue name (SOL, HOH, WAT, TIP3, TIP4, SPC, H2O and others), and
  by the solvent that **Solvate** adds. Ions are not selected.
- **Select Ions** selects ions: residues of one atom, and the usual ion
  names (NA, CL, K, MG, CA, ZN, NA+, CL- and others). In a file without
  residues, an unbonded atom of an ion element counts as an ion.
- **Select Backbone** and **Select Side Chains** select those parts of a
  protein or nucleic acid.
- **Invert Selection** (Ctrl+R) and **Clear Selection** (Ctrl+U).

A style from **Render > Style** applies to the selected atoms only. With
nothing selected, it applies to every atom. To draw the water as wireframe
and keep the protein as it is, choose **Select Solvent**, then **Render >
Style > Wireframe**.

In **Wireframe**, bonds further away are paler, and the crystal waters (oxygen
atoms without bonds) are small pale crosses.

## Cut a cluster out of a periodic structure

**Build > Cut Cluster...** turns a structure with a lattice (a CIF, or a
CP2K or Quantum ESPRESSO model) into a non-periodic cluster. Select the atom
or atoms to centre on first; the centre is their mean position. Enter the
radius in Å (0.5-50) and choose what to keep:

- **Cut through bonds** keeps exactly the atoms within the radius.
- **Keep whole molecules** keeps every bonded molecule that has an atom within
  the radius. Bonded networks, such as quartz, extend through the whole
  crystal and are cut at the radius as before.
- **Keep whole formula units** also trims the network part, outermost atoms
  first, to a whole number of formula units.

Atoms across the cell boundary are included: the cell is replicated as far as
the radius reaches. **Capping** adds a hydrogen (standard element-H distance,
for example C-H 1.09 Å, Si-H 1.48 Å) or a hydroxyl group on each bond the cut
severed, along the direction of that bond. An atom outside the radius that is bonded
to two or more cluster atoms is taken into the cluster first, so each cap
replaces a different atom; the cluster can therefore reach about two bonds
past the radius. The result replaces the structure,
without a lattice, and **Edit > Undo** brings the periodic structure back,
with the repeated cells if the Periodic Builder showed them.

## Fill a box with solvent

**Build > Solvate...** surrounds the structure with solvent molecules, for any
code: GROMACS, LAMMPS, CP2K or Quantum ESPRESSO boxes, or a cluster model
with explicit solvent for ORCA, xTB or ECCE-QM. It needs no other program.

- **Solvent box** is one of the pre-equilibrated boxes ECCE ships
  (water216 and water64, both water at about 0.98 g/cm3). Copies of the box
  are laid side by side until the cell is covered. **File...** takes a box
  of your own: an XYZ file whose first line is the number of atoms and the
  atoms per molecule, the second the box edges in Å, then one line per atom
  (type, x, y, z), the atoms of a molecule together.
  tip4p216 and tip5p216 are the same water with the model's extra sites
  (M at 0.15 Å from O; two lone-pair sites L at 0.70 Å). The sites are force-field
  points, not atoms: they are never added to the structure, so no quantum
  code gets them, and GROMACS builds them from the water model it is given.
  In your own file, give such sites the atom type MW or LP.
- If the structure has a periodic cell, that cell is filled and the atoms
  stay where they are. Otherwise a rectangular cell is made that is the
  structure's extent plus the **Margin** (Å) on each side, and the structure
  is moved to its centre.
- **Fill** says what to fill, with the one field that belongs to it. **Box**
  is the above and is the default. **Shell round the structure** puts
  whole solvent molecules round it, every one with its nearest atom within
  the **Thickness** (Å) of an atom of the structure; no cell is made, which is
  what a cluster for a quantum code needs. **Number of molecules** inserts
  that many solvent molecules in random orientations: into the periodic cell
  if there is one, otherwise evenly through the layer of **Margin** Å (10 Å
  unless you used another) round the structure, no cell made. The **Seed**
  makes it repeatable: the same seed gives the same placement. When not all
  the molecules fit at this overlap scale, a message says how many did.
- A solvent molecule is left out when one of its atoms is closer to an atom
  of the structure than the **Overlap scale** times the sum of the two van
  der Waals radii (1.0 by default; a smaller value packs the solvent closer).
  Where the cell is not a whole number of solvent boxes, molecules that
  would clash with the next periodic image are also left out, so the density
  near the cell faces is a few percent lower.

Each water becomes its own HOH residue with atoms OW, HW1 and HW2, so
**GROMACS Prepare** takes the waters as they are: it skips `gmx solvate`,
keeps the cell, and its output says so. The result is one step, and
**Edit > Undo** removes the solvent again.

## Complete the shell of an ion

**Build > Complete Shell with Water...** adds water molecules to a metal ion
that has some donor atoms already, or none.

1. Select the ion. With only one metal in the structure this is not needed.
2. Set the number of **Waters** and the **Distance** from the ion to the oxygen
   in Å. The window starts from what is missing to six donors and from a usual
   distance for that metal; change both for your ion.
3. Press **OK**. **Edit > Undo** takes the waters away again.

The atoms already there do not move. The oxygens go where they are furthest from
the donors and from each other: trans to a donor in an octahedron. The hydrogens
point away from the ion. With four donors in all the result is a tetrahedron, so
build a square-planar complex from the library instead. A message says so when a
water comes too close to another atom. Add the ion's charge under **Charge**,
and optimise the structure before you use it.

## Put ligands round an ion

**Build > Ligands round an Ion...** builds a whole complex: it places the
ligands round a bare ion many times at random, optimises each start and lists
the arrangements it finds. One drawn start often ends in an arrangement that is
not the lowest.

1. Draw the metal ion, and beside it one molecule of the ligand with all its
   hydrogens, or one chloride. With the ion alone, water is used.
2. Set the number of **Ligands**, the **Donor atom** that faces the ion and the
   **Distance** between them in Å. If you bonded an atom of the ligand to the
   ion, that atom is the donor.
3. Check the **Charge of the ion** and the **Charge of one ligand**.
4. Press **Find Arrangements**, select one in the list and press **Use
   Selected**. **Edit > Undo** takes it back.

The list gives the energy above the lowest in kJ/mol, and which atoms touch the
ion at what distance. A ligand that is not counted there has moved to the second
shell. The program xtb must be on this computer. It optimises in the gas phase
with GFN2-xTB. Above 100 atoms, or with a total charge beyond ±3, it uses the
force field GFN-FF. More **Random starts** or another **Seed** show whether the
lowest one was found. The energies are for choosing starting structures:
optimise the lowest few again with the method of your study. Set the spin
multiplicity of an open-shell ion yourself.

## Find the sites of an ion on a cluster

**Build > Ion Sites on a Cluster...** shows where a counter-ion can sit on a
cluster, for example Na⁺ on a polyoxometalate. It puts one ion beside the drawn
cluster many times at random, lets it settle and lists the different sites. You
get a starting structure for each kind of site, not only for the one you thought
of.

1. Draw or open the cluster, with all its hydrogens and without the ion.
2. Choose the **Ion**, and check the **Charge of the ion** and the **Charge of
   the cluster**.
3. Press **Find Sites**, select one in the list and press **Use Selected**. The
   ion is added and the total charge is set. The search can take a few minutes.
4. For the next site, save the structure, choose **Edit > Undo** and open the
   window again. **Find Sites** then shows the same list at once.

The list gives the energy above the lowest site in kJ/mol, the kind of site, the
atoms the ion touches and how many starts ended there. A **terminal** site
touches one atom, a **bridging** site two and a **pocket** three or more; a
**loose** one touches none. Sites that are equal by symmetry are listed once. The
lowest site of each kind is marked: take these on to your own method.

The program xtb must be on this computer. It uses the force field GFN-FF in the
gas phase, and the cluster does not move. This is only a first screening. The
ion often stays further out than in a real structure, and the order of the sites
can change when you optimise them. It suits ions such as Na⁺, K⁺ or Cs⁺ best. A
small, highly charged ion can fall onto an atom of a charged cluster. This is an
error of the force field, and the window tells how many starts were left out for
it. If the cluster already has separate ions or molecules, single ions get their
usual charge and the largest piece the rest.

## Find the lowest rotamer

A drawing or a SMILES string gives an OH or OCH3 group one direction, not
always the best one. In 2-methoxyphenol the O–H may point away from the OCH3
group; turned towards it, it forms a hydrogen bond and the energy is about
16 kJ/mol lower. An optimisation does not find this by itself.

1. Choose **Build > Rotamers...**. The end groups that can turn are listed:
   OH, SH, NH2, OCH3, CHO, COOH and the like.
2. Leave the ticks, or take away those of the groups that must stay, and press
   **Find Rotamers**.
3. Choose a line and press **Use Selected**. **Edit > Undo** brings the drawn
   structure back.

A group on a flat atom, such as a ring carbon, is set to 0° and 180°, any
other to 60°, 180° and −60°. Arrangements in which atoms come too close
are left out, and equal ones are kept once. A mirror image counts as equal. At most 40 are
optimised; after two seconds a bar with **Cancel** appears.

Each start is optimised in the gas phase with the charge and spin of the
calculation, with GFN2-xTB if xtb is found on this computer, or GFN-FF for more
than 100 atoms. Without xtb ECCE uses its own force field. That one has no
hydrogen bonds, so its order is only a rough guide. The text at the bottom of
the window says which was used. The energies are for choosing a start: optimise
the lowest few with your own method. For long flexible chains use the xTB run type
**Conformer search (simple)** or CREST instead.

## Select within a distance

**Edit > Select Within Distance...** extends a selection to nearby atoms.
Select at least one atom first, then enter a centre-to-centre distance in
Å (0.1–50, initially 3.5). The Builder remembers the distance after OK.
An atom qualifies if it is at or within that distance of any originally
selected atom. Periodic structures use the nearest periodic image.

Choose **Atoms** to select qualifying atoms, or **Whole molecules** to
include every atom in each qualifying bonded fragment, as in Select Molecule.
Leave **Keep the original selection** checked to extend the selection;
uncheck it to select only new neighbours, excluding the originally selected
atoms even after whole-molecule expansion. For a hydration shell, select
Na+ or Cl− and choose Whole molecules to include complete nearby waters.
**OK** applies the selection as one undoable action; **Cancel** leaves it alone.

## Where the data is kept

A structure opened from a file with **File > Open...** can be changed, and
then **File > Save** is enabled. It writes back into that file, in ECCE's
format. The original file changes only when you save.

For a new structure that has no file, **File > Save** is greyed out because
there is nowhere to save it, and Ctrl+S asks where to save, as **File > Save
As...** does. It offers the
structure formats CAR, CIF, MVM, NWChem, PDB and XYZ, and calculation types. A
calculation can be saved into a project on the data server or into any
folder on your disk. A calculation saved in a folder can be reopened with
**File > Open...** and launched like any other.

Structures you save into a project are kept with your other data: the data server, or the local folder if you use local data mode (see [Installation](installation.md)).

## Exporting the structure to a file

**File > Export Structure...** writes the structure for another program. A
`.gro` (GROMACS) or `.pdb` file keeps the residues and the periodic cell, so a
Layer Builder stack keeps its layers, its water (residue HOH, atoms OW, HW1,
HW2) and its ions (one residue each, named by the element). An `.xyz` file has
only elements and positions. Atoms that have no residue are written as HOH
when they form a water, as their own residue when they are a lone ion, and
otherwise as one residue UNK. To type such a structure for GROMACS with MINFF
inside ECCE, use GROMACS Prepare with **Mineral from: the Builder** (see
[GROMACS Prepare](gromacs-prepare.md)).

## Saving a picture of the 3-D view

**File > Save Image...** writes a PNG of the 3-D view for a paper or a slide.
Choose the resolution as 1x, 2x (the default) or 4x the size of the view, say
whether the background should be white, and pick the file. Transparent
surfaces such as orbital lobes are drawn blended with what is behind them
instead of as a dotted pattern, edges are smoothed, and lines are thicker in
a larger image so it does not look like a shrunken screenshot. At 2x or 4x
the orbital or density on show is recomputed on a finer grid for the image
(the view on screen is left as it was).

Pictures saved with ECCE 9.6.0 to 9.7.2, mostly at 1x and 2x, can lack small
atoms: those narrower than about 1 % of the picture, for example in a large
protein, a crystal or a box of solvent. Save such a picture again.

## Ray-traced pictures

**File > Ray-traced Image (PNG)...** draws the 3-D view with ECCE's own ray
tracer, in the manner of PyMOL's `ray` or VMD's Tachyon: atoms are exact spheres
and bonds exact cylinders, and edges are smoothed by many samples per pixel.
Nothing has to be installed, and the picture is the same on Linux, Windows and
macOS. The dialog asks for:

- **Look**: Glossy (the default) shades the picture as POV-Ray draws the
  POV-Ray file that ECCE writes (File > Save As..., type POV-Ray): one white
  light just behind the camera, bright colours as in the view (white
  hydrogens, red oxygens), crisp white highlights and no outlines;
  orbital and density surfaces are see-through and glassy. Plain is lit as
  the view is: a sharp copy of the view. Soft is Glossy with soft shadows and
  ambient occlusion; Publication is Soft with black outlines and more samples
  per pixel. Choosing a look sets the boxes below, which can then be changed
  one by one. Transparent orbital and density surfaces cast no shadows, as in
  the view.
- **Width** and **Height** in pixels (twice the size of the view to begin with,
  the longer side at most 3200).
- **Quality**: Draft (one sample per pixel, for a quick look), Good (16) or
  Best (25, slow for large pictures).
- **Soft shadows** (part of the light comes from the upper left, and the
  shadows of atoms fall softly on their neighbours), **Ambient occlusion**
  (crevices and contacts darker), **Black outlines** (lines where one object
  lies in front of another, or against the background) and **Depth cueing**
  (the back of the scene fades toward the background); all off in Glossy.
- **Fill the picture with the structure** (on to begin with): the structure
  fills the picture, with a small margin, seen from where the view sees it.
  Off, the picture shows what the view's camera shows, so a different shape
  shows more or less at the sides.
- **White background** (on to begin with); otherwise the background of the
  view. **Light grey gradient background** fades from white at the top to a
  light grey at the bottom instead.

The picture follows the view: the display style, radii and colours of the
atoms, their opacity, orbital and density surfaces with their transparency,
coordination polyhedra, vibration arrows and the unit cell, double and
triple bonds as the view draws them, and atom labels. Bond labels, ribbons
and tubes of residue styles, and the highlight of selected atoms are not
drawn. A picture larger than the view recomputes the orbital or density
on show on a finer grid, as Save Image does. A picture that takes longer
than half a second shows its progress, and **Cancel** stops it without
writing a file.

**File > Save As...** offers the same as the type "Ray-traced image", saved
into a project. The Trajectory panel's output **Format** "Ray-traced PNG" draws
each saved frame this way, in the Glossy look at Good quality on the background
of the view, every frame framed as the view.

### POV-Ray files

**File > Save As...** with the type **POV-Ray (\*.pov)** writes the scene as a
file for [POV-Ray](https://www.povray.org), a ray tracer you can use to edit
the lighting and finishes by hand. The options ask for the finish of atoms,
bonds and surfaces. With **Display** ticked, ECCE also runs POV-Ray on the file
at the width and height given and shows the picture.

POV-Ray is a separate program. On Debian and Ubuntu the ECCE package
recommends it, so it is usually installed with ECCE; otherwise run
`sudo apt install povray`. On macOS install it with Homebrew
(`brew install povray`) or MacPorts. ECCE looks for `povray` on PATH; to use
another copy, give its path under **Edit > Preferences > External programs >
POV-Ray** or set `ECCE_POVRAY`. If POV-Ray is not found, the `.pov` file is
still saved and a message says what to install. The built-in ray tracer above
needs no other program.

## Next steps

To run a calculation yourself, continue with [Machines](machines.md) and
[Your first calculation](first-calculation.md).
