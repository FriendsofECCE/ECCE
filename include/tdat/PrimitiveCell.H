/**
 * @file
 * The smallest cell of a crystal (#1523): finds the translations that map the
 * crystal onto itself, chooses the usual vectors for them and says which atoms
 * to keep and where.  Pure geometry: no Fragment, no wx.  Lengths in Angstrom.
 */
#ifndef PRIMITIVECELL_HH
#define PRIMITIVECELL_HH

#include <string>
#include <vector>

namespace primitivecell {

// An atom may be this far from the place a translation gives it.  Above the
// rounding of a published cell, below any distortion worth a larger cell.
const double TOLERANCE = 0.02;

struct Atom {
  std::string kind;   // only atoms of one kind can stand for each other
  double xyz[3];
  int group = 0;      // atoms bonded to each other; a molecule stays whole
};

struct Result {
  bool smaller = false;                     // false: the cell given is the smallest
  double cell[3][3];                        // rows are the vectors
  std::vector<int> kept;                    // indices of the atoms, ascending
  std::vector<std::vector<double> > xyz;    // where each kept atom goes
};

// The rows of cell are its vectors and its corner is at
// 0, 0, 0.  The result is right-handed.  A cell that was only
// repeated keeps the directions of its vectors; any other result has a along x
// and b in the xy plane, as cells given by lengths and angles have.
Result find(const double cell[3][3], const std::vector<Atom>& atoms,
            double tolerance = TOLERANCE);

}

#endif
