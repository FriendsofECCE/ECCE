#ifndef CELLSITES_HH
#define CELLSITES_HH

#include <string>
#include <utility>
#include <vector>

// Fractional coordinates of atoms in a cell and the formula units per cell
// counted from site occupancies (#992).  No dependency on the ECCE classes.
namespace CellSites {

// basis rows are the cell vectors a, b, c.  False if the cell has no volume.
bool toFractional(const double basis[3][3], const double r[3], double f[3]);
void toCartesian(const double basis[3][3], const double f[3], double r[3]);

struct Units {
  std::vector<std::pair<std::string, double> > counts;  // atoms of each element per cell
  bool whole = false;     // every count is a whole number
  int z = 0;              // formula units per cell, when whole
  std::string reduced;    // "NaCl", "Al2O3"; elements in order of first appearance
  std::string text;       // "NaCl, Z = 4", for the panel
};

// One entry per atom: element symbol and its occupancy.  0 means the file
// gave none and counts as 1 (an atom drawn on a face or edge carries 0.5,
// 0.25, 0.125 and so adds only its share).
Units formulaUnits(const std::vector<std::pair<std::string, double> >& atoms);

}

#endif
