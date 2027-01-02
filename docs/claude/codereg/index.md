---
type: index
title: "Code registration: adding and maintaining a computational code"
area: codereg
---
# Code registration: adding and maintaining a computational code

Read this before touching `data/client/cap/*.edml`, `scripts/codereg`, `scripts/parsers` (`ai.*`, `*.expt`, `*.desc`, `wr*GBS.pm`), `scripts/gensub`, `scripts/eccejobmonitor` or the input checker. Split out of CLAUDE.md 2026-10-04.

### Getting a calculation set up (the "code registration" system)
This is ECCE's central extension mechanism — how a new computational
chemistry code (NWChem, Gaussian, GAMESS-UK, ...) gets wired into the
GUI, and the thing most feature work in this codebase touches. See
`code_reg_slides.pdf` on the wiki (2008 PNNL deck, still architecturally
accurate) for the full pipeline; short version:

#### How a property gets from disk into the Properties menu
Worth knowing before concluding "property X can never display":
`PropertyTask::propertyNames()` (`src/dsm/edsiimpl/PropertyTask.C`)
lists the calc's `Props/` collection over WebDAV — so the menu is
driven by **what's actually on disk**, never a static list. Those keys
go to `PropertyPanelFactory::getPanelNamesForProperties()`
(`src/apps/builder/`), which matches them against
`data/client/config/PropertyPanelDescriptor.xml`, where a panel claims
keys by literal `name=`, or by `class=`/`type=`/`indexedBy=` resolved
through `data/client/config/properties`. `Builder::createPropertyPanel()`
then instantiates each matched panel — and **silently drops it, menu
entry and all, if `panel->isRelevant(propCalc)` returns false**
(`Builder.C`), which is why a missing menu item is not evidence that
extraction failed.
#### New-code checklist (gotchas found integrating ORCA, issue #38)

