# Binding Pockets

**Tools > Find Binding Pockets** looks for cavities in the protein that shown
in the Builder and lists the best few, so that you can choose the one to dock
into. It works on any structure with atoms; it does not need a calculation.

The detector finds the real binding site among its first five pockets in the
large majority of structures, but it does not always put it first. For that
reason ECCE never chooses for you: look at each pocket, then decide.

**The list.** Each row is one pocket, in the detector's order: its number, its
volume in cubic angstrom, its mean enclosure (0 to 7: how closed in the cavity
is; a deep cleft scores higher than a shallow dent), and the residues that
line it, for example `TYR72, ASP81, HIS447 +6` (the first three along the
chain, then how many more). Waters and bound ligands are ignored, so a
pocket that already holds a ligand is still found.

**Seeing a pocket.** The first pocket is selected when the list opens. Click a
row to show another: the residues that face the cavity are highlighted and the
camera moves to frame the pocket, keeping your viewing direction. Nothing else
changes. The list names every residue within 4 A of the pocket, but only the
14 that touch the most pocket points are highlighted (fewer for a small pocket),
so the cavity stays visible instead of being buried in colour.

**Using a pocket.** For a Vina calculation, **Use for search box** places the
docking search box around the selected pocket, the same way **Docking Box
Around Selection** does for selected atoms (the margin is the calculation's
box margin). Save the calculation in the Calculation Editor to write the box
into the input. Nothing is placed until you press the button. For any other
calculation the button is greyed out.

On a large protein the search takes a few seconds; a progress bar appears if
it takes longer than half a second, and the window stays responsive.
