// The metal-carbon length of a pi ligand, for attaching it and for Clean: with
// a length of their own each, Clean moved the metal just after it was placed.
#ifndef METALPI_HH
#define METALPI_HH

class TAtm;

// Length (angstrom) from metal z to each of n pi-bonded atoms of one ligand.
double metalPiLength(int z, int n);

// The same for the Metal bond a-b as it is drawn; 0 if the bond is not one
// between a metal and an atom from B to O.
double metalPiLength(TAtm *a, TAtm *b);

#endif
