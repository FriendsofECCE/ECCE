<!-- The docking part of the 9.7.0 hand-test round, for ecce-90 to fold into
     TEST-ecce.md.  Every step says what to look for, because most of these
     faults looked like ordinary output when they were wrong. -->

# 9.7.0 hand test: docking

Needs `vina` and `ecce-pdbqt` on the path, and `tests/dock/fixtures/1iep.pdb`
(imatinib bound to Abl kinase: 4710 atoms, 728 residues, 172 waters, 6
chlorides). Times are for a laptop; a docking run of this size is minutes,
not seconds.

## 1. Set-up tells you what the structure needs (#1441, #1442, #1444)

1. Organizer: **File > New > Docking Calculation**.
2. Press **Open File...** beside **Receptor** and choose `1iep.pdb`.
   - *Check:* the file lands in the **Receptor** picker, not the Ligand one
     (#1441 put it in the wrong row).
   - *Check:* a note appears naming the **crystal waters** and that the
     structure has **no hydrogens** (#1442). It must say this for the receptor
     and the ligand separately.
3. Accept the automatic split.
   - *Check:* 1IEP is a dimer, so you are asked whether to remove **the other
     copy of the ligand** (#1444). Answer **no** once and **yes** once, in two
     separate runs, and confirm the receptor atom count differs between them.
4. Press **Cancel** instead, on a fresh set-up.
   - *Check:* the project has **no new structure** in it (#1416). Look in the
     Organizer tree, not just the dialog.

**The trap:** a glycosylated structure (any PDB with NAG) must *not* offer the
sugar for removal even though its residue name and atom count can match the
ligand's. If it does, the #1444 rule has lost its connectivity test and a
covalently bound group is about to be deleted from the protein.

## 2. The structure is drawn properly (#1419, #1443)

5. Open the created calculation in the **Builder**.
   - *Check:* the receptor is drawn **with bonds** -- sticks between atoms,
     not a cloud of bare crosses (#1419).
   - *Known, not a regression:* scattered small **red crosses** are the 172
     water oxygens and the 6 chlorides. An atom with no bonds draws as a
     cross, and Add Hydrogens leaves both alone by design.
6. **Tools > Add Hydrogens**.
   - *Expect:* "Added 4372 hydrogens to 550 of 728 residues. No hydrogens
     added to: CL HOH." The atom count goes 4710 -> **9082**.
   - *Known open bug (#1443):* no hydrogens are **drawn**, though they are in
     the structure and the formula is right. Do not file this again; do report
     it if the **count** or the **formula** is wrong, which would be new.

## 3. The search box is checked (#1410, #1411, #1423)

7. In the Builder, place a box around the ligand, then open the **Calculation
   Editor**.
   - *Check:* the box you placed is still there (#1410). Before the fix the
     editor replaced it with an automatic one.
8. In the editor set the box size to **100** on each side and press **Verify**.
   - *Check:* a warning that the box is too large (over 27 000 A^3) (#1411).
9. Set the size to **6** on each side and Verify.
   - *Check:* a warning that a side is shorter than the ligand's span (#1411).
     Imatinib is about 18 A across, so 6 cannot hold it in any orientation.
10. Move the box well off the protein and Verify.
    - *Check:* a warning that the box holds almost no receptor (#1423).

All four **warn**. None of them refuses the launch: "Launch anyway" is the
default everywhere in this release.

11. **File > Add Structure...**, add any small molecule.
    - *Check:* the box is marked **unplaced** and you get the "box has not
      been placed" warning on Verify (#1411). This path was skipped entirely
      before.

## 4. The deck is read the same way twice (#1446)

12. In the editor, **Final Edit**, and duplicate the `#| LIGAND_ATOMS=` line,
    changing the second one (for example `11-14` above, `11-13` below).
13. Press **Verify**.
    - *Check:* a finding naming the **repeat**, saying which value is used.
      Two lines that disagree is a **BAD** finding; two that agree is UNSURE.
14. Launch the job and read `vina.ecceprep` in the run directory.
    - *Check:* the job used the **last** line -- the same one Verify named.
      Before the fix the editor and the job silently used different lists.

## 5. A run end to end (#1408, #1409, #1413, #1414, #1417, #1418)

15. Launch the docking run and wait for it to finish.
16. Open the **Poses** panel.
    - *Check:* opening it does **not** widen the left dock (#1413).
    - *Check:* the **Contacts** column shows a list fitted to its width with a
      count of the remainder, not a cut-off cell (#1418).
    - *Check:* the note under the table is **lines**, not a run-on paragraph
      (#1417).
17. Select a pose and **New Calculation from Selected...**.
    - *Check:* the new calculation is of the **ligand alone**, not the whole
      complex (#1408). This is the one to look at hardest: a DFT optimisation
      of a 4 700-atom complex looks plausible in the editor and never finishes.
18. Open the shipped **acetylcholinesterase-huprine** docking example and look
    at the Poses table.
    - *Check:* contacting residues are **named** (#1414). Blank contacts mean
      the example was stored without its residues again.

## What the automated gate already covers

`ctest -R 'dock|vina|calced|tools_poses'` is 42 tests and was green on
beryllium at the merge of #1446. It covers the split, the copies rule, the
box findings, the deck readers and the Poses panel, but **not** what is drawn
on screen -- every rendering fault above (#1419, #1443) has to be seen by eye.
That is why steps 5 and 6 are in this list at all.
