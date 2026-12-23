# Plan after 9.7.0 (no release dates: Andy sets them)

**D** = decided by Andy, **G** = my guess. Estimates are deliberately tight
(mine have run ~3x high). Compute rule (D): every ORCA/Gaussian/QM/MD run of
the project goes to **Kebnekaise, allocation hpc2ncourses2026-002, through
ECCE**; local hosts (nerdegg, niobium, beryllium by the desk schedule) only
build and run test suites.

## 9.8.0 goals
1. **Codes as packs, end to end** (#475, D: G09 first, then MOPAC). Not just a trial:
   ship the pack mechanism plus the G09 and MOPAC packs (G03/G98: lowest
   priority, D: only if they fall out of the G09 pack with near-zero work, else dropped), installable from a file and from a GitHub release index,
   with `ecce-pack install|remove|list` and a Codes... window. CI tests per
   #475's testing requirement on Linux, Windows and macOS.
2. **The spring course runs entirely in ECCE before the students arrive in February**
   (#564, D: HIGH priority, LOW token effort): one script creates and
   batch-submits every QM lab exercise (G16 and ORCA) and the GROMACS MD lab
   (GPU nodes) through `ecce-launch on=Kebnekaise`; a second script checks the
   results against goldens. Little chat, no agent; only failures get looked at.
3. **Reaction examples complete** (#1435 pt 2: keto-enol IRCs).
4. **No known release bugs**: garbled Launcher window (#1453), session_end
   remote-refused (fails on main), nerdegg portal leak, plus whatever Andy's
   9.7 test turns up.
5. **Goldens (D)** for every pack and every course calculation:
   - packs: the generated input per code and run type (`gensub_parity`
     goldens), the parsed properties of a stored output per code, and the
     pack's file list; the same goldens must pass with the code built in and as a pack;
   - course calcs: the stored output of each Kebnekaise run plus its parsed
     key numbers (energies, frequencies, barriers) with tolerances, checked by
     the result script and kept as a regression set like tests/teaching.

## Code packs: how they land (D: ALL packs ready before any pack release)
**D (Andy 15 Dec):** no long-lived branch. Everything merges to main in small steps
behind a CMake option `ECCE_CODE_PACKS` (default OFF): the search path and
the move of code-name cases out of C++ do not change behaviour and merge
directly; with the option OFF the packages still build every code in. CI runs a
second job with the option ON (all packs, pack tests, goldens). The release
that ships packs only flips the default, once every pack is green.

## Code packs: distribution through ECCE (proposal, G)
- **Codes... window** (Organizer > Tools): lists the packs in an index file
  (`packs-index.json`: name, version, minimum ECCE, size, SHA-256, URL)
  attached to each GitHub release; shows installed packs and their versions;
  Install / Update / Remove buttons. The same actions exist as `ecce-pack`.
- **Download + verify + install:** fetch the zip from the release assets over
  HTTPS, check its SHA-256 against the index (and the index's own signature,
  if we add one), check the manifest and paths, unpack into a temporary folder,
  then move it in place in one step; a failure leaves nothing half-installed.
- **Where:** per user by default, no admin rights on any OS: Linux
  `~/.local/share/ecce/packs`, macOS `~/Library/Application Support/ECCE/packs`,
  Windows `%LOCALAPPDATA%\ECCE\packs`. System-wide for all users (labs,
  central server): `ecce-pack install --system` as root/admin into
  `/opt/ecce/packs` (Linux), `/Library/Application Support/ECCE/packs` (macOS),
  `%ProgramData%\ECCE\packs` (Windows); the window offers it only when run
  with those rights. Precedence user > system > built in. On a central server
  the administrator installs system-wide so the job side finds the parsers.
- **Offline:** "Install from file..." takes a downloaded zip (same checks); the
  index can also be a local file or a site URL, for machines without GitHub access.
- **Updates:** the window compares installed versions with the index on demand
  (no background checks); a pack built for a newer ECCE is offered only after
  ECCE is updated. Updating keeps user settings; removing never touches calculations.
- **Content (D, licence):** a pack holds only ECCE's own files for a code
  (EDML, input writers, templates, parsers, dialogs, icons, help, examples).
  Never the program itself: no Gaussian (or other licensed) binaries, basis
  libraries under their licences, or anything from the vendor. The pack checker
  refuses executables that are not ECCE scripts.

## Code packs: test strategy for the flag-on build (D: machine-tested, and well)
Every test below runs in CI on each push to main, in a second job built with
`ECCE_CODE_PACKS=ON`; the flag-off job keeps running the existing suites
unchanged. Packs are built from the same commit; no test downloads from the network
(the index is served from a local folder or a fake HTTPS server).

| Case | Linux (Debian + Rocky) | Windows (CI + caesium) | macOS (CI + monterey) |
|------|------------------------|------------------------|-----------------------|
| No packs: starts, offers only ECCE-QM + NWChem, old calcs of every code still open and show properties | yes | yes | yes |
| Install each pack from a zip and from the index (user folder; site folder as admin) | yes | yes | yes |
| Per code: new calculation, generated input = golden, parse a stored output = golden properties | yes, all codes | all codes | all codes |
| Short real run where the code exists (ECCE-QM, MOPAC, xTB; ORCA/G16 on Kebnekaise; G09W on caesium) | yes | G09W | MOPAC/xTB |
| Remove: code no longer offered, its calcs still open, only that pack's folder deleted | yes | yes | yes |
| Upgrade: newer pack replaces older, user settings kept; downgrade refused or explicit | yes | yes | yes |
| Missing pack: a calc of an uninstalled code opens read-only with a message; Launch says which pack to install | yes | yes | yes |
| Corrupt / bad pack: truncated zip, wrong SHA-256, no manifest, manifest for a newer ECCE, path traversal (`../`) in the zip, duplicate code name: each refused with a message, nothing written | yes | yes | yes |
| Two packs + built-in code of the same name: defined precedence (user > site > install), tested | yes | yes | yes |
| Central server: job side finds the pack's parsers on the compute host (containers test, separate Unix accounts) | yes | - | - |
| Install/upgrade of the ECCE package itself keeps installed packs working | deb + rpm | MSI | dmg |

**Hooks for scripted testing (built in from stage 0, documented in AGENTS.md):**
- `ecce-pack install|update|remove|list|verify|paths ... --json`: one JSON object
  on stdout (result, pack, version, location, message), and fixed exit codes:
  0 ok, 1 usage, 2 network/download, 3 checksum or signature, 4 bad manifest or
  layout, 5 incompatible ECCE version, 6 permission, 7 conflict (same code twice), 8 not installed.
- `ecce-pack paths [--code NAME] --json`: the resolved file for every code
  part (EDML, ai.*, parsers, dialogs, icons) and which layer it came from
  (user, system, built in), so a test sees exactly what ECCE will load.
- `ECCE_PACK_INDEX` (URL or local file) and `ECCE_PACK_DIRS` (search path
  override) so tests use a local index and a temporary pack folder, never
  GitHub or the tester's real folders; `ECCE_PACK_NO_NETWORK=1` makes any
  download attempt an error.
- The Codes window's actions go through the same library calls as `ecce-pack`,
  and a hook (`packs install|remove|list|select NAME`, like the existing
  test hooks) drives the window headless, answering what it shows
  (rows, buttons enabled, message).
- `tests/packs/make_fixture.py`: builds packs from a code's real files:
  good, missing file, corrupt zip, wrong SHA-256, no manifest, newer ECCE
  required, path traversal, duplicate code, older/newer version for upgrade tests.
- A log per action in `~/.ECCE/logs/packs.log` (one line per step: fetch,
  verify, unpack, move, register; with the error), plus `--verbose` on stderr.

**Goldens, both ways:** every code's input and parse goldens run twice, with the code built in (flag OFF) and installed as a pack (flag ON); the outputs must be byte-identical. `gensub_parity`, `tests/teaching` and the course regression set run in both builds.

**Gate before the default is ever switched ON** (all must hold):
1. Every code of the base package has a pack, and every pack passes every row above on all three OSes.
2. Flag-ON CI green on main for 2 consecutive weeks of normal merges, with no test marked skipped or known-failing for pack reasons.
3. Full release round (W1-W6), `tests/teaching`, `central_server_test` and ctesti green in the flag-ON build on Linux, and the release round on caesium and monterey.
4. A test deb + MSI + dmg with packs, hand-checked by Andy once (install, remove, old calcs open).
5. A flag-OFF build from the same commit still passes everything, so switching back is one line.

## Lanes (D, Andy 15 Dec: the agent works on packs, I do the course runs and bugs)
| Lane | Work | Effort (G) | Host |
|------|------|------------|------|
| A (agent) | #475 stage 0 tests, then search path + manifest + CLI + gensub staging | 1.5 days | nerdegg/niobium builds |
| A | G09 pack (G03/G98 only if near-zero extra work), G09W on caesium usable over ssh by ECCE's job account, one real G09 run | 1 day | caesium for the run |
| A | MOPAC pack (35 src files, ~147 tests take the pack as a fixture) | 1.5 days | nerdegg |
| A | Codes... window, GitHub index with SHA-256, Windows/macOS CI | 1.5 days | CI, caesium, monterey |
| B (me) | #564 decks for all exercises, launch through ECCE; GROMACS lab set-up + GPU run | 1 day work, compute in background | **Kebnekaise** |
| B | ts-neb (ex. 1 Diels-Alder) from the new deb; `*_r2` Raman jobs 48847632/33 | check only | **Kebnekaise** |
| B | #1435 pt 2 keto-enol IRCs | 0.5 day + compute | **Kebnekaise** |
| C (me, between) | #1453 garbled Launcher; session_end remote-refused (central-server path: ask before changing broker/start-up); portal leak | 1 day total | nerdegg (containers) |
| C | #1451 wrap-up: reply to Matt, close #1424/#1448 | 1 h | - |

Calendar: no dates here; Andy sets them. B's calculations can run over the holidays.

## Matt (from his mail and PRs)
- #1452 server without client: **punted by Matt (D)**; not in 9.8.
- His compile-warning patches are merged (#1429); his machine-list refresh is
  merged (#1428, #1447); config profiles merged (#1387).
- He plans to make remote submission generic for non-remote sessions in the
  next release: his work; we review and gate.
- Garbled Launcher window (Andy, in the thread with Matt): filed as #1453.

Not ours (read only): docking is complete for 9.7 (ecce-vina); #1421 docking
thumbnail (deferred, ecce-vina); #1443 hydrogens not drawn (ecce-87).

## Decided (Andy, 15 Dec)
- D: the agent works on packs; I do the course runs (#564, low-token) and the bugs.
- D: the G09 files leave the main package when packs ship; G09 is then
  downloadable as a pack.
- D: #475 merges to main behind `ECCE_CODE_PACKS` (off by default); no long-lived branch.

## Waiting for Andy (not decided)
1. 9.8 dates (Andy sets them).
2. The Codes window and GitHub index in 9.8, or later.
