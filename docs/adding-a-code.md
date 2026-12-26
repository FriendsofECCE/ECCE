# Adding a computational code

A code is added to ECCE as a **code pack**: one folder with a few text files and
small Python scripts, made into a zip. ECCE itself is not changed or compiled.
You need to know Python and the input and output files of your program.

The example is a pack for an invented program `foo`, which reads a charge, an
accuracy and the atoms, and prints an energy. It is in
[`tests/packs/example-foo`](../tests/packs/example-foo); copy that folder and change it.
You also need the ECCE source (`git clone https://github.com/FriendsofECCE/ECCE`)
for the script that makes the zip.

## The files

| File | What it does |
|------|--------------|
| `pack.txt` | name and version of the pack, and which files go into the zip |
| `resource.xml` | the entry in the New menu: name, icon, place in the lists |
| `cap/Foo.edml` | what the code can do: theories, run types, file names, the scripts below |
| `codereg/footheory.dlg` | the Theory Details panel, one line per setting |
| `parsers/foo.tpl` | the skeleton of the input file |
| `parsers/ai.foo` | fills in the skeleton |
| `parsers/foo_job.py` | the line of the job script that runs the program |
| `parsers/foo.launchpp` | runs just before a launch; must exist, may do nothing |
| `parsers/foo.remotecheck` | optional: checks the input on the compute machine (see below) |
| `parsers/foo.desc` | which lines of the output go to which script |
| `parsers/foo.energy` | reads the energy from those lines |
| `parsers/foo.expt` | imports an output made outside ECCE |

(`foo` in the folder is a stand-in for the program, used by the test only.)

**Names.** The code is called `Foo` in `codes` and `fragment` of `pack.txt`,
in `applicationType` of `resource.xml` and as the file name of `cap/Foo.edml`.
These must be the same, capitals included. The job file is the same name in
small letters without hyphens, plus `_job.py`.

**`resource.xml`** is long because it lists the buttons for each state of a
calculation. Change only the name (`foo_es`), `applicationType`, `<ListPlace>`,
`<CodeEntry>`, the icon, `<MenuItem>` and `<DescriptorFile>`. The groups
for `<ListPlace>` are `quantum`, `semiempirical`, `solids`, `md` and `tools`. Keep the comment
before `<ResourceType>`: the zip cannot be made without it. An icon of your own goes in
`pixmaps/`, with a line `pixmaps foo.xpm` in `pack.txt`.

**A pack without a code.** Leave `codes` empty. `packs/MARTINI` is one: scripts, and
parameter files in `forcefield/` with the line `forcefield *`.

**File endings.** Give the input and output endings no other code uses
(`.fooin`, `.fooout`). `verifypattern` in the `.edml` is a text that only your
program prints; ECCE recognises an output by it.

## A setting

A setting is one line in the `.dlg` file:

    float name=ES.Theory.SCF.Accuracy label="Energy accuracy:" unit=Hartree default=1e-6 hard="(0..)" export=1

and the script reads it under the same name:

    accuracy = self.value('ES.Theory.SCF.Accuracy') or b'1e-6'

Values are bytes, and empty if the user has not opened the panel, so give the
default here too. Each `##Name##` in `foo.tpl` calls the method `Name`
of `ai.foo`. The method must return at least one character: after an empty answer the
`##Name##` stays in the input. `self.atoms` holds the atoms as (symbol, (x, y, z)), in angstrom.
All that can stand in a `.dlg` file: `docs/claude/codereg/dlg-grammar.md`.

A pack may still bring a window written in Python (`footheory.py`, based on
`templates.py`), but it needs wxPython. ECCE for Windows and macOS does not include it, and
on Linux the user has to install it (`python3-wxgtk4.0` on Debian,
`python3-wxpython4` on Fedora). Without it the user gets a message that says so instead of the
window. A `.dlg` file with the same name beside the `.py` is used first, everywhere. So write a `.dlg`.
Ask for memory in GB, and convert in `ai.foo` to what the program wants.

## Basis sets, run types and fragments

`packs/Psi4` is the example for this section.

