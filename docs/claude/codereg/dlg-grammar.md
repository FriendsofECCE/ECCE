---
type: map
title: ".dlg grammar and the engine behind it: what each line means and which Python behaviour it reproduces"
area: codereg
paths: ["tests/dialogs/width_test.py", "src/wxgui/details", "src/apps/codereg-dialog/ecce-dialog.cpp", "scripts/codereg/ecceqmtheory.dlg", "scripts/codereg/orcatheory.dlg", "scripts/codereg/orcaruntype.dlg", "scripts/codereg/ged16theory.dlg", "scripts/codereg/ged16runtype.dlg", "scripts/codereg/vinaruntype.dlg", "scripts/codereg/cresttheory.dlg", "scripts/codereg/mlptheory.dlg", "scripts/codereg/qetheory.dlg", "scripts/codereg/nedtheory.dlg", "tests/dialogs/grammar_test.dlg", "tests/dialogs/grammar_fragment.dlgi", "tests/dialogs/native_test.py", "tests/details/details_unit_test.cpp"]
issues: [411, 1277, 1340, 1483]
---
Engine: `src/wxgui/details/` = `DetailsRules` (line parser, expressions, ranges,
Python float formatting; no wx), `DetailsModel` (values, enabled/shown, the
CheckDependency pass, restore, Reset, the lines sent; no wx), `DetailsPanel`
(widgets mirroring the model, plus the UDP transport). `ecce-dialog.cpp` is only
argv and the frame. Tests: `details_unit` (ctest, headless, every construct on
`tests/dialogs/grammar_test.dlg`) and `dialogs_native` (`native_test.py --py X.py
--dlg X.dlg`: UDP lines byte for byte over category/theory/runtype from the
.edml x mult/rxn/nFrozen=-1 x restore cases, plus a diff of `ecce-dialog
--inventory X.dlg <17 argv>` against `_introspect.py`).

**Lines.** `# comment`; `list NAME = a|b|c`; `dialog title= help= minwidth= message=hide`;
`box label= cols= when=`; widgets `check radiopair combo calcpick int float text note`;
`force`, `status`, and the side-file kinds `ligandpick` and `filenote`
(below). Items before the first box, or in a box whose `when` is false,
are not built.

