# New Series

A series is one calculation's setup applied to a list of structures, giving
one calculation each. Use it for the same method and basis on a set of
molecules, or for the same job on every conformer.

## From finished calculations, in the Organizer

To redo several finished calculations in another code, for example the
results of an xTB run in ORCA:

1. Select the calculations in the project table (Ctrl or Shift for several).
2. Choose **Tools > New Calculations in Another Code...**, or select two or more
   calculations, right-click and choose **New Calculations in Another Code...**.
3. Choose the code, the end of the new names (`_orca` gives `water_orca`)
   and the folder, which is the one holding the first selected calculation.
   Click **OK**.
4. The first new calculation opens in the Calculation Editor. Set the theory,
   run type, basis set and launch settings, and save.
5. In the small window that stays in the Organizer, click **Make the
   Others**.

Each new calculation takes its source's final geometry, charge and
multiplicity and the setup from step 4, and is Ready. The Organizer's
message area says how many were made and lists any that were not, with the
reason, for example a multiplicity that does not fit the electrons. Select
the new calculations and choose **Run Mgmt > Launch Selected**.

The first new calculation also takes over the implicit solvent of its source
between ECCE-SE, ECCE-QM, ORCA, Gaussian 16, xTB and CREST. If the other code
does not have that solvent, the message area says so and the new calculation is in
the gas phase. A solvent given by a dielectric constant is taken over only to
ECCE-SE and ECCE-QM. The model can differ between the codes; check it in
**Theory Details...**. The other calculations have the solvent of the first one.

Cancel in the small window leaves the first calculation and makes no others.

## From the command line

Make the **template** first: a calculation with the code, theory, run type,
basis set, solvent and launch settings (machine, cores, wall time) you want.
Its own structure does not matter, and it need not have been run. If some of
the structures have unpaired electrons, use an unrestricted theory in the
template: the series keeps the template's theory as it is.

The new calculations appear in the folder given as `<folder>` (see
[Command](#command)) in state Ready with their
input files generated. Select them in the Organizer and choose
**Run Mgmt > Launch Selected**.

## Charge and multiplicity

An `.xyz` file takes them from words in its second (comment) line:
`charge=-1 mult=2`. Without them the charge is 0 and the multiplicity is the
lowest the number of electrons allows. A stored calculation brings its own
final geometry, charge and multiplicity. A structure whose multiplicity does
not fit its electrons is not made, and the report says so.

## What is copied from the setup

The code, theory, run type, the values of the theory and run type details,
the basis set, the solvent and the launch settings. Results, run state and
geometry constraints of the template are not carried: the constraints refer
to the template's atoms, so the new calculations have none, and the report
says when constraints were left out. If a structure contains elements the template's
basis set was not assigned to, the basis set of the same name is assigned to
the new elements.

## Command

```
ecce-series [--charge N] [--mult M] [basis=ELEMENT:SET,...] [set=KEY:VALUE]... <template> <folder> <structure>...
```

`basis=Hg:def2-tzvpp,*:6-31++g**` sets the basis set per element, as the
Calculation Editor's Basis Set Tool does: `*` means every element not named
as an element, an atom is named as in the editor (`H1`; it then takes that
set and the other atoms of its element keep theirs), and sets are named as in
ECCE's library (not case sensitive). A set that is not in the library, or an
element or atom the structure does not have, is refused with one sentence
and the nearest names.

`set=KEY:VALUE` changes one setting of the template in every new
calculation before its input is written, for example
`set=ES.Runtype.GeomOpt.InitialHessian:Calculate` or
`set=ES.Theory.SCF.MemorySize:4` (memory in GB per core). It can be given
more than once. KEY is the name under which the Calculation Editor stores the
setting (the file `Parameters/SetupParams` of the template, the text before
the first `|`). A key the template does not store makes no calculation, and
the line printed lists the keys it does store. A setting that the editor
switches on with a check box, such as the memory of Gaussian 16, also needs
that box: `set=ES.Theory.SCF.Memory:1`.


Each structure is an `.xyz` file or a stored calculation, all in the local
data folder. The command prints one line per structure and works on the
stored calculations directly: an open Organizer shows the new calculations
after the folder is refreshed.
