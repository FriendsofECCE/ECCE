/**
 * Random starts for clusters round an ion (#643): n ligands round it, each
 * with its donor atom towards the ion.  Geometry only, no Fragment and no wx;
 * who relaxes a start and gives its energy is the caller's business.
 * Angstrom, kJ/mol; atoms are counted from 0.
 */
#ifndef IONSTARTS_HH
#define IONSTARTS_HH

#include "tdat/Rotamers.H"

namespace ionstarts {

using rotamers::Coords;
using rotamers::Molecule;
using rotamers::Vec;

/// The usual charge of an ion, for a first proposal; 0 for no such ion.
int usualCharge(const std::string& symbol);

/// The atom most likely to face a cation; -1 when there is none.
int guessDonor(const Molecule& ligand);

/// A usual distance between the ion and that donor.
double usualDistance(const std::string& ion, const std::string& donor);

struct LigandStarts {
  /// Every atom: the ion, then n times the ligand.  Bonds only within the
  /// ligands, so that a ligand may leave the first shell.
  Molecule mol;
  std::vector<Coords> xyz;
  int failed = 0;             // no place without atoms too close
};

/// The same seed gives the same starts on every system.
LigandStarts ligandStarts(const std::string& ion, const Molecule& ligand,
                          int donor, int n, double distance, int starts,
                          unsigned seed);

/// The atoms that touch the ion, nearest first; metals and H don't count.
std::vector<int> touching(const Molecule& mol, const Coords& xyz, int ion);

/// "4 O at 2.31 to 2.35 Å"
std::string contacts(const Molecule& mol, const Coords& xyz, int ion);

} // namespace ionstarts

#endif
