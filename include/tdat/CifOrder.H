#ifndef CIFORDER_HH
#define CIFORDER_HH

#include <string>
#include <vector>

/**
 * Orderings of partly occupied sites of a crystal (#595), ranked by the
 * Ewald energy of point charges.  No wx, no Fragment: CifIO prepares the
 * problem and builds the atoms of the chosen answer.
 */
namespace CifOrder {

struct Species {
  std::string name;          // "" is a vacancy
  double occ = 1;
  double charge = 0;
};

// One position of the cell with its species; positions of one orbit carry the
// same species list.  The vacancy of occupancy below 1 is added by run().
struct Mixed {
  double f[3];
  int orbit = 0;
  std::vector<Species> sp;
};

struct Fixed { double f[3]; double q; };

struct Problem {
  double cell[3][3];         // rows are the cell vectors, Angstrom
  std::vector<Mixed> mixed;
  std::vector<Fixed> fixed;
  bool coulomb = false;      // else even spacing of like species
  int maxCells = 8;
  int maxExact = 20000;      // more arrangements than this: random starts
  int starts = 300;
};

struct Arrangement {
  double energy = 0;         // eV, or without a unit for even spacing
  int count = 1;             // arrangements of this energy that were found
  std::vector<int> species;  // per supercell position: index into its sp
};

struct Position {            // a position of the supercell
  double f[3];               // fractional, of the supercell
  int src = 0;               // index into Problem::mixed
  std::vector<Species> sp;   // with the vacancy
};

struct Result {
  int n[3] = {1, 1, 1};
  std::vector<Position> pos;
  std::vector<Arrangement> best;   // lowest first, at most 5
  bool exact = true;               // all arrangements were looked at
  std::string message;             // the reason when run() is false
};

// The Ewald potential of a unit charge at r (Angstrom) with a neutralising
// background, in e/Angstrom; r = 0 gives the part from its own images.
double potential(const double cell[3][3], const double r[3]);

bool run(const Problem& p, Result& out);

}  // namespace CifOrder

#endif
