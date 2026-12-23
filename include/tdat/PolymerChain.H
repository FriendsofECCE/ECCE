#ifndef POLYMERCHAIN_HH
#define POLYMERCHAIN_HH

#include <string>
#include <vector>

class Fragment;

/**
 * A polymer crystal from backbone torsions (#694).  The repeat unit is a
 * drawn molecule in which two end atoms (H or Nub) stand for the bonds to
 * the next units.  Each unit is the one before it turned about and moved
 * along the chain axis; bond angles and torsions are changed a little so
 * that the turns add up to whole ones and the chain closes along c.
 */
namespace polymer
{
  struct ChainSpec {
    // One torsion in degrees for each backbone bond that is not in a ring,
    // the bond to the next unit last.  A shorter list is repeated; a list
    // k times as long makes k drawn units the repeating one.
    std::vector<double> torsions;
    std::vector<int> ends;          // two end atoms; empty: the two Nubs
    int units = 0;                  // repeating units along c, 0: found
    int chains = 1;                 // 1 or 2 in the cell
    bool antiparallel = false;      // the second chain runs the other way
    double density = 1.0;           // g/cm3
  };

  struct ChainResult {
    int units = 0, turns = 0;       // units in turns along c
    double rise = 0;                // Angstrom for one unit
    double repeat = 0;              // c, Angstrom
    double torsionChange = 0, angleChange = 0;   // largest, degrees
    double cell[6] = {0, 0, 0, 0, 0, 0};
    std::string backbone;           // "C1 C2", numbered as drawn
    std::vector<std::string> warnings;
    std::string text() const;
  };

  // unit becomes one unit cell without bonds, for buildCrystal().
  bool buildFromTorsions(Fragment& unit, const ChainSpec& spec,
                         ChainResult& res, std::string& err);
}

#endif