**Shared fragments** (#1483): `include file=X.dlgi NAME=value ...` puts the
fragment's lines in place. In the fragment, `%NAME%` (capitals, digits, `_`)
becomes the value the include gives, and a capital name the include does not
give stops the load. `unit=%` and other lone `%` are left alone. `if NAME`
(given, not empty, not `0`), `if NAME=value` and `if !NAME`, with `else` and
`endif`, keep a block only for the includes that ask for it; they may also be
used outside a fragment, where nothing is given. The file is looked for next
to the including file, then in `$ECCE_HOME/scripts/codereg`: a code pack's
dialog is installed in the pack, and the fragments it shares are in the core.
Lists defined in a fragment are global. Includes nest at most 8 deep.

**Expressions** (`when`, `enable_if`, `show_if`, `export_if`, `default_if`, `force`/`status when`):
`== != < <= > >=` (numbers compare as numbers), `x in @LIST`, `x not in @LIST`,
`&&`, `||`, `!`, parentheses. The left operand is looked up (argv field, then any
control's value by name; unknown is empty), the right one is a literal unless it
starts with `$` (a variable) or is `@N` (choice N of this combo, in `export_if`).
A literal ends at a space: compare with a choice of several words by `in @LIST`,
a `list` of that one choice (else "unexpected ... in" and the rule is ignored).
argv names: restore port restoreflag rw debug category theory runtype calc
calcname rxn symmetry pointgroup nelec mult nfrozen nocc nvirt nmodes.

**Build time (argv only):** `when=`, `default_if="cond => value; cond => value"`
(first true wins), `$name` inside `label soft hard default`. **Live (argv and
controls, file order after every change, like CheckDependency):** `enable_if`,
`show_if`, `force`, `status`.

**Defaults are names, never indexes** (see "A combo whose default is a bare
integer opens BLANK"): a default that is not in the list is reported in the
inventory `warnings` and falls back to the first choice.
`export_if` is added to `export=`; a setting that differs from its default
always exports.

**int / float:** `soft=` warns, `hard=` rejects (float: error, value reverts,
nothing sent; int: the spin box clamps), ranges in the templates.py syntax
`[lo..hi]`, `(lo..hi)`, either end optional, `$nocc` allowed. `unit=` is sent and
is what a stale stored unit is compared with. Float values the user edits are
reformatted as Python `str(float)` (`1e-06`, `1.0`). `default=` of a float is
the literal text sent; write it as Python would (`1.0`).

**Other attributes:** combo `choices_if="cond => choice; cond => choice"` (every
true one is added after `choices`, once, when the dialog is built; a
`filecount` above the combo may be used, one with a literal `dir` or a setting
above it, which then has its default), `dep_before=NAME` (run this rule before NAME's), `hard_if="cond => [lo..hi]"`, float `exp=1` (power of ten only), `start_disabled=1` (the Python widget is Enable(False)'d in its constructor, so its line is sent first, before the initial dump). text/float `width=N` (the field's width in px; 240 for text, 80 for a number otherwise).

**Behaviours copied from the wx widgets, easy to lose:** combo/number/text/
calcpick report a change of enabled state as an edit (line sent after a nested
CheckDependency, so a later widget's line can precede it); check/radio do not;
the radio pair always exports; `force ... silent=1` sets the value without a line
(wx SetValue raises no event), without `silent` it behaves as an edit of that
control; nested dependency passes go as deep as there are
items (CP2K Theory greys some 35 at once), but `force` stops at depth 8.

**calcpick** = scripts/codereg/calcpick.py: choices `(none)` then `name (kind
structure)` from the tab file in `ECCE_QST_CANDIDATES` (3 fields per line),
stores the URL, empty unit, `menu_input`, default (none).

**text** = EcceTextInput: sends `name|value||enabled|export|text_input` (empty unit
always), sends again when its enabled state changes, like combo/number. inRange
messages print a bound like Python `str()`: an integer bound as `1`, a float
bound as `1.0`/`0.5`.

**Side files** (`vinaruntype.dlg`, #1277): the editor writes files next to
the restore file after each Save, `<restore>.<file>`. `ligandpick name=N
label= target=KEY file=molecules other="Other (atom numbers)"` is a list of
`label TAB atom range` lines plus the `other` entry, hidden while there are
none; a candidate chosen is an edit of KEY; the list follows KEY's value; an
empty KEY takes the first candidate once (values-only run: set before the
batch; shown dialog: an edit after `#INITIALIZED`). `filenote name=N
file=note show_if=...` shows the file's first line; with `key=K` the text of
the line `K TAB text` (the `hints` file, see generator-facts-in-the-notes-395.md).
`compare="cond => numbers; numbers"` makes it a quiet grey hint (#349): hidden while the
first clause that holds (a word is a setting's name or a number) equals the line
`K-value TAB numbers`; a second line of the same hint names that K in `target=`. Neither is a setting
(never exported, `find` skips them). A panel with either polls the files
once a second (`Model::pollSideFiles`); the Python dialog defaulted again
whenever the field was emptied, the engine defaults once.

**Keys, counts and clicks** (#411, #1340; none of them is a setting, nothing is sent):
- `restored name=N key=KEY default=V`: the last non-empty value stored under
  KEY in the restore file (GUIValues only, else V), for a key another dialog
  owns. Usable like an argv name in every rule *after* it in the file, build
  time included: `restored name=solvent key=ES.Runtype.QCG.Solvent
  default=water`, then `force name=ES.Theory.Solvent.Name value=$solvent ...`.
- `envvar name=N var=VAR default=V`: the environment variable VAR as it is when
  the dialog is built (V when unset; set but empty stays empty). Usable like
  `restored` in every rule after it, `default_if` included:
  `default_if="useB3LYP==true => B3LYP (hybrid)"`.
- `filecount name=N dir=$KEY file=$KEY match="regex"`: how many distinct first
  words the matching lines of the file have. `dir`/`file` are literal or
  `$` + a setting's whole name; an absolute file ignores `dir`. Empty (not 0)
  when the file cannot be read, so test with `N>=0`. Followed live.
  Without `file=` it counts the names in the directory that match (case
  ignored), or, if the pattern has a group, the different texts of the first
  group: `filecount name=nEl dir=$KEY match="^([a-z]+)[._-].*\.upf$"` is the
  number of elements. Use `(?:...)` for a group that is not to be counted.
- `onedit name=A set=B value=V when=...`: when the user edits A and `when`
  holds with A's new value, B becomes V. Never on a restore, a `force` or
  Reset. Lines: the dependency pass, A, then B.

A `note` label takes `\n` for a line break, and any `$name` that is not an argv
name follows the settings and counts live (`$nBasis elements`; a name with dots
cannot be written there). `note label=" "` is an empty cell (AddSpace).
A note wraps only when it is wider than both the settings (notes hidden) and
660 px (or `minwidth`), at the widest of those: a note that fits keeps the
Python layout, which `dialogs_native` compares pixel for pixel on the ECCE-QM
pilot. ctest `details_width` fails when any .dlg
wants more than 1000 px in any of its .edml contexts.

Not done yet: no C++ hook registry.

**Oracle notes.** A Theory dialog is compared in the first run type of each theory
only; one that depends on the run type needs an entry in `EXTRA_RUNTYPES`
(`native_test.py`). Sizer-based Python widgets (combo, text) have no `IsEnabled`,
so the inventory diff skips `enabled` for them; the lines they send cover it.
A dialog that describes a folder gets an entry in `FOLDERS`: both forms are
copied with the default folder replaced, once per folder content; `--inventory`
lists the shown notes, which are compared with the text given there.
`status sum="A B" total=100 text="... $sum ..."` adds up the settings that are
shown and enabled and is said while the sum differs; the message goes when it fits.
A `status` goes to the message area on a false-to-true change; the Python NEB
dialog showed it as a label inside the box, so the native window has no empty
line there.