A new code is a code pack; how to write one, with a tested example: [`docs/adding-a-code.md`](../../adding-a-code.md). The entries below are the traps inside its files.
Six real bugs surfaced adding one new code, none obvious from reading
`ai.<code>`/`*.expt` alone — check these explicitly for the next one
(GAMESS-US, Dalton, ...) rather than re-discovering them live:
#### Added from integrating MOPAC (issue #86) — the second code through
The gaps the second code found; the ORCA checklist held up.
Separately (found the same way, but not code-registration-specific,
so don't expect it to recur per-code): `VDoc::isCurrentVdoc()` had a
version-string parsing bug that broke saving *any* calc's input file
on this build, misread as a new-code-specific issue at first because
it was hit while testing one. Already fixed — if a save fails with
"input file copy to DAV failed" / 409 Conflict on a build after this
fix, it's a genuinely new problem, not a repeat of that one.

#### The input checker (`scripts/parsers/verifyinput`, #148)
Run automatically whenever `CalcEd::generateInput()` writes a deck and
when a calculation is opened, and on demand from CalcEd's **Verify**
button; the result is a lamp beside that button and, on a click, a
dialog showing the deck with the offending lines marked.
`tests/verify` covers both the script and the dialog's construction.
### Pitfalls found more than once (check for siblings)
Each of these bug shapes has hit more than one code or file; when one
turns up, grep the other codes for the same shape.
### Memory fields: the #77 unit-label fix
Memory is entered and labelled in GB for every code; each code's own
unit is produced in `ai.<code>`/the `.tpl`, closest to the input deck.

## Entries

- [Counterpoise fragments: wx-free structure storage and ORCA ghost-input export (#1091)](counterpoise-fragments.md)
- [Starting guess from fragments, and the spin per atom that shows whether it worked (#252)](fragment-guess-and-spin-populations-252.md)

### Getting a calculation set up (the "code registration" system)

- [A GROMACS MD study has the application type of its tasks; NWChem's study has its own](gromacs-study-shares-its-tasks-application-type.md)
- [Every enabled tool needs a ToolPropertyView for the content type, or the Organizer crashes on selection](every-enabled-tool-needs-a-tool-property-view.md)
- [A GROMACS topology's local includes (min.ff/...) are collected on attach and staged flat as folder__SLASH__file (#260)](gromacs-includes-in-folders-travel-flat.md)
- [GROMACS run settings (defines, residue-name groups, barostat type, extra .mdp lines): model, md.gmxtask, ai.gromacs, and the index file written at launch](gromacs-run-settings-travel-md-gmxtask-ai-launchpp-gensub.md)
- [GROMACS Run control page (#1483): a view of the task model through md.gmxtask; only changed keys go back](gromacs-run-control-page-is-a-view-of-the-model-1483.md)
- [An embedded DetailsPanel sets its host's sizer itself: never add it to the host's sizer again](embedded-detailspanel-owns-its-hosts-sizer.md)
- [Beads (#1202): a dummy atom with a type; isDummy(), and bonds that survive deleteAllBonds](beads-are-dummy-atoms-with-a-type-1202.md)
- [Excluded nodes (#1401): excludeNodes in CONFIG, checked twice, joined to an own --exclude](excluded-nodes-slurm-1401.md)
- [Configuration file: new settings under moreSettings, version stays 3](configuration-file-fields.md)
- [GPUs (#526): queue .Q keys, launch_gpus, gensub -G/-g/-U, GROMACSGpu program and modules](gromacs-gpus-travel-queue-launchdata-gensub-526.md)
- [grompp 2025.2: C-rescale does not support anisotropic coupling, Berendsen draws a warning, atom-name mismatches are warnings](grompp-2025-takes-every-barostat-pair-except-c-rescale-anisotropic.md)
- [GROMACS periodic-molecules is a tri-state in the Interaction model, on by default only for a molecule bonded across the cell (#262, #564)](gromacs-periodic-molecules-follows-the-structure-cell.md)
- [GROMACS filesToTransfer reach the job store's tmp dir but are stored only when JobStore names them; gmx energy's menu exits 1; no element selections (#877)](gromacs-files-to-transfer-are-not-stored-unless-named.md)
- [EDML control file](edml-control-file.md)
- [`scripts/codereg`](scripts-codereg.md)
- [`scripts/parsers`](scripts-parsers.md)
- [`scripts/gensub`](scripts-gensub.md)
- [`[PROGRESS]` entries in a `.desc`: job progress, not properties (#284)](progress-parse-type-284.md)
- [What the Progress box shows per code and run type (#970)](progress-by-code-and-run-type-970.md)
- [xtb (xTB) is registered like MOPAC/CP2K: a one-file deck split by gensub, geometries appended to the output, orbitals, charges, vibrations and import of outside runs (#362)](xtb-code-registration-stage-1-362.md)
- [CREST is registered like xtb: a two-part deck split by gensub, the ensemble appended to the output, relative energies as CONFREL (#682)](crest-code-registration-stage-1-682.md)
- [The final frame of an ensemble is its lowest member, not the last frame: use ScanPoint::finalFrame](final-frame-of-an-ensemble-is-the-lowest-member.md)
- [Whether a basis set is needed can depend on a theory detail, not on the theory alone](methods-with-their-own-basis-set.md)
- [ORCA GOAT: gensub finds xtb and appends the ensemble, the lowest conformer last; stored like CREST's (#1533)](orca-goat-conformer-search-1533.md)
- [CREST host and guest (#1469): the split is ecce-docksplit's, the parts are relaxed in gensub, and CREST 3.0.2 cannot hold the host](crest-host-guest-1469.md)
- [xtb and a lone ion beside a rigid cluster (#643): $fix never moves it, --chrg gives it charge 0](xtb-lone-ion-beside-rigid-cluster-643.md)
- [Code pack: zip layout, manifest.json (preview format), search path and ecce-pack exit codes (#475)](code-pack-manifest-format-475.md)
- [Packs that come with ECCE: one list, a read-only layer in the install, only a newer copy replaces one (#475)](packs-that-come-with-ecce-475.md)
- [Packs to download: build/packs/downloads is the release's assets, ecce-pack's default index points there (#475)](packs-to-download-475.md)
- [Hand-installed packs are offered at once, shipped ones wait for a tick; a system pack must be readable by every account (#475)](hand-installed-packs-offered-475.md)
- [Upgrade from 9.7.0, before the code packs, and going back: what is compared, what 9.7.0 cannot read](upgrade-from-9-7-and-back.md)
- [The place of a code in ECCE's lists is its <ListPlace>, not a name in C++ (#475)](place-of-a-code-in-the-lists-475.md)
- [A pack that grows: new LAMMPS theories live in the LAMMPS pack; potential files are named in the manifest, never carried (#475, #1177)](code-pack-growing-lammps-475.md)
- [The Builder's Refine runs a quick optimiser a pack declares in its <CodeEntry>: stand-in filter, argv[0], discard on change, scratch folder (#1616)](quick-optimiser-a-pack-offers-1616.md)
- [The shared docking layer (#682, #455): receptor/ligand split in the .param, a pose ensemble as GEOMTRACE + POSESCORE, best-N through ScanPoint](docking-layer-receptor-ligand-pose-ensemble-682.md)
- [LAMMPS: a one-file deck with the atoms after quit, settings in fixed units, a pack only (#1171, #1173)](lammps-code-registration-1171.md)
- [LAMMPS with ClayFF and MINFF: converted from the GROMACS topology; atomipy types water hydrogens as hydroxyl (#1172)](lammps-clayff-minff-from-the-gromacs-topology-1172.md)
- [One force field description for GROMACS and LAMMPS: read from `grompp -pp`, 1-4 terms, what is refused (#1482)](shared-force-field-description-gromacs-lammps-1482.md)
- [LAMMPS results: the GROMACS keys and units, the unit style in a side file, a thinned dump (#1174, #1175)](lammps-results-in-the-gromacs-units-1174.md)
- [LAMMPS theory Molecular: whose cutoffs, and what a continued run keeps (#1482, #1483)](lammps-cutoffs-of-a-prepared-system-1482.md)
- [How a code offers its trajectory to the shared MD analyses; which GROMACS analyses still call gmx (#1484)](how-a-code-offers-its-trajectory-to-the-md-analyses-1484.md)
- [Chain size: one mdanalysis --chains for every code; chains without bonds are followed atom to atom (#1208)](chain-size-rg-end-to-end-1208.md)
- [Stages of an MD run: described once in md_stages.py; how the LAMMPS results tell them apart (#1483)](md-stages-shared-description-1483.md)
- [LAMMPS: atoms held fixed need their own integrator group, temperature and a cell that does not change (#1483)](lammps-held-atoms-1483.md)
- [Elastic constants: strained cells in the LAMMPS deck, one analysis in md_elastic.py (#1484)](elastic-constants-of-a-crystal-1484.md)
- [Thermal conductivity: heat-flux fluctuations or a temperature gradient; which potentials LAMMPS has a correct heat flux for (#1484)](thermal-conductivity-1484.md)
- [LAMMPS bead-spring melt: reduced values under their own keys, the launch stores the chains as the structure (#1207, #1202)](lammps-bead-spring-melt-1207.md)
- [ECCE-MD beads: units lj, chain and scatter, one term for pairs and FENE bonds (#1519)](ecce-md-beads-1519.md)
- [CP2K is registered like Quantum ESPRESSO: its own dialogs, the library scanned in ai.cp2k, the cell from the Builder, results through cp2k.desc (#329)](cp2k-code-registration-follows-qe.md)

### How a property gets from disk into the Properties menu

- [Most property keys are deliberately *not* panel triggers](most-property-keys-are-deliberately-not-panel.md)
- [The Energies panel groups its rows by a column of the properties file](energies-panel-groups-283.md)
- [QE molecular dynamics: the step vectors trail the printed positions by one step, and an md run always ends on the step limit](qe-md-step-vectors-trail-the-positions-by-one-step.md)
- [QE molecular dynamics: FRAMETIME is stashed at the time line and published by qe.geomtrace; a .desc entry cannot span the blocks that follow it](qe-md-frame-time-is-stashed-for-the-positions-block.md)
- [QE: species labels are not elements (Fe1, Fe2), and the moment per site is not a Mulliken population](qe-species-labels-and-site-moments-181.md)
- [QE before 7.1 ignores the HUBBARD card with a one-line warning and runs without U](qe-hubbard-card-is-ignored-by-pw-x-before-7-1.md)
- [The cutoff in the head of a .UPF file is not the tested one (#349)](qe-upf-head-is-not-the-tested-cutoff-349.md)
- [QE dispersion (vdw_corr): one output label per method, all read into EDISP](qe-dispersion-correction-prints-a-different-label-per-method.md)
- [Per-atom charge schemes: one parser helper, one panel class](atomic-charge-schemes-share-one-panel-class.md)
- [Bond orders: BONDORDER is a table on TablePanel; ORCA and Gaussian 16 read the whole output for the distances](bond-orders-576.md)
- [ECCE-QM extra charge sets: input keyword, output blocks, three ECCE keys](ecceqm-extra-charges-are-a-keyword.md)
- [ECCE-QM excited states (CIS, TDA): exchange of a density that is not symmetric, weights by label](ecceqm-excited-states-454.md)
- [ECCE-QM D3(BJ): C++ code, upstream data converted at build time, where it is wired](ecceqm-d3bj-dispersion-453.md)
- [ECCE-QM analytic RHF Hessian: libcint derivative sign, ordered-pair double counting, scope](ecceqm-analytic-hessian-conventions.md)
- [ECCE-QM core potentials in the analytic Hessian: which charge, which derivatives, what each check sees](ecceqm-ecp-second-derivatives.md)
- [ECCE-QM analytic RKS Hessian: moving grid, what it agrees with, which functionals](ecceqm-analytic-rks-hessian.md)
- [ECCE-QM: screen Fock derivatives with one density, not with a product of two](ecceqm-fock-derivative-screening.md)
- [ECCE-QM analytic UHF/UKS Hessian: spin channels, polarised fxc, why ROHF/ROKS stay numerical (#394)](ecceqm-analytic-uhf-uks-hessian.md)
- [ECCE-QM DFT grid: pruning by Bragg radius breaks gradients of short ionic bonds to Li/Na/Mg (#568)](ecceqm-grid-pruning-ionic-bonds-568.md)
- [ECCE-QM: the DFT gradient includes the grid's motion; the torque and the analytic Hessian do not follow from it (#1250)](ecceqm-grid-weight-derivatives-1250.md)
- [ECCE-QM analytic Hessian in CPCM (and D3): cavity terms included, assembly, agreement (#394)](ecceqm-analytic-cpcm-hessian.md)
- [A `.desc` bracket group's names are labels, not the stored key](labels-not-the-stored-key.md)
- [NWChem's `.desc` `Begin` patterns match the `ecce_print` trace file, not NWChem's stdout](nwchems-desc-begin-patterns-begin-end-task.md)
- [NWChem MP2 and coupled cluster: which module each theory uses, and why MP/CC decks once aborted (#297)](nwchem-mp2-and-coupled-cluster-297.md)
- [The one gotcha that has bitten this project repeatedly](the-one-gotcha-that-has-bitten-this.md)

### New-code checklist (gotchas found integrating ORCA, issue #38)

- [Don't trust `ai.<code>`'s own comments for the `.frag`/`.param`/ `.basis` format](dont-trust-ai-code-s-own-comments.md)
- [Keep `ResourceDescriptor.xml` and `ResourceDescriptorRxn.xml` in step](keep-resourcedescriptor-xml-and-resourcedescriptorrxn-xml-in.md)
- [`<DataFiles>` filenames need a distinctive extension](datafiles-filenames-need-a-distinctive-extension.md)
- [`<LaunchPreprocessor>` is required, unconditionally](launchpreprocessor-is-required-unconditionally.md)
- [ECCE-MD results: sites back to atoms by comments in the input, columns told by decimals, a stopped run (#1181)](ecce-md-results-1181.md)
- [MD energies and frames are written at different intervals: pair them by time (FRAMETIME), never by number (#1181)](md-frames-have-their-own-times-1181.md)
- [ECCE-PW as a code: settings, cutoffs from the elements, band path from the lattice, a pack that comes with ECCE (#1189)](ecce-pw-code-registration-1189.md)
- [ECCE-PW D3(BJ): one library with ECCE-QM, cutoffs of Quantum ESPRESSO, where it is wired](eccepw-d3bj-dispersion.md)
- [ECCE-PW vibrations: the grid error sits in each atom's block with itself](eccepw-vibrations-sum-rule.md) - why the sum rule is applied to the diagonal blocks, rotations of a molecule in a box
- [ECCE-PW: kernels_avx2.cpp must use no inline function of the standard library, Eigen or pocketfft (#1544)](eccepw-avx2-file-uses-no-std.md) - an AVX2 copy would reach older processors
- [ECCE-PW on a card: one iteration, one device](eccepw-card-one-iteration-one-device.md) - occupations and density after a failure, what counts as converged (#1544)
- [ECCE-PW: a relaxation fails when the forces are not the exact slope of the energy (#1544)](eccepw-energy-is-the-minimisers.md) - held atoms and the net force, bands with little charge
- [ECCE-PW examples (Al, Si, NaCl bands): made by make_pw_bands.py, stored by preparse.py; metals with fixed occupations (#1191)](ecce-pw-examples-1191.md)
- [ECCE-MD as a code: what can be set up, parameters from the recognised molecules, a pack that comes with ECCE (#1181)](ecce-md-code-registration-1181.md)
- [ECCE-MD class examples: made in src/md/examples, shipped as imports in General Chemistry (#1183)](ecce-md-examples-1183.md)
- [ECCE-SE is a built-in code from a pack: <BuiltInProgram>, ecce-qm's output format, and the optimiser both programs share (#1520)](ecce-se-built-in-code-1520.md)
- [ECCE-SE's conformer search: torsion starts, one thread per start, and what makes two structures one conformer (#1535)](ecce-se-conformer-search-1535.md)
- [ECCE-SE protonation sites: where the proton goes, what is dropped, and the charge of the result (#1585)](ecce-se-protonation-sites-1585.md)
- [ECCE-SE tautomers: protonate, then deprotonate; what counts as a tautomer and the atom order (#1586)](ecce-se-tautomers-1586.md)
- [ECCE-SE TS from two ends: the path holds the reacting bonds, it does not interpolate conformations (#1547)](ecce-se-ts-two-ends-holds-reacting-bonds.md)
- [ECCE-SE solvation shell: the input words, the growth and what the output holds (#1588)](ecce-se-solvation-shell-1588.md)
- [ECCE-SE ring conformers: which rings are puckered, how substituents follow, and how the starts are shared (#1587)](ecce-se-ring-conformers-1587.md)
- [ECCE-SE transition states, IRC and scans: ECCE-QM's library, ECCE-SE's own driver (#1547)](ecce-se-transition-states-1547.md)
- [ECCE-SE's solvent: ECCE-QM's CPCM cavity around GFN2's charges, dipoles and quadrupoles](ecce-se-solvent.md)
- [ECCE-QM is a bundled code: where it is wired, and the per-code flags it introduced](ecce-qm-is-a-bundled-code.md)
- [Native ecce-dialog engine (pilot): a .dlg per Details dialog, same wire protocol as the Python dialog](native-dialog-engine-pilot.md)
- [.dlg grammar and the engine behind it (src/wxgui/details, #411): lines, expressions, build time vs live rules, oracle](dlg-grammar.md)
- [`rdStandardGBS.py` accepts indented NameBasis lines and an optional `print`; do not re-fix the `*.expt` writers](rdstandardgbs-pms-namebasis-format-used-to-have.md)
- [No `CMakeLists.txt install()` changes needed, and no file in the built-in tree](no-cmakelists-txt-install-changes-needed.md)
- [An `.expt`'s `.param` keys and `.frag` attributes are read literally; a wrong key is dropped silently (#235)](expt-param-keys-are-read-literally.md)
- [An importer's setting reaches the calculation only through the fixed key list in `DavCalculation`; what an ECCE-QM import keeps (#1110)](ecceqm-import-keeps-the-run-setup-1110.md)
- [A spherical-only code must say `<SphericalOnly>` in its EDML, or its basis is recorded Cartesian (#239)](spherical-only-code-must-say-so-in-edml.md)

### Added from integrating MOPAC (issue #86) — the second code through

- [`scripts/gensub` needs the job step of each code: `<lccode>_job.py` in its pack](scripts-gensub-needs-a-sub-lccode-per.md)
- [Let the *code* dictate the input filename, not the checklist](let-the-code-dictate-the-input-filename.md)
- [Test the `.desc` against a molecule with degenerate vibrations](test-the-desc-against-a-molecule-with.md)
- [Run *every* runtype's output through the simulation, not just the richest one](run-every-runtypes-output-through-the-simulation.md)
- [XML comments may not contain `--`](xml-comments-may-not-contain.md)
- [The MO diagram needs the code's MO coefficients and basis, with their AO order verified, not its population analysis](the-mo-diagram-needs-the-codes-mo.md)
- [Keep `len(TEVEC) <= len(GEOMTRACE)`](keep-lentevec-lengeomtrace.md)
- [QE relax: positions are the next SCF's geometry; TEVEC published with them](qe-relax-positions-are-the-next-scf-geometry-1003.md)
- [A `.desc` parse-type's `Begin` value is also its hash key, AND its match priority](a-desc-parse-types-begin-value-is.md)
- [A Begin line that lies inside another entry's block never starts a block; replay the .desc to see it](a-begin-line-inside-another-block-never-fires-1540.md)
- [`End`-line starvation: an `End` that lands on another entry's `Begin` line makes that entry unable to EVER fire](end-line-starvation-an-end-that-lands.md)
- [An `End` the code prints only sometimes leaves the block open: every later property is lost, progress still works (#491)](an-end-the-code-prints-only-sometimes.md)
- [A `.desc` entry's `Skip=N` counts the `Begin`-matching line itself](a-desc-entrys-skip-n-counts-the.md)

### The input checker (`scripts/parsers/verifyinput`, #148)

- [It checks the SHAPE of a deck and must never check a keyword](it-checks-the-shape-of-a-deck.md)
- [Gaussian ships `testrt`, its own route-card parser — use it in `tests/verify`, never in the shipped script](gaussian-ships-testrt-its-own-route-card.md)
- [The checker's vocabulary needs the words a generator passes through, not only its literals](the-vocabulary-needs-the-words-a-generator-passes-through.md)
- [g16 started without GAUSS_EXEDIR crashes before it reads the deck: tests set it, the job script already does](g16-needs-gauss-exedir-in-tests.md)
- [Check what is INSIDE a section, not only that it exists](check-what-is-inside-a-section-not.md)
- [Charge/multiplicity/electron parity is the one "forbidden combination" that needs no knowledge of any code](charge-multiplicity-electron-parity-is-the-one.md)
- [A hand edit is the case the checker most needs to see and the one it missed](a-hand-edit-is-the-case-the.md)
- [A "row of primitives" check must be anchored](a-row-of-primitives-check-must-be.md)
- [`execout()` returns false on that exit status](execout-returns-false-on-that-exit-status.md)
- [An empty finding list leaves the checker's lamp blank, not green](blank-not-green.md)
- [Do not move the checker's automatic run into `enableLaunch()`/`enableAllFields()`](do-not-move-the-automatic-run-into.md)

### Pitfalls found more than once (check for siblings)

- [A parser byte test that globs fixtures/<code>/*.out changes when anyone adds a fixture](parser-byte-tests-glob-every-fixture.md)
- [Verify keywords, basis names and output formats by running the code, not by reading its manual](verify-by-running-the-code.md)
- [A code's theory NAME must not equal its CATEGORY](a-codes-theory-name-must-not-equal.md)
- [CalcEd used to discard the input generator's error message](calced-used-to-discard-the-input-generators.md)
- [A generator's fact line reaches the Calculation Editor's notes: ai.<code> fact: text (#395)](generator-facts-in-the-notes-395.md)
- [A parser with nothing able to request its input is dead code, and the suite will not tell you](a-parser-with-nothing-able-to-request.md)
- [ORCA double hybrids pass the input check and need a `<basis>/C` auxiliary basis to run](the-code-accepted-the-keyword-is-not.md)
- [`ai.<code>`'s template engine silently swallows `die()`](ai-code-s-template-engine-silently-swallows.md)
- [Never point an `ai.<code>` script's `-t` at the repo's own template](never-point-an-ai-code-scripts-t.md)
- [Codereg dialogs are never told which elements the structure contains](codereg-dialogs-are-never-told-which-elements.md)
- [CalcEd's own ES.Theory.UseSymmetry key is lost whenever p_GUIValues is replaced](calced-owns-use-symmetry-key.md)
- [CalcEd: MODIFIED after opening is not an edit; ask before closing only on hasUnsavedEdits()](calced-modified-on-opening-is-not-an-edit-1291.md)
- [ORCA final orbitals as the next job's guess (#75): five silent traps on the way from the .gbw to MORead](orca-final-orbitals-as-the-next-jobs-guess-75.md)
- [Gaussian 16 final orbitals as the next job's guess (#407): the checkpoint travels as guess.chkin with %OldChk](g16-final-orbitals-checkpoint-as-guess-407.md)
- [genmol is handed the whole molecule after the Builder's Find, and must return it unchanged](genmol-is-handed-the-whole-molecule.md)
- [The Fortran symmetry helpers: how ECCE calls them, and which parts of their output are contract (#422)](symmetry-helpers-interface.md)
- [Gaussian 16 reads the order in PG= as two digits: PG=D6H runs in D2h, PG=D06H in D6h (#1489)](gaussian-pg-needs-two-digits.md)
- [A dialog's choice string must match the generator's expected string EXACTLY, or selecting it silently emits nothing](a-dialogs-choice-string-must-match-the.md)
- [The basis-set writers decide *how* a basis reaches the deck, and every bug in them is silent](the-basis-set-writers-decide-how-a.md)
- [A stored calculation keeps its ECP: old ones are one l too high, and a missing `ul` does not prove it (#1487)](a-stored-ecp-can-be-one-l-too-high-1487.md)
- [cc-pVnZ-PP for iodine is the 2003 version; NWChem's library, ORCA and the BSE have that of 2006 (#1487)](cc-pvnz-pp-iodine-is-the-2003-version-1487.md)
- [A Gaussian basis keyword is selectable only if the library has an entry; tools/basissets/g16_basis_dump.py makes one from the keyword](a-gaussian-basis-keyword-needs-a-library-entry.md)
- [A basis set for one atom needs its own centre name in the dump, or the whole element gets it](a-single-atoms-basis-set-is-named-by-position.md)
- [A stored basis set can be missing part of an aggregate; it is repaired when read, and copying a calculation copies the damage (#265)](a-stored-basis-can-be-missing-an-aggregate-part.md)
- [A combo whose default is a bare integer opens BLANK when the list is built conditionally](a-combo-whose-default-is-a-bare.md)
- [A details dialog also runs without a window (NO_GUIValues): no event loop, no timers](details-dialog-values-only-run.md)
- [NWChem aborts on three offered functionals and rejects its documented dispersion spellings](verify-a-codes-keyword-list-by-running.md)
- [CP2K 2025.1: a trajectory to the output is FILENAME __STD_OUT__ (not =__STD_OUT__), an unconverged SCF aborts the run, OT line-search rows have no energy change, and three more](cp2k-output-and-input-facts.md)
- [CP2K PDOS NLUMO above basis functions minus occupied orbitals aborts the run after a converged SCF](cp2k-pdos-nlumo-beyond-the-basis.md)
- [Retired codes are not maintained; dialog generator probes still cover them](retired-codes-are-not-maintained-and-the.md)
- [Dialog mappings need behavioral probes and active panel contexts](dialog-generator-probes.md)
- [A `.desc` entry's `Begin` wording can silently stop matching between versions of the same code](a-desc-entrys-begin-wording-can-silently.md)
- [`eccejobmonitor`'s "enable all parse types" check is case-sensitive](eccejobmonitors-enable-all-parse-types-check-is.md)

### Memory fields: the #77 unit-label fix

- [The memory field's unit label comes from the dialog, never from stored GUIValues (#77)](live-verified-and-closed-2026-09-22.md)

### Machine configuration (CONFIG files)

- [`CONFIG.<machine>` is the site file, then the user file, merged per key (C++ and gensub alike)](config-machine-is-site-then-user-per-key.md)
- [`GENSUB_EXPLAIN=1 gensub` prints each CONFIG key's effective value and where it came from](gensub-explain-config-provenance.md)
- [`ConfigFile` reads and writes `CONFIG.<m>`; `MachineConfigDraft` is what Register Machines edits](configfile-writer-and-draft.md)
- [The csh-to-sh rules exist twice: `ecce_cshtosh.py` (ecce-csh2sh) and `CshToSh.pm` (gensub)](csh-rules-live-in-two-languages.md)
- [Register Machines is a tabbed frame over a draft; `ECCE_MACHREG_SCRIPT` drives the real window](register-machines-frame-and-test-hook.md)
- [Register Machines asks the scheduler (discover, test) and previews the job script from the unsaved form](register-machines-queue-tools.md)
- [Queue defaults, the memory unit is MB, and the Launcher's Machine settings button](queue-defaults-and-launcher-machine-settings.md)
- [`ecce -admin -remote` saves on the central server over ssh (`ecce-site-admin`), publishes, then refreshes the client's copy](site-admin-from-a-client.md)
- [The Launcher lists a machine for a code when its Machines line lists the code or CONFIG gives it a path](launcher-machine-list-per-code.md)
- [Launcher: the simplified local form is for unqueued machines only, and Fit() cannot shrink the frame](launcher-local-form-and-fit.md)
- [`eccejobmonitor` polls every 2 s for a local job without a queue manager, 10 s otherwise](eccejobmonitor-poll-interval.md)
- [A parser script can be handed half a line: post mode delivers a final line with no newline](parser-scripts-must-survive-a-final-line-cut-short.md)
- [ORCA 6.1.1: no orca_scf next to orca (Find), and the Intel Mac build needs macOS 12.3](orca-6-companion-file-and-macos-minimum.md)
- [Example calculations ship as program outputs; File > Open Example Calculations imports a fresh copy (and MOPAC has an importer)](example-calculations-are-outputs-not-stored-calcs.md)
- [Example import copies a pre-parsed calculation; the parse is the fallback (#448)](example-import-copies-the-preparsed-calculation.md)
- [A copied example's thumbnail is Parameters/Thumbnail.jpeg: the top-up must ignore it there (#1434)](example-copy-thumbnail-is-in-parameters.md)
- [Example notes are keyed by calculation name; a repeated name takes the wrong note (#784)](example-notes-are-keyed-by-calc-name.md)
- [An example workflow step that failed to import was lost silently and stayed lost (#954)](example-workflow-step-lost-stays-lost-954.md)
- [A property stored with no values is an empty element; reading one used to end the app (#429)](an-empty-stored-property-element-crashed-its-reader.md)
- [The dummy atom X has no basis, no electrons, no formula entry - and each code numbers it differently](dummy-atom-x-is-not-an-element-and-each-code-numbers-it-differently.md)
- [Geometry constraints are edited in the Builder and stored with the calculation; the input uses them only for Geometry/GeoVib](geometry-constraints-are-edited-in-the-builder-and-stored-with-the-calculation.md)
- [Gaussian: describe ECCE's support for it; never publish a comparison of Gaussian with another program](what-may-be-published-about-gaussian.md)
- [GROMACS Prepare, capped ends: the number of 'None' in pdb2gmx's -ter menus differs, and a wrong answer hides the later menus](gromacs-prepare-capped-ends-and-ter-menus.md)
- [GROMACS Prepare, free ends: pdb2gmx knows O1/O2 and HT1 only at an end that a TER line follows](gromacs-prepare-free-end-names-need-a-ter-line.md)
- [GROMACS Prepare: gmx goes by file extension (.gmxpdb, .gmxtop are not read), every GROMOS force field draws a grompp warning, and the PDB must name its histidines](gromacs-prepare-gmx-goes-by-file-extension-and-gromos-warns.md)
- [Build > Solvate: added atoms need residues or dumpPDB drops them; HOH residues and CRYST1 let GROMACS Prepare skip gmx solvate](builder-solvate-residues-and-cryst1-1118.md)
- [GROMACS Prepare: what it settles in the PDB file before pdb2gmx (gaps, a chain cut by the cell ...) and what it only warns of](gromacs-prepare-what-it-settles-by-itself.md)
- [GROMACS Prepare on a computer without gmx: what runs where, and the size estimate of Verify](gromacs-prepare-without-gmx-1146.md)
- [GROMACS Prepare: "has water" is not "is solvated"; the rule, and why ions come from an index group](gromacs-prepare-crystal-waters.md)
- [GROMACS Prepare: how its outputs reach the next task (.gmxtop, .gro, posre.itp, topol_*.itp), and the places that treat a Prepare as NWChem's](gromacs-prepare-outputs-come-back-through-the-monitor-as-job-outputs.md)
- [GROMACS Prepare editor (gmxprepare): MDEdBase assumes an MDCompositeModel, and a tool listed in the wrong resource type opens beside NWChem's](gromacs-prepare-editor-borrows-mdedbase-but-not-its-model.md)
- [A .desc section's first name picks the script; a second script under the same first name replaces the first, silently](desc-first-name-picks-the-script.md)
- [GROMACS Prepare results: ECCE-PREPARE lines feed the Progress box and the properties; the property script is found by the first key and must print every key](gromacs-prepare-results-are-echo-lines-the-desc-reads-twice.md)
- [GROMACS Prepare, MINFF source: built on the client and staged as .gmxmin plus includes; a layer split over z tears; genion and ions.itp name ions differently](gromacs-prepare-minff-source-traps.md)
- [GROMACS Prepare: merged chains give one posre.itp; unmerged chains all restrain under POSRES (gensub adds POSRES_<id>); editconf -center needs -c](gromacs-prepare-per-chain-restraints-and-box-centre.md)
- [GROMACS Prepare, mineral source with ClayFF: build flags, hidden MINFF rows, defines live in topol.top](gromacs-prepare-clayff-source.md)
- [The Builder draws modes on the last GEOMTRACE step, so a code that reorients must deliver one (NWChem frequency-only runs did not)](geometry-and-normal-modes-share-the-codes-frame.md)
- [Minerals are typed by ecce_minerals.py, not atomipy: where the two differ on purpose, float32 and order of sums (#1167)](ecce-minerals-replaces-atomipy-1167.md)
- [Every release updates the bundled atomipy and min.ff](every-release-updates-bundled-atomipy-and-minff.md)
- [ClayFF for GROMACS: unit conversions, the cao/cah R0 misprint, where atomipy's clayff() disagrees with Table 1](clayff-gromacs-conversions-and-cao-cah.md)
- [Water already in a ClayFF input structure stays inside MIN: SPC terms in min.itp, atomipy's shifted angle list (#1470)](clayff-water-in-the-input-structure-1470.md)
- [Property value lines were cut at 2047 bytes, losing the rest of the batch (ECCE-QM MO crash above ~120 functions, ORCA above ~245)](property-value-lines-had-a-2048-byte-limit.md)
- [A GEOMTRACE block sized "N 3" instead of "1 N 3" is refused without a word (Psi4, #1052)](trace-property-size-needs-the-frame-count-1052.md)
- [Psi4 coupled cluster: the energy parts are Psi4 variables the input prints (#1613)](psi4-cc-parts-from-printed-variables-1613.md)
- [Psi4 excited states: import tdscf_excitations, save_jk, C1, end the desc block before TE (#1613)](psi4-tdscf-needs-c1-save-jk-and-an-end-line-1613.md)
- [def2-SVP on light elements showed as "Custom" for ECCE-QM: a removed ECP that covers nothing left its key behind](ecp-less-code-named-def2-basis-custom.md)
- [GROMACS Prepare, imported force fields: per-user library on the client, staged with the Prepare as <name>.ff__SLASH__<file>.gmxff inputs](gromacs-prepare-imported-force-fields.md)
- [ORCA IRC (#417): the structures are in <input>_IRC_Full_trj.xyz, one frame per summary row, TS included](orca-irc-structures-live-in-a-file-named-after-the-input.md)
- [ECCE-QM relaxed scans (#450): scan block, the rewritten scan_table (Frequency=last), scan_geometry per point, guess_mix for UHF](ecceqm-relaxed-scan-450.md)
- [ECCE-QM transition-state search (#452): runtype ts, P-RFO with mode following, run type name, why QST/NEB-TS are not used](ecceqm-ts-452.md)
- [TS Search atom mapping (#464): computed from the picks on open and on every pick, not only by a modified, ready Save](ts-mapping-is-computed-from-the-picks-not-by-save.md)
- [TS Search warnings (#468): end points at another level, and a straight path that cannot bend; Preopt_Ends](ts-warnings-levels-and-straight-path-468.md)
- [TD-DFT options (#383): ORCA has no triplets-only switch, c vs 2c^2 weights, vocabulary rebuild](tddft-options-orca-triplets-and-weights-383.md)
- [ORCA %tddft: other run types follow IRoot; FINAL SINGLE POINT ENERGY is the excited state's](orca-tddft-follows-iroot-and-its-energy.md)
- [NWChem final orbitals as the next job's guess (#407)](nwchem-final-orbitals-movecs-as-guess-407.md) — nwchem.movecs kept; guess.movecsin; same basis only
- [ECCE-QM final orbitals as guess (#407)](ecceqm-final-orbitals-as-guess-407.md)
- [ECCE-QM ROHF/ROKS on O, F, S, Cl, Ti never converged: aufbau swapped the doubly and singly occupied members of a degenerate shell (#790)](ecceqm-rohf-degenerate-shell-mom-790.md)
- [ECCE-QM implicit solvent (CPCM): model, keywords, run types, analytic gradient, EPCM vs ESOLV, validation against ORCA](ecceqm-cpcm-solvent.md)
- [ECCE-QM IRC (#452 stage 2): Gonzalez-Schlegel, panel keys, oracle](ecceqm-irc-452.md)
- [Example sets and topics are folders plus set.txt; tree Examples/<Set>/<Topic>/<calc>](example-sets-and-topics-are-data.md) — adding an example is data-only; version 9 upgrade
- [A flat example project kept at the layout change is the user's](kept-flat-example-project-is-the-users.md) — removeOldExamples sweeps marks <= 8 only
- [File= properties (GEOMTRACE, MDMSD) are stored last; a long GROMACS log delays them by minutes (#544)](file-parse-properties-are-stored-last.md)
- [File= entries on the standard output, for imports](file-entries-on-the-standard-output-for-imports.md) — the .edml's primary name is replaced by the imported output; other names are looked for beside it
- [Batch=yes: many blocks of a long log in one script run (#545)](batch-yes-blocks-stored-together-545.md)
- [Allocation profiles (#541): Default is the MachPrefs line, the rest are in MachProfiles, each calculation stores its own](allocation-profiles-541.md)
- [results.h5: internal results format (format_version 1), canonical AO order, converters, gates](results-h5-format.md) — layout, units, why the AO order is not the viewer's per-code order
- [results.h5 written from the Props at the end of the job store; the views switch in one place](results-h5-written-from-props.md) — where it hooks in, checks, `ResultsFromCalc::stored`, what is not switched
- [A wrong unit label keeps a trace out of results.h5 (#946)](a-wrong-unit-label-keeps-a-trace-out-of-results-h5-946.md) — views ignore GEOMTRACE/IRCGEOM units, `toBohr` does not; `parsers_g16_units`
- [G16 traces: one structure per energy point (#947)](g16-irc-and-opt-traces-line-up-with-energies-947.md) — IRC TS frame added, signed-zero repeats, TS-search TEVEC; `parsers_g16_trace_align`
- [ORCA IRC points and structures live (#949)](orca-irc-points-arrive-live-949.md) — frames from the followed _F/_B trajectories; vectors in run order once frames come
- [Follow=yes: the monitor reads a File= entry as it grows (#949)](monitor-follows-growing-files-949.md) — #ECCE-FOLLOW header with byte offset; live only
- [All umbrella windows in one job: gromacs.gmxwin, per-window state files and Join= (#1506)](umbrella-windows-in-one-job-1506.md) — Join= in a .desc; 302 told to stop against 302 crash; binary inputs
- [Frames of a running MD job: live file, Follow=yes, Replace=yes (#752)](live-trajectory-frames-752.md) — the end trajectory replaces the live frames; no awk sprintf of a frame
- [Release=: a last block delivered before the frequencies (#602)](release-delivers-last-blocks-before-the-frequencies-602.md) — ORCA and G16 Opt+Freq; live only, sent again at the end
- [SCF iterations per step: side files (#706)](scf-history-side-files-706.md)
- [G16 IRC points live in run order (#948)](g16-irc-points-arrive-live-in-run-order-948.md) — PropTS* append, PropVector replace; views/results.h5 sort by coordinate and fit the TS
- [NWChem eprint MO coefficients have 3 decimals; results.h5 reads nwchem.movecs](nwchem-eprint-coefficients-have-three-decimals.md) — why NWChem orbitals failed tr(PS) (#944) and when the movecs is used
- [ORCA's built-in cc-pVXZ is segmented, ECCE stores the general contraction](orca-library-basis-is-segmented-not-eccees-general-contraction.md) — why ORCA cc-pVXZ results.h5 fail their check (#942)
- [The ML potential code (MLP): Python as the program, runner inlined by gensub, VERSION in .ecce-meta (#728)](ml-potential-code-registration-stage-1-728.md)
- [MLP (MACE) stage 2A: Set up builds the environment detached with the model cache inside; Vibration lists projected rigid modes first at 0 (#728)](mlp-stage-2a-setup-and-vibration-728.md)
- [ECCE-ML: MACE without PyTorch inside ecce-mlp-driver; <BuiltInProgram when=...> for a code with ECCE's own or a registered program (#955)](ecce-ml-in-the-driver-955.md)
- [MLP site screening: ecce-sites (own space-group finder, voids, vacancy pairs), Series reads Lattice= from xyz, results as an ensemble (#728)](mlp-site-screening-728.md)
- [AutoDock Vina: registered like CREST on the docking layer; the structure is the auxiliary input vina.vinafrag, the atom lists are ranges in the config (#455)](vina-code-registration-stage-1-455.md)
- [xTB "Conformer search (simple)": ecce-confsearch inlined by gensub, ensemble in CREST frame format (#682)](xtb-simple-conformer-search-682.md)
- [A code's spherical MOOrdering stops below the basis's highest shell: empty functions, every orbital view refuses (ORCA g, #861)](angular-table-below-the-basis-highest-shell-861.md)
- [Gaussian re-contracts general contractions that share primitives: fort.7 is in its basis, not the one ECCE wrote (#863)](gaussian-recontracts-shared-primitive-contractions-863.md)
- [Gaussian holds a value only on a line of its own](gaussian-holds-a-value-only-on-a-line-of-its-own.md)
- [Held values are compared with the final structure in the job store, for every code](held-values-are-checked-in-the-job-store-1514.md)
- [NWChem reads zcoord constants and then ignores them: autosym, noautoz, Stepper, a linear molecule](nwchem-lets-go-of-held-values-in-four-ways.md)
- [Starting structure = GEOMTRACE step 0, not chemsys.mvm; structures compared by distances (#874)](stored-structure-of-a-run-calc-can-be-its-final-874.md) — link proposals when several calculations become a workflow
- [H2 curves (#858): ORCA has no rigid scan, GuessMix per point, closed-shell CCSD gradients; Fit Morse = ecce-morse --json](h2-curves-morse-fit-and-orca-scan-facts-858.md)
- [ORCA RI summaries need legacy keys and effective output settings (#894)](orca-ri-summary-follows-input-and-output.md)
- [MOPAC and CP2K final orbitals: density staging and restart retention (#407)](mopac-cp2k-final-orbitals-407.md)

- [ORCA scan point orbitals: select converged final evaluations, not optimizer iterations (#549)](orca-scan-point-orbitals-549.md)
- [Without Print[P_OrbEn] 2 ORCA labels only ten virtuals: short ORBSYM, no labels anywhere (#981)](orca-orbital-energies-truncated-gives-short-orbsym-981.md)
- [Gaussian 16 scan orbitals need Pop=Always](g16-scan-point-orbitals-need-pop-always-549.md) — per-point MOs from the log; scangeom pipes to scanmos (one File= type per file)
- [Gaussian 16 counterpoise leaves out NBO (#1574)](g16-counterpoise-leaves-out-nbo-1574.md) — NBO on ghost-atom fragments stops l607; checker accepts per-fragment charge pairs and (Fragment=n)

- [QE final-density guess: two .save members in a flat archive (#407)](qe-final-density-407.md)
- [Gaussian 16 final orbitals without the checkpoint (#690)](g16-final-orbitals-from-results-h5-690.md)
- [GROMACS umbrella sampling: windows are rate-0 copies made with createChild + addMemberAsTarget; WHAM reads tpr + pullf (#762)](gromacs-umbrella-windows-are-rate-zero-copies-and-wham-needs-pullf.md)
- [Whether a hand-made step was set up cannot be told: warn, do not leave it out (#564)](workflow-step-not-set-up-564.md)
- [A workflow step may store no theory: no deck, no crash (#950)](workflow-step-without-theory-950.md)
- [Auto-run: the tick arms, Launch Ready Steps starts; no editor opens by itself (#926)](workflow-autorun-armed-by-tick-started-by-launch-926.md)
- [Workflow autorun tests wait for replies: reused X11 window IDs exhausted the test budget (#1081)](workflow-autorun-test-waits-for-replies-1081.md)
- [A Save starts at most two shell commands: file work in process (#940)](save-starts-two-processes-940.md)
- [The Vina search box in the viewer and the Poses panel for docking](vina-box-and-poses-455.md) - picking and drawing the box, the pose panel without a Boltzmann population, pocket view (#455).
- [The Poses panel's cost is per pose selection, not per open](poses-panel-cost-on-a-protein-966.md) - measured ms per part on a 4673-atom receptor; the pocket restyle is what costs, and it is skipped when the shown set does not change (#966).
- [The docking examples' stored/ copy is a launched run; preparse.py must not touch it (#1348)](docking-examples-stored-is-a-launched-run-1348.md) - regenerate with redo_docking.py.
- [Vina's automatic ligand skips water and ions and is reported (#962)](vina-automatic-ligand-skips-water-and-ions-962.md) - dockSplit rules, pdb_list columns, warning channel.
- [verifyinput judged a Vina deck by the generic atom count (#963)](verifyinput-counted-zero-atoms-in-a-vina-deck-963.md) - skip for Vina, ligand/receptor list coverage check.
- [NPA: core orthogonalised apart from the valence minimal basis](npa-core-orthogonalised-apart.md) — ecce-npa vs NBO 7; ECP cores inferred; route-card basis gives no results.h5 (#1054)
- [A machine's QE pseudopotential directory goes into pseudo_dir at launch (#989)](qe-machine-pseudo-dir-989.md) - CONFIG key, postParams, launch-time missing-file check over the existing login.
- [ECCE-QM ghost centres (#1091)](ecceqm-ghost-centres-1091.md) - `ghost` geometry column, Z = 0 + basis_Z(), grid includes ghosts, energy only.
- [ECCE-QM: fast DFT grid (#1473)](ecceqm-grid-speed-1473.md) - AVX2 loops in one file without inline headers, small first grid only where it cannot change the state, CPHF in one subspace.
- [ECCE-QM free atoms (#797)](ecceqm-free-atoms-797.md) - orbitals of fixed parity, all valence occupations started; why the ordinary SCF drifts, why 4s-3d mixtures need a downhill search and a threefold axis.
- [ECCE-QM second SCF start (#1476)](ecceqm-second-start-1476.md) - at a small gap, from atoms only: the pair turned by 45 degrees, the lower energy kept; limits, their evidence, paths.
- [ECCE-QM density fitting (#1472)](ecceqm-density-fitting-1472.md) - one fitted energy from SCF to CPHF, which fitting sets, where the option travels, no mixing with exact energies.
- [ECCE-QM refuses basis sets made for X2C/ZORA/DKH](ecceqm-refuses-relativistic-basis-sets.md) - the library offers them to every code; a generator warning, judged by the set name.
- [ECCE-QM MP2 (#1570)](ecceqm-mp2-1570.md) - energies only (refused before the SCF otherwise), frozen core minus ECP, ghosts freeze nothing, RI sets apart from the JK sets, energy_total is the MP2 total.
- [ECCE-QM range-separated hybrids (#563)](ecceqm-range-separated-563.md) - `exx` is only the short-range share, the sign convention of libxc, which LC-wPBE and why.
- [ECCE-QM meta-GGAs (#1570)](ecceqm-meta-gga-1570.md) - tau only in energy and gradient (no kernel), the libxc family test, `r2scan` vs the `r` prefix, 150 radial points.
- [ECCE-QM exchange and correlation apart (#1570)](ecceqm-xc-parts-1570.md) - parts through the parent functional (omega of CAM/LC parts), wB97X has no split, exact exchange at weight 1 from the final orbitals.
- [Counterpoise job and properties](counterpoise-job-and-properties-1091.md): one input, split by gensub, block parsed by counterpoise.parse (#1091)
- [GROMACS Prepare, Mineral from the Builder (#1140)](gromacs-prepare-mineral-from-builder-1140.md) - `minff_topology.py system`, MIN/ions/SOL order, no water layer, genion only for a charge.
- [GROMACS NPT on a mineral stack: compressibility (#1140)](gromacs-npt-mineral-compressibility-1140.md) - water's value makes C-rescale oscillate and mdrun segfault; default 2e-6 /bar with PeriodicMolecules.
- [A structure change must not reset Theory Details values](structure-change-keeps-theory-values-1379.md) — Builder save wiped D3BJ/grid at the next editor save (#1379)
- [A Builder save that only moves atoms keeps the calculation Ready](builder-save-keeps-ready-1580.md) — same atoms, charge, spin: deck rewritten at save, runtype details kept (#1580)
- [A molecule stored from an XYZ has no residues, so Poses said "0 of 0 contacting" for every Docking example (#1414)](example-molecules-made-from-xyz-have-no-residues-1414.md) - regenerate with `redo_docking.py structure`; atom order and alternate locations must come back unchanged.
- [QE density of states by element: levels and projections in one block, k-point count of spin down, table columns (#704)](qe-density-of-states-by-element-704.md)
- [QE band structure: two pw.x inputs in one file, split at `! ecce-bands`; qe.desc blocks must not overlap (#153)](qe-band-structure-two-runs-in-one-input-153.md)
- [A GROMACS Martini run is shown as beads (#1201)](martini-run-shown-as-beads-1201.md) - ECCE-BEADS mark, gmx_beads.py, MdTask stores chemsys.mvm as `.beads`; atoms path unchanged.
- [GROMACS run settings that follow the force field (#1507)](gromacs-settings-follow-the-force-field-1507.md) - one table, two families used; the two comparisons of Verify; AllBonds beside UseSHAKE; an extra .mdp line shown in the field it replaces.
- [The PME grid in an MD task is NWChem's; GROMACS inputs never carry it](gromacs-pme-grid-is-grompps-choice-1527.md)
- [GROMACS Prepare SOURCE=built and the ; ECCE-RUN lines (#1204)](gromacs-prepare-built-source-and-run-lines-1204.md) - a finished system from a pack, its settings in the topology; what grompp does not catch.
- [gmx solvate puts water between the ions of a salt crystal (#543)](gmx-solvate-fills-a-salt-crystal-543.md) - the job script removes those whose O lies in the crystal.
- [An analysis from a pack: `<name>.mdanalysis` (#1205, #1208)](a-packs-own-md-analysis-mdanalysis-1205.md) - offered only if the run fits; ps on the command line, ns in the panel; why it can be missing without a message.
- [ORCA NEB-TS prints partial charges, the parser reads the TS block (#465)](orca-neb-ts-prints-and-parses-partial-charges-465.md) — checked with ORCA 6.1.1; options stay in NEB-TS.
- [Quantum ESPRESSO NEB (#182): neb.x beside pw.x, the path from <prefix>.path; ends in a crystal are never rotated](qe-neb-182.md)
- [GROMACS checks that need no GROMACS](gromacs-own-checks-are-one-script-for-verify-and-launch.md) - gmx_check.py, for Verify and Launch
- [LAMMPS machine-learned potentials: SNAP needs its ZBL part, and what each LAMMPS can run (#1177)](lammps-machine-learned-potentials-1177.md)
- [Reading GROMACS energy files (.edr) without gmx (#1146)](gromacs-energy-files-are-read-by-mdanalysis-1146.md) - precision, versions, whose averages, blocks
- [Several chains and the periodic box; what needs gmx (#1146)](chains-of-a-protein-and-the-periodic-box-1146.md) - gmx gyrate/rms leave each chain in its written image; a pulled chain near half the box
- [GFN2-xTB constants and conventions the paper leaves out](gfn2-xtb-constants-the-paper-leaves-out.md)
- [ecce-contacts and the Contacts panel: one set of rules in C++, the Python module compared byte for byte (#693)](ecce-contacts-coordination-patterns-693-708.md)
- [ECCE-QM refine_energy/refine_opt: each member is a full run into a buffer, only the lowest is kept (#1590)](ecce-qm-refine-runs-members-into-buffers.md) - conformer_table with source_rank, refine_failed, .member temp files
- [ECCE-QM Refine Ensemble reads its members from the staged ensemble.xyz (#1590)](ecce-qm-refine-ensemble-xyz-1590.md)
- [A stored calculation without THERMOSIGMA gets sigma = 1: G and reaction delta G off by RT ln sigma (#1512)](stored-examples-need-thermosigma-1512.md)
- [ORCA TD-DFT: FINAL SINGLE POINT ENERGY is the excited state; orca.energy takes DE(CIS) off](orca-tddft-final-energy-is-the-excited-state.md)
