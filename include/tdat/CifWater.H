#ifndef CIFWATER_HH
#define CIFWATER_HH

#include <string>
#include <vector>

/**
 * Oxygen atoms whose hydrogens a CIF lacks, the hydrogens themselves, and a
 * check of the bond counts (#595).  Every distance includes the atoms of the
 * neighbouring cells.  No wx, no Fragment: CifIO passes the full cell.
 */
class CifWater
{
public:
  struct Atom {
    std::string sym, label;
    double x[3];
  };
  // An oxygen with no hydrogen and no bond to a non-metal.
  struct Oxygen {
    size_t atom = 0;
    int metals = 0;                      // metal atoms it is bonded to
    double valence = 0;                  // bond-valence sum from the metals
  };
  struct Hydrogen {
    size_t oxygen = 0;                   // index of the atom it belongs to
    double x[3];
  };

  // Left out are oxides: a valence sum of 1.3 or more, or over four metals.
  // Those are not short of hydrogen.
  static std::vector<Oxygen> bare(const double cell[3][3], const std::vector<Atom>& atoms);

  // count[i] hydrogens (0, 1 or 2) for atom i.  O-H 0.96 A, H-O-H 104.5 deg.
  // An oxygen with no place 1.5 A clear of all other atoms gets none and is
  // listed in unplaced.
  static std::vector<Hydrogen> place(const double cell[3][3], const std::vector<Atom>& atoms,
                                     const std::vector<int>& count,
                                     std::vector<size_t>& unplaced);

  // One sentence for each kind of atom with too few or too many bonds.
  static std::vector<std::string> checkBonds(const double cell[3][3],
                                             const std::vector<Atom>& atoms);
};

#endif