- **A basis set.** Leave out `needsBasis="false"`, add `<GaussianBasisSetRules>` to the `.edml`
  (what the program accepts) and name a script in `<BasisTranslationScript>`, such as `std2Psi4`.
  It gets ECCE's basis set on standard input; `translator_main` of `rdStandardGBS.py` reads it.
  What it prints is the file `<name>.basis`, which `ai.foo` reads from the folder of `self.fragfile`.
- **Settings of a run type** go in a second `.dlg`, named in `runtypedialog=` of `<Editor>`.
- **Fragments** (Tools > Fragments): `readFragments(self.fragfile)` of `cpfrag.py` gives the
  fragment of each atom and the charge and multiplicity of each fragment. Say so with
  `self.error(...)` if the structure does not have the fragments the method needs.

## A result

An entry of `foo.desc` names a line of the output (`Begin`, a regular expression),
how many lines to take (`Lines`) and the script that gets them on standard input.
The script prints the result:

    key: TE
    size:
    1
    values:
    -5.070544
    units:
    Hartree
    END

`TE` is the total energy. The other names and their units are in
`data/client/config/properties`. A result ECCE has no name for can be
defined in the pack, with a plot: `properties/`, described in
`docs/claude/codereg/code-pack-manifest-format-475.md`. That page also says how to add
help pages and example calculations.

In `foo.desc`, `Frequency` is `last` or `all`; `End`, a regular expression, can stand in place of
`Lines`. The line of `Begin` is counted, so `Skip=1` leaves it out. Check that the last match is
the result: the last SCF energy may belong to a part of the molecule. If the output has no clear line,
let the input print one, as `ai.psi4` does. ECCE's names of units are not always the usual ones:
kJ/mol is `kJoule/Mole` (`src/util/units`).

A list of single numbers of your own needs no plot: panel class `KeyValuePropertyPanel`, as in
`packs/Psi4/properties/panels.xml`.

A stage that takes hours after the results you want (frequencies after an optimisation)
can be told to deliver them early: `Release=<regex>` in the entry, see
`docs/claude/codereg/release-delivers-last-blocks-before-the-frequencies-602.md`.

## What the launch script adds

If `parsers/foo.launchpp` writes something into the input file, such as the
number of processors, say what it looks like, in `cap/Foo.edml` after
`<LaunchPreprocessor>`:

```xml
<LaunchAdds>^%threads [0-9]+$</LaunchAdds>
```

It is a regular expression for one line; the matched text is taken out before
ECCE decides whether a file from an older version was edited by hand (a group
in parentheses is kept).

## A check on the compute machine

A program that can check its own input can do so before the job is submitted,
also when it is not installed where ECCE runs. In `cap/Foo.edml`, next to
`<LaunchPreprocessor>`:

```xml
<RemoteCheck>foo.remotecheck</RemoteCheck>
```

and in `parsers/foo.launchpp`, for the inputs to be checked, print the line
`ECCE-REMOTE-CHECK`. Without that line the check is not run.

`foo.remotecheck` is a `sh` script. It runs in the run directory, after the files
have arrived, with the modules, set-up and environment of the job. `$program` is
the registered program and `$input` the input file. Make files only in
`ecce-check.d`, which ECCE deletes. ECCE ends the script after 30 s.

| Exit status | What the user sees |
|---|---|
| 0 | the output, as information |
| 125, 126, 127, or over 30 s | that the input was not checked; the launch goes on |
| any other | the output, and Cancel or Launch anyway |

When the output needs explaining, name a script in `<RemoteCheckReader>`. ECCE runs
it on the user's machine as `script -r FILE`; the first line of FILE is the exit
status, the rest is the output. What it prints after a line `ECCE-LAUNCH-WARNING` is
the question to the user; without that line all it prints is information. GROMACS
does this (`gromacs.remotecheck`, `gromacs.launchpp`).

## Test it

    python3 tools/packs/build_pack.py /path/to/my-pack/pack.txt /path/to/out
    ecce-pack install /path/to/out/Foo-1.0.0.zip
    ecce-pack list

