#ifndef POLYMERCRYSTAL_HH
#define POLYMERCRYSTAL_HH

#include <string>
#include <vector>

class Fragment;

/**
 * Polymer crystals from a repeat unit in fractional coordinates (#694).
 * Bonds are found at every periodic image, so a chain that leaves the cell
 * and comes back on the other side is known to be one endless chain.  A
 * Fragment holds bonds between its own atoms only: a bond through the outer
 * face of the cell is counted in Report, not drawn.
 */
namespace polymer
{
  struct Report {
    int chains = 0;                 // endless chains in the crystal cell
    int along[3] = {0, 0, 0};       // direction [u v w] of the first one
    double repeat = 0;              // its identity period, Angstrom
    int crossing = 0;               // bonds through the outer cell faces
    double crossMin = 0, crossMax = 0;    // their lengths, Angstrom
    double density = 0;             // g/cm3 (crystal only)
    double hbond = 0;               // shortest H...N/O contact, 0 if none
    std::vector<std::string> hbonds;      // each kind in one line (crystal)
    std::string ends;               // atoms given an H, "C, C" (oligomer)
    std::vector<std::string> warnings;
    std::string text() const;       // for the panel and the script
  };

  // The text of a CIF, or lines
  //   cell A B C ALPHA BETA GAMMA
  //   spacegroup NAME        and/or   symmetry x,y,z   (one per operation)
  //   ELEMENT X Y Z          (fractional; fractions such as 1/4 are read)
  // # starts a comment.  frag becomes one full unit cell without bonds.
  bool readCell(const std::string& text, Fragment& frag,
                std::vector<std::string>& warnings, std::string& err);

  // cell (one unit cell) becomes na x nb x nc cells with whole chains.
  bool buildCrystal(Fragment& cell, int na, int nb, int nc, Report& rep,
                    std::string& err);

  // cell becomes one chain of n repeat units, without a lattice, an H on
  // each end.  The chain is cut at a bond whose removal opens it: never in
  // a ring, a C-C single bond if there is one.
  bool cutOligomer(Fragment& cell, int n, Report& rep, std::string& err);
}

#endif
