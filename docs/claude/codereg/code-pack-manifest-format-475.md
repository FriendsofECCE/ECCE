---
type: map
title: "Code pack: zip layout, manifest.json (preview format), search path and ecce-pack exit codes (#475)"
area: codereg
section: "Code packs"
paths: ["scripts/ecce-pack", "packs/G09/pack.txt", "packs/GROMACS/pack.txt", "src/dsm/xml/ResourceDescriptor.C", "packs/MOPAC/pack.txt", "packs/LAMMPS/pack.txt", "scripts/parsers/verifyinput", "tests/packs/install_built_packs.py", "tests/packs/example_foo_test.py", "tools/packs/build_pack.py", "src/dsm/xml/JCode.C", "tests/packs/make_fixture.py", "tests/packs/ecce_pack_cli_test.py", "docs/plan-post-9.7.md", "src/apps/builder/TablePlotPropertyPanel.C", "src/apps/builder/PropertyPanelFactory.C", "src/dsm/edsiimpl/PropFactory.C"]
issues: [475, 1171, 1177, 1571]
---
Preview format: free to change until it is announced (#475, 2026-10-23).
Everything is behind CMake `ECCE_CODE_PACKS` (default ON; OFF has every code
but the `pack_only` ones built in).

**Zip layout** (also the installed folder `<packdir>/<name>/`). The parts
mirror the built-in tree, so one lookup can try a pack and then the install:

| pack part | built-in location under `$ECCE_HOME` |
|-----------|--------------------------------------|
| `cap/` | `data/client/cap/` |
| `codereg/` | `scripts/codereg/` |
| `parsers/` | `scripts/parsers/` (what gensub stages to the compute host) |
| `pixmaps/` | `data/client/pixmaps/` |
| `verify/` | `data/client/config/verify/` |
| `help/` | `doc/help/` (HTML; `help <page>.md...` in `pack.txt` names pages of `packs/<name>/help/`, rendered with `help/render.py`; the Help window lists them after its own, #1176) |
| `properties/` | none: `properties` and `panels.xml`, below |
| `examples/<set>/` | `data/client/examples/<set>/`, below |
| `config/<name>.xml` | none: a `<ResourceDescriptor>` fragment holding the code's `<ResourceType>` blocks; its `<ListPlace>` is the code's place in the lists (`place-of-a-code-in-the-lists-475.md`) |

**A new result and its plot, without C++ (#1177).** `pack.txt` says
`properties properties panels.xml`; the files are in `packs/<name>/properties/`.
- `properties`: lines as in `data/client/config/properties` (tab separated:
  class, name, key, units, storage). `PropFactory::initialize` adds them after
  the install's; a key the install has is skipped. Not class `Process`:
  Calculation Summary prints every one of those as a single number.
- `panels.xml`: `<PropertyPanel>` elements as in `PropertyPanelDescriptor.xml`,
  read by `PropertyPanelFactory`. For a `PropTable`, class `TablePlotPropertyPanel`
  plots a curve per column against the row labels; `<xAxis>` and `<yAxis>` are
  the titles, with the unit. Row labels that are not numbers give the row number.
- The code's `.desc` names the key and the script that prints the table.

**Dialogs (#1571).** Every dialog an `.edml` of the pack names in
`<Editor theorydialog= runtypedialog=>` must have its `.dlg` in `codereg/`
(`foo.py` -> `codereg/foo.dlg`): the Calculation Editor draws that one, and
the wxPython fallback is no longer shipped, so a pack with only the `.py`
showed no dialog on Windows. `build_pack.py` (`check_dialogs`) refuses the
pack otherwise, and also a `.dlg` that includes a fragment found neither in
the pack nor in the core's `scripts/codereg`. `packs_install_built`
(`install_built_packs.py`, given `ecce-dialog`) loads each installed pack's
`.dlg` with `ecce-dialog --inventory` for every theory and run type its
`.edml` lists, headless; a load or build error fails the fixture.

`build_pack.py` refuses a malformed line, a key or panel name ECCE has, and a
panel of an unknown key; ECCE itself only skips what is faulty. Do not put
`panels.xml` in `config/`: every `.xml` there is read as resource types.
Without the pack the key is unknown and the table is not shown.

**Example sets.** `examples <set>...` in `pack.txt` names folders of
`packs/<name>/examples/`, in the form of `data/client/examples`: `set.txt` (title,
description, then `<folder>|<topic>` lines), and per example a folder with the
output, `stored/stamp` and one `stored/<calculation>/`; a `gromacs-*` run folder
needs no `stored/`. `build_pack.py` refuses a set without these, a folder or title
ECCE has, a stamp that fits no file, a link, and home or run folders in `stored/`.
There is no size limit, as for the other parts. `exampleSets()` in `CalcMgr.C`
lists ECCE's own sets, then the packs' as "<title> (pack <name>)"; a second set of
the same folder or title is skipped, with a line in the log. An output whose
extension is not listed there is found by the stamp. Sets are read once per
process: after an install or removal ECCE must be restarted. Opened calculations stay.

**`manifest.json`** at the zip root:
`{"format":1, "name":"G09", "version":"1.0.0", "min_ecce":"9.7.0",
"codes":["Gaussian-09"], "files":[{"path":"cap/Gaussian-09.edml","sha256":"..."}]}`.
`name` is the folder name (`[A-Za-z0-9._-]+`); `codes` are the application
types the pack provides; every file in the zip except `manifest.json` must be
listed and every listed file must be present. No executables beyond ECCE's own
scripts, and never a vendor binary.

**Executables.** File modes in the zip are kept: an executable file under
`parsers/` or `codereg/` whose first line is a `python3`, `sh`, `bash` or `perl`
shebang (an "ECCE script") stays 0755; an exec bit on any other text file is
dropped. Refused with 4: a native binary (ELF, Mach-O, PE) anywhere, a NUL-holding
binary in `parsers/` or `codereg/`, and an executable with any other shebang or
outside those two folders.

**Job side.** gensub puts a pack's `parsers/` on `sys.path` ahead of the install's;
`Launch` stages the parse descriptor from the layered lookup; the C++ process
puts pack `parsers/` and `codereg/` on `PYTHONPATH` (so a pack's scripts still
import the install's `templates.py`, `ai_common.py`); on Windows, whose bundled
Python ignores it, `sitecustomize.py` (`bundle-tools.ps1`) does the same. Only
`DeckWriter` puts pack `parsers/` on `PATH`: run every other script by the full
path from `Ecce::codeFile`, never by name. Do not tell a pack's file from the
install's by an `ecceHome()` prefix: the packs that come with ECCE are below it.
`scripts/ecce_codefiles.py` is the Python twin of `Ecce::codeFile`.

**Search path** (first hit wins): user > system > packs that come with ECCE
(`packs-that-come-with-ecce-475.md`) > built in. `ECCE_PACK_DIRS`
replaces the first two layers, `os.pathsep`-separated: first entry is the
user layer, second the system layer. Defaults: Linux `~/.local/share/ecce/packs`
and `/opt/ecce/packs`. A pack file shadows the built-in file of the same part
and name; files the pack lacks still come from the built-in layer.

**Install rules.** Unpack to `<packdir>/.tmp-*`, verify, then rename to
`<packdir>/<name>`; a failure removes the temp dir and writes nothing else.
Same name and a newer or equal version replaces; an older version is refused
(7) unless `--allow-downgrade`. A different pack naming a code that an
installed pack already provides is refused (7). A pack naming a built-in code
is allowed: it takes precedence.

**Exit codes** (`--json` prints one object: `result`, `code`, `pack`,
`version`, `location`, `message`; `list` adds `packs`, `paths` adds `files`):
0 ok, 1 usage, 2 network or no such pack in the index, 3 SHA-256 mismatch
(zip against the index, or a file against the manifest), 4 unreadable or
truncated zip, no or bad manifest, bad layout (traversal, absolute path,
missing or unlisted file), 5 needs a newer ECCE, 6 permission, 7 conflict,
8 not installed.

**Which files a pack takes** is one file per pack, `packs/<name>/pack.txt`
(`pack`, `version`, `min_ecce`, `codes`, `fragment`, then `<part> <glob>...`
over `packs/<name>/<part>/`, else the built-in tree; a new code uses its own folder,
`docs/adding-a-code.md`). `codes` and `fragment` may name several codes: G03 carries
Gaussian-03 and Gaussian-98, since Gaussian-98's parsers call Gaussian-03
scripts; its `config/G03.xml` then holds both `<ResourceType>` blocks. CMake reads it for the flag-ON install's PATTERN
excludes; `tools/packs/build_pack.py` reads it for the zip (fixed times,
sorted members: byte-reproducible) and `tests/packs/make_fixture.py` for the
fixtures. A glob that matches nothing stops the configure, so a renamed file
cannot silently stay in the main package.

**A code that is a pack only** says `pack_only yes` in its `pack.txt` (LAMMPS,
#1171; for a code not finished or not for everyone). Its files lie in the
normal tree, but the install leaves them out with the option OFF as well as
ON, so an OFF package has no trace of the code and cannot use it. Its
`<ResourceType>` block is `packs/<name>/resource.xml` (the one type, with every
parent listed), never in the tree's `ResourceDescriptor*.xml`. The ON install
still carries its stand-in (below). In the tree's own tests the `.edml` is
present and `CodeFactory::isRegistered` is false until the pack is installed.
`packs_lammps` checks the install in both builds. What such a code needs from
ECCE's shared scripts it brings as files: `<code>_job.py`
(`scripts-gensub-needs-a-sub-lccode-per.md`) and `<code>_check.py`, whose
`check(lines, atoms, finding)` replaces verifyinput's geometry search and
per-code rules. `<DataFiles>` types need no `mimetypes` or `AddType` line:
`TaskJob::getDataFiles` also matches the declared file name.

**Missing pack.** The flag-ON install carries, per packaged code,
`data/client/config/missing-packs/<code>.edml`: the code's `.edml` cut to
`DataFiles`, `MOOrdering` and `GaussianBasisSetRules`, with
`missingPack="<pack>"` on `<appdescriptor>`. JCode falls back to it only when
the real `.edml` is found in no layer; `JCode::missingPack()` is then the pack
name. It is not in `cap/`, so `CodeFactory::getCodes()` never offers it. Beside it, `<pack>.xml`: the
code's `<ResourceType>` without `MenuItem` and with `calcany.xpm`, merged after
the installed packs' fragments (`Ecce::codeFragments`). Without it
EDSIFactory finds no type for `ecce:application` and makes the stored
calculation a plain document (no summary, no editor): that is what a retired
code with no block in ResourceDescriptor.xml gets. The
editor opens such a calculation read-only and Launch stops at its first step,
both with `JCode::missingPackMessage()`.

**A packaged code still registered** (MOPAC, unlike the archived G09) has
its block in both `ResourceDescriptor.xml` and `ResourceDescriptorRxn.xml`
(ResourceDescriptor reads the Rxn one, `CodeFactory::isRegistered` both).
`build_pack.py OUTDIR --descriptors SPEC...` writes copies without the block
and without `<ContainsResource name="<block>"/>` in other types; the flag-ON
install takes those instead of the tree's. The pack's fragment then lists
every former holder (project, workflow) as `<ContainedByResource>`, since the
merge adds a block only to the `<Contains>` of the types it names. A
`<ContainsResource>` quoted inside a comment is not a holder.

**A pack that is not `pack_only` may have a `resource.xml`** (CP2K, Gaussian 16,
Quantum ESPRESSO):
the block is then in no tree descriptor, `build_pack.py` takes it from there,
and a flag-OFF install puts it into `data/client/config/codes/`, which
`Ecce::codeFragments` reads only in that build. A program run by hand with
`ECCE_HOME` the source tree sees the code only with `ECCE_PACK_DIRS` set.
`resource.xml` may hold several blocks of the one `applicationType`, a comment
before each (GROMACS: the MD study, its five tasks, the calculation from files);
the pack and its stand-in take them all. The study lists its tasks itself, so the
merge skips an entry the holder has: twice, each task stood twice in New.

**What the Gaussian packs share stays in the install**, never copied into
several packs: `gaussian_16_parse.py` (packs G16, G09 and G03, and `NWChem.expt`,
`GAMESS-UK.expt`), `gaussian_retired_expt.py` (G09, G03), `rdGaussianGBS.py`,
`gaussian-942std`, `templates.py`, the mimetypes. So `packs/G16/pack.txt` has the
glob `gaussian-16*`, which leaves `gaussian_16_parse.py` out; `packs_g16` runs
the G09 and G03 importers without the G16 files.

**`gromacs.md` stays in the install**: `lammps.desc` and `eccemd.desc` run it on
`ecce-parse-md.txt`. So `packs/GROMACS/pack.txt` names the `gromacs.*` files one by
one, and a new `gromacs.<x>` must be added there. An MD task's input generator
(`<TaskInputGenerator>`) is run by `Ecce::codeFile`, in three places: `MDEdBase.C`,
`UmbrellaWindows.C`, `GmxPrepare.C`.

**NWChem and its MD are one pack**: `fragment NWChem MDStudy NWChemMD`, since the
study has a type of its own (`MDStudy`, no `.edml`). `wrNWChemGBS.py` stays for
`gaussian-942std`. Metadynamics stays in the install though it runs `nwchem.*` and
`nwch.tpl`: `MDPrep.C` and `MetaInputController.C` look these up by `Ecce::codeFile`.

**A file C++ or gensub opens under `ECCE_HOME` stays in the install too**, as
`$ECCE_HOME/scripts/...` never looks in a pack: `orca-ri.defaults`
(`OrcaRIFitting.H`, `ai.orca`; the glob `orca.*` leaves it out), `ecce-mlp`,
`ecce-mlp-setup`, the MLP driver. In a pack it would be missed silently: the
editor's RI defaults would come out empty.

**Tests in a flag-ON build** need the packaged codes back: the fixture test
`packs_install_built` installs every built zip into `<build>/test-packs`, and
every test gets `ECCE_PACK_DIRS` set to it (`ENVIRONMENT_MODIFICATION`); a
test that needs its own pack folders sets `ECCE_PACK_DIRS` itself.

**Index** (`packs-index.json`): `{"format":1,"packs":[{"name", "version",
"min_ecce", "codes", "size", "sha256", "url"}]}`; a relative `url` is taken
from the index's own folder or URL. The build writes one for its zips
(`build_pack.py OUTDIR --index`). `ecce-pack available` gives each entry a
`status` (`not-installed`, `installed`, `update`, `needs-newer-ecce`), the
installed version first found (user before system).

Hooks: `ECCE_PACK_INDEX` (URL or local `packs-index.json`),
`ECCE_PACK_DIRS`, `ECCE_PACK_NO_NETWORK=1`; log `~/.ECCE/logs/packs.log`.
Test fixtures: `tests/packs/make_fixture.py`.
