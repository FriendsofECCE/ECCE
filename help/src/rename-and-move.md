# Renaming and moving calculations

**Edit > Rename** (or the toolbar's pencil) gives a calculation, folder or
project a new name. A name may contain letters, digits, `.`, `_` and `-`.
**Edit > Cut** followed by **Edit > Paste** on another folder, or dragging a
calculation onto a folder in the tree, moves it there. The calculation keeps
its inputs, outputs, results and run log; only its name or place changes.
**Move to...** and **Copy to...** in the right-click menu do the same
without the clipboard: choose the folder in the list that opens. While you
drag an item in the tree, holding the mouse near the top or bottom edge of
the tree scrolls it.

A drag moves in every mode: in Local data, on a central data server (`ecce
-remote`) and in an SSH folder. On a data server or in an SSH folder the
move is a copy followed by the removal of the original, as Cut and Paste is
everywhere. The original is removed only after the whole copy has been
compared with it, file by file. A copy that fails or comes out incomplete is
removed again and the original stays where it was; if the original cannot be
removed, ECCE says so and both stay in the tree.

Delete never removes a folder that holds a running calculation, also when
you answer **Yes to All** for several items: that one is skipped with its
message.

## While a job is running

A calculation whose job is **Submitted**, **Running** or **Waiting for
Login** cannot be renamed or moved, and neither can a folder or project that
contains one. While the job runs, its results are written back to the place
the calculation had when it was launched, so a renamed or moved calculation
would lose them. ECCE says which calculation is in the way; rename or move
it once the job has ended, or after terminating it (**Run Mgmt > Terminate
Calculation**). A job that starts while a move is copying the calculation stops the
move: the copy is removed and the calculation stays where it was.

Calculations in a reaction study (Reactant, Product, Transition-State) keep
their names, because the study finds them by name.

A copy (**Edit > Copy** and **Paste**) is always possible: the copy is a new
calculation and the running job keeps writing to the original.

Moving or copying to another tree (Local data, an SSH folder, an ECCE server)
works the same way and is described under [Where your work is
kept](installation.md#copying-and-moving-between-trees).
