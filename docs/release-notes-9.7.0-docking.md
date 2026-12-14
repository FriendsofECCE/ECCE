<!-- The docking section of the 9.7.0 release notes, for ecce-90 to fold into
     docs/release-notes-9.7.0.md.  Written in the house style of 9.6.1: what
     changed, what it was before, and what the user will see. -->

## Docking

Docking set-up now says what the structure needs before the job runs, rather
than leaving it to be discovered in the results. Nothing here strips or adds
anything to a structure on the user's behalf: every check warns and none of
them blocks.

- **Set-up says what the receptor still carries** (#1442). The receptor read
  from a crystal structure usually keeps its waters and has no hydrogens at
  all, and nothing said so: the job ran, scored and returned poses that looked
  ordinary. A note under the pickers now names both, for each side separately.
  It is a statement about the structure, not an instruction -- crystal waters
  are sometimes the point of the experiment. Launch adds the polar hydrogens
  to the file it hands Vina, placed from the geometry alone and not saved, so
  adding them in the Builder is how to see and keep the ones that are used.
- **The other copy of the ligand is offered for removal** (#1444). A PDB of a
  dimer holds the ligand twice, and the second copy stayed in the receptor,
  where it blocks its own site. Set-up now asks. The rule is narrow on
  purpose: a candidate must be a **molecule of its own** -- its own connected
  component, by the same connectivity pass the split itself uses -- with the
  ligand's residue name and its exact atom count. A sugar bonded to the
  protein has the right name and size and is not a copy; it is no longer
  offered, and earlier builds would have taken it.
- **Open File... beside Receptor opens the receptor** (#1441). Both pickers
  ran the Ligand button's handler, so the receptor could not be chosen at all
  from that row.
- **Cancel leaves the project as it was** (#1416). Every Open File... stored a
  structure in the project whether or not the dialog was cancelled.

### The search box

- **The box is measured, at both ends** (#1411). Verify now reports a box
  larger than 27 000 A^3 -- the threshold Vina itself warns at, where the
  search is spread over the whole volume -- and a box with a side shorter than
  the ligand's own span, measured as the largest distance between two of its
  atoms, because the ligand is docked in every orientation and most of them
  will not fit. Nothing checked either before.
- **A box placed in the Builder survives the editor opening** (#1410).
- **File > Add Structure marks the box unplaced** (#1411). That path parks the
  added molecule clear of the receptor exactly as set-up does, so the automatic
  box follows it off the protein; until now the "box has not been placed"
  warning was skipped there entirely.
- **A box that holds no receptor is named** (#1423, #1296).

### Poses

- **A new calculation from a pose is of the ligand alone** (#1408). It set up
  a DFT optimisation of the whole complex -- receptor included -- which is not
  a calculation anyone wants and would not have finished.
- **The ligand comes from the run's own deck** (#1409). The stored
  `LIGAND_ATOMS` was ignored and the ligand re-derived by distance, so a pose
  could be reported against a different set of atoms than the one docked.
- **The panel no longer widens the left dock** (#1413); the Contacts column is
  fitted to its width with a count of the rest (#1418); the note under the
  table is readable lines rather than a run-on paragraph (#1417).
- **The shipped acetylcholinesterase-huprine example finds its contacts
  again** (#1414): it had been stored without the residues of its PDB complex,
  so no contact could be named.

### Decks and scripts

- **A repeated deck comment means the same to the job as to Verify** (#1446).
  A hand edit in Final Edit can leave two `#| LIGAND_ATOMS=` lines in a deck.
  The editor kept the last; the job script collected every one of them, so a
  deck was checked as one ligand and run as another, and the deck checker
  called it good either way because each reader only ever saw its own line.
  The last line now wins in both. The same fault made a repeated
  `#| FLEXIBLE_AMIDES=1` turn flexible amides **off** in the job, which was a
  wrong run rather than a wrong check. Verify now also names the repeat and
  says which value is used.
- **The three Vina scripts are Python** (#868, in part). `ai.vina`,
  `dock.poses` and `vina.launchpp` no longer need Perl on the client. This
  matters for the Windows client, which has no Perl. The rest of #868 --
  `eccejobmonitor` and the machine-registration scripts -- is not done and the
  ticket stays open.
- **PDBx/mmCIF is accepted** (#1415), which is the format the RCSB hands out
  by default.
- **A structure from Docking set-up is drawn with its bonds** (#1419). Both
  halves were stored without them, so a 4 700-atom receptor drew as bare
  crosses and the ligand as loose balls.
- **The note says why the ligand is parked beside the receptor** (#1420).
- `autodock-vina` is a Suggests rather than a Recommends, so installing the
  client no longer pulls it in unasked.

**Still open:** hydrogens added to a protein exist in the structure but are
not drawn in the viewer (#1443). The count and the formula are right and the
calculation is unaffected; what is wrong is the picture.
