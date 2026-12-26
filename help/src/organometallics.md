# Organometallic complexes: metal-π bonds

This page shows how to build a complex in the Builder when a ligand binds
through a π system (cyclopentadienyl, benzene, allyl, an alkene) as well as
when it binds through a lone pair.

## Nubs

A nub is an open bonding site, drawn as a short stub on an atom. Each atom
has as many nubs as its geometry leaves free: a tetrahedral Fe has four, a
linear Fe two. **Add H** fills every free nub with a hydrogen, including the
nubs on a metal, where it gives an M-H bond. Before you add hydrogens, bond
the ligands you want, or delete the nubs you do not want (see
[Spare nubs](#spare-nubs)).

## σ ligands

The ligands in the **Ligands** folder of the Structure Library have a nub on
each donor atom. A monodentate ligand such as PPh3, CO or NH3 has one. A
chelate such as bipyridine has one on each donor. The π ligands in the same
folder have none: they are listed under **π ligands in the Structure Library** below.

1. Add the metal with the Atom tool and a geometry (for example Fe,
   tetrahedral).
2. Choose **Mode > Add Structure**, select the ligand in the Structure
   Library, select a nub on the metal and then the ligand's nub, and click.

You can also bond two nubs in Bond mode with the **Covalent** bond kind. A
ligand that binds through one atom (η1) is an ordinary σ bond, made the same
way.

## π ligands: the Metal-π bond

Choose the **Metal-π** bond kind in the Build panel and press the **Bond** button in the Mode Toolbar. Click the metal (the atom or
one of its nubs) and then any atom of the ligand. The order of the two
clicks does not matter.

ECCE bonds the whole π system that contains the ligand atom you clicked:

| Ligand | Bonded atoms |
|---|---|
| Cyclopentadienyl | five ring carbons (η5) |
| Benzene and other flat rings of three to eight atoms | the ring (η6 for benzene) |
| An open chain bent round one side: allyl, s-cis butadiene | the whole chain (η3, η4) |
| An alkene or alkyne | the two carbons (η2) |

The ligand is moved over the metal's free nub that lies nearest to it, with
the ring plane (or the C=C axis) at right angles to that direction and at a
typical distance, and with the rest of the ligand on the far side: for iron
2.05 Å from the metal to each carbon of Cp or a chain (1.65 Å to the centre of
Cp), 2.08 Å for a six- or seven-membered ring (1.55 Å to the centre of benzene)
and 2.0 Å to the middle of a C=C bond, more for a larger metal. **Clean** uses
the same metal-carbon lengths. That nub, and the ligand's own nubs on the
bonded atoms, are removed, so **Add H** does not put hydrogens there. If the
metal has no free nub, the atoms are bonded where they are and the ligand
does not move.

One picked atom is enough for an open chain too: allyl is bonded with all three
carbons (η3) and s-cis butadiene with all four (η4). A chain that is not bent
round one side (s-trans), a twisted one (more than about 25°), a branched one,
and an enone or unsaturated amide are bonded through the C=C of the picked atom
only.

For any other choice, or a partial hapticity, select the two or more ligand
atoms first. Only the selected atoms are bonded. For an η1 contact use the
Single order instead.

## π ligands in the Structure Library

They are in the library **Inorganic**, folder **Ligands**. The search field
above the list also finds them by the short name.

| Name in the list | Short name | Charge | Bonded atoms for one picked carbon |
|---|---|---|---|
| Cyclopentadienyl | Cp | −1 | η5 |
| Pentamethylcyclopentadienyl | Cp* | −1 | η5 |
| Indenyl | | −1 | η5; η6 from a carbon of the six-ring only |
| Benzene | | 0 | η6 |
| Hexamethylbenzene | C6Me6 | 0 | η6 |
| p_Cymene | p-cymene | 0 | η6 |
| Tropylium | C7H7+ | +1 | η7 |
| Cyclooctatetraenide | COT | −2 | η8 |
| Allyl | | −1 | η3 |
| Butadiene | | 0 | η4 |
| Cyclooctadiene | COD | 0 | η2, or η4 with both C=C selected |
| Norbornadiene | NBD | 0 | η2, or η4 with both C=C selected |
| Dibenzylideneacetone | dba | 0 | η2, one C=C |
| Ethene | | 0 | η2 |
| Acetylene | | 0 | η2 |
| Diphenylacetylene | tolane | 0 | η2 |
| 2_Butyne | 2-butyne | 0 | η2 |

A structure does not carry its charge into the calculation: add up the
charges of the metal and the ligands and enter the sum yourself.

**COD and NBD** bind one metal with both double bonds. Select the four C=C
carbons, in any order, and then make the Metal-π bond. The ligand then takes
one nub of the metal although it fills two sites; delete the other nub, or
**Add H** puts a hydrogen there.

## Examples

**Piano stool.** Add a tetrahedral Fe. Attach three PPh3 from the Ligands
folder to three of its nubs. Choose the Metal order and click the Fe and a
carbon of a benzene: the benzene goes onto the fourth nub. The neutral
Fe(η6-C6H6)(PPh3)3 has a 20-electron count and is a geometry exercise;
(η6-C6H6)Cr(CO)3 is the 18-electron classic.

**Ferrocene.** Add a linear Fe, which has two nubs. Choose the Metal order
and click the Fe and a carbon of a cyclopentadienyl from the Ligands folder,
then do the same with a second one. Each ring is placed over one nub.

**Fe(CO)4(η2-ethene).** Add a trigonal-bipyramidal Fe, attach four CO and
click the Fe and a carbon of ethene with the Metal order. The ethene goes on
the remaining equatorial nub.

## Spare nubs

A nub that is left over is an open site. To remove one, select it and use
**Edit > Delete Selection** or the Delete key. If you leave it, **Add H**
turns it into an M-H bond, and the Calculation Editor does not generate an
input while nubs remain.

## Clean

**Clean** tidies the starting geometry and keeps a π complex intact: it does
not bend the ring towards the metal. When bulky ligands such as PPh3 run into
each other, Clean first turns them, and their rings, about their single bonds
until they are apart, and only then relaxes the whole structure. For two to six
ligands bonded through single atoms, the angles at a transition metal are kept
near the regular shape closest to your drawing (a square stays square, a
tetrahedron stays a tetrahedron). If
the ligands cannot fit, as with six PPh3 on one iron atom, Clean gives the best
structure it found and says in the log that the metal is overcrowded. The real geometry comes from an
optimisation, for example with ECCE-QM or ORCA.

## Structure Library mode

After you insert a structure from the Structure Library, the Builder stays in
Structure Library mode, so you can add a second ligand straight away. The
message line names the mode. A click in empty space puts the structure
beside the atoms already there. Press Esc to return to Select mode.