Restart ECCE. Register the program in Register Machines, then make a calculation,
look at the input, run it, and import its output with
"Import Calculation from Output File...".
`ecce-pack remove Foo` takes the pack away; your calculations stay.

To try the scripts without ECCE's windows, see `tests/packs/example_foo_test.py`. It
makes the zip, installs it in a temporary folder, writes an input, makes
and runs the job script, and reads the energy. It runs in seconds:

    python3 tests/packs/example_foo_test.py

Test with outputs of your own program too: one of every run type, one that
failed, and one that stopped before it converged.

## Give it to others

Send the zip; they install it with `ecce-pack install Foo-1.0.0.zip`. Raise
`version` in `pack.txt` for each new zip. A pack may not hold the program itself,
only scripts (Python, shell or Perl).

To have it in ECCE, put the folder in `packs/Foo` of the source, add a test like the
one above, and open a pull request. The build finds every `packs/*/pack.txt`.
Add the name to `packs/preinstalled.txt` if it shall come with ECCE, or the line
`pack_only yes` to `pack.txt` if users install it themselves.

## Settings that come from an imported output

The importer writes the settings it found into `<name>.param`. ECCE keeps those it
knows; a setting of your own must be named in one more line, with the kind of its
field (`menu`, `toggle`, `float`, `integer` or `text`), or it is dropped:

    EditorFields:	ES.Theory.SCF.Accuracy=float

## An analysis of GROMACS runs

A pack can add an analysis to the MD Analysis panel and to `ecce-gmxanalysis`. It
needs two files in `parsers/`, both named in the `parsers` line of `pack.txt`.
`packs/MARTINI` is the example. The first, `foo.mdanalysis`, has three lines:

    key     membrane
    label   Membrane: area per lipid and thickness
    module  martini_membrane.py

`key` is the name on the command line and may not be one of ECCE's own analyses;
`label` is the entry in the panel's list. `module` is a Python file with three functions:

| Function | What it gives |
|----------|---------------|
| `chosen(atoms)` | `{atom index from 0: anything}` for the atoms the analysis needs, empty if the run is not for it. `atoms` has (molecule number, molecule name, residue, atom name) of each atom. |
| `offered(picked, box, heights)` | True if the first frame fits; only then is the analysis in the list. |
| `result(atoms, picked, frames, begin)` | The curves of all frames, as a dictionary (below). |

`frames` gives (time in ps, box lengths in nm, heights) one after the other: read it
once, do not make a list of it. `heights` are the z of the chosen atoms in nm, in the order of `picked`;
x and y are not given. `begin` is in ps, or None if the user gave none; choose
one then. A `ValueError` is shown to the user as the reason.

The dictionary has `begin` and `times` (ps), `x` and each of `series` (`name`, `unit`,
`values`), `plots` (`name`, and `series`: the numbers of the curves in it, one unit
in each plot) and `notes`, sentences for the user. ECCE makes the averages from `begin`
on and their errors.

## What a pack cannot do yet

These need a change in ECCE's own source:

- **Methods, solvent and basis sets in recipes** (a workflow saved to be used again) are
  translated between codes in `src/apps/organizer/Recipe.C`.
- **Orbitals of an earlier calculation as the start** of a new one:
  `src/dsm/edsiimpl/OrbitalGuess.C`.
- **Some options of the editor** are shown for named codes only:
  `src/apps/calced/CalcEd.C`.
- **The example path of the program on Windows** in Register Machines:
  `src/apps/machregister/SchedulerQuery.C`.

The check of the input before a launch does not need this: the pack may bring its rules as
`parsers/foo_check.py`. Without it only the general checks are made.

## A test job for Register Machines

Register Machines' **Test job** button runs a small stored example of the code
on a machine. Ship one with the pack (`examples/<set>/<example>/`, as for any
example, so the Organizer imports it) and name it in `cap/Foo.edml`, next to
`<ProgramNames>`:

```xml
<ProgramTest>Examples/Getting_Started/ammonia</ProgramTest>
```

The text is the calculation's path in the Organizer's tree: `Examples/`, the
set's name with underscores for spaces, the topic if there is one, and the
calculation's name. Choose an example that runs in seconds on one core. Without
the element the button is grey.
