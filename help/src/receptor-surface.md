# Receptor Surface

**Tools > Receptor Surface** draws the protein in the Builder as a solid
molecular surface, so that a binding pocket shows as a dent in an object
instead of a gap you look through.

The item opens a short menu: **Show** draws the surface and switches it off
again; **Opaque**, **Solid**, **See-through** and **Clear** set how much of the
structure shows through it; and **Colour by** chooses between element, residue
type and the lining of the pocket selected in **Find Binding Pockets**.

**Which surface.** It is the solvent-excluded (Connolly) surface with a probe of
1.4 angstrom, the size of a water molecule: the surface that a water
molecule rolled over the van der Waals spheres of the protein would leave
untouched. Buried cavities that no water can reach are filled. The surface is
made from the polymer only (waters, ions and a bound ligand are left out), so a
ligand in the site stays visible as atoms inside it. A structure with no
polymer gets a surface of all its atoms except water.

**It does not hide what it shows.** The surface is see-through (60 % by
default) and cannot be picked, so atoms behind it can still be selected and the
pocket's grid points and highlighted lining residues from **Find Binding
Pockets** are seen through it. The see-through share can be set to
0 to 95 %. At 0 the surface is opaque, which shows the shape of the
receptor best; anything inside it, including a selected pocket's marker and a
ligand in the site, is then hidden behind it.

**Two ways to show the pocket, and they are independent.** **Colour by Pocket
Lining** gives a picture of the site alone: its lining orange, the whole rest of
the protein pale grey. **Tint the Selected Pocket** washes the lining of the
pocket chosen in **Find Binding Pockets** in orange, mixed into the colouring
already in use rather than replacing it, so the element or residue colours stay
readable underneath and you can see both what the site is made of and where it
is. Use the first to point at the site, the second to study it; both at once
gives an orange site on a pale protein.

**Colouring.** By element (carbon grey), by residue type (hydrophobic tan,
polar green, acidic red, basic blue), or by pocket: the lining residues of the
selected pocket orange and the rest pale grey. The last follows the pocket you
select in the picker.

**Time.** A protein of about 4500 atoms takes a few seconds; a progress bar
appears if it takes longer than half a second and the window stays
responsive. The surface is computed once for the structure shown; if you
change the atoms, switch it off and on again.

Related: [Binding Pockets](binding-pockets.md).
