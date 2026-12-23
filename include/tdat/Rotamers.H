/**
 * Discrete rotamers of small end groups (#643): OH, SH, NH2, OMe, CHO, COOH
 * and the like are set to the few torsions they take, instead of the one the
 * drawing happened to give.  Geometry on coordinate lists, no Fragment and no
 * wx; who relaxes a start and gives its energy is the caller's business.
 * Angstrom, degrees, kJ/mol; atoms are counted from 0.
 */
#ifndef ROTAMERS_HH
#define ROTAMERS_HH

#include <array>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace rotamers {

typedef std::array<double,3> Vec;
typedef std::vector<Vec> Coords;

struct Molecule {
  std::vector<std::string> symbols;
  Coords xyz;
  std::vector<std::pair<int,int> > bonds;
};

struct Group {
  int ref, a, b, end;             // the torsion ref-a-b-end; a-b is turned
  std::vector<int> moving;        // the atoms on b's side, without b
  std::vector<double> torsions;   // what it is set to
  std::string name;               // "OH (O8 on C2)", atoms counted from 1
};

std::vector<Group> findGroups(const Molecule& mol);

struct Starts {
  std::vector<Coords> xyz;
  double combinations = 0;   // of all torsions
  int clashing = 0, duplicate = 0;
  bool limited = false;      // more than `most` were left: the rest not made
};

/// The drawn torsions come first, then one group turned, then two, and so on.
Starts makeStarts(const Molecule& mol, const std::vector<Group>& groups,
                  int most);

/// Same shape: sorted distances per pair of elements, so equivalent H atoms
/// and mirror images count as the same.
bool sameShape(const Molecule& mol, const Coords& p, const Coords& q,
               double tolerance);

double torsion(const Coords& xyz, int i, int j, int k, int l);

struct Rotamer {
  Coords xyz;
  double energy = 0;               // relative to the lowest
  std::vector<double> torsions;    // of each group, after relaxation
};

/// Sorts by energy, drops duplicates and starts in which a bond broke or
/// formed, and makes the energies relative.
std::vector<Rotamer> rank(const Molecule& mol, const std::vector<Group>& groups,
                          std::vector<Rotamer> relaxed);

/// "OH (O8 on C2) 0°, OCH3 (O10 on C3) 180°"
std::string describe(const std::vector<Group>& groups, const Rotamer& r);

std::string xyzText(const Molecule& mol, const Coords& xyz);

/// Reads the last structure of an XYZ file written by xtb; its comment line
/// holds the energy in Hartree.  False when the run left none.
bool readXtbopt(const std::string& path, size_t atoms, Coords& xyz,
                double& kJ);

} // namespace rotamers

#endif
