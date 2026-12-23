/**
 * Random starts for clusters round an ion (#643): n ligands round it, each
 * with its donor atom towards the ion.  Geometry only, no Fragment and no wx;
 * who relaxes a start and gives its energy is the caller's business.
 * Angstrom, kJ/mol; atoms are counted from 0.
 */
#ifndef IONSTARTS_HH
#define IONSTARTS_HH

#include <functional>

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
/// `reach`: how far outside the van der Waals surface of an atom.
std::vector<int> touching(const Molecule& mol, const Coords& xyz, int ion,
                          double reach = 2.5);

/// "4 O at 2.31 to 2.35 Å"
std::string contacts(const Molecule& mol, const Coords& xyz, int ion,
                     double reach = 2.5);

/// GFN-FF keeps an ion without bonds further out than a bond would.
const double SITE_REACH = 3.5;

//  One ion on a cluster that stays rigid.

/// Energy (Hartree) and gradient (Hartree/bohr) of the ion at a place given in
/// Angstrom; false when the program failed or was stopped.
typedef std::function<bool(const Vec& at, double& energy, Vec& gradient)> Force;

struct Site {
  Vec at;
  double energy = 0;          // relative to the lowest
  int found = 0;              // how many starts ended here or at an equal place
  std::vector<int> touching;  // atoms of the cluster
  std::string kind;           // "terminal", "bridging", "pocket"
  bool first = false;         // the lowest of its kind
};

struct SiteScan {
  std::vector<Site> sites;    // different ones, lowest first
  int starts = 0, settled = 0;
  int away = 0;               // the ion left the cluster
  int fused = 0;              // it fell onto an atom, which the force field allows
  int failed = 0;
  bool stopped = false;
};

/// Random places just outside the van der Waals surface, further for a larger ion.
std::vector<Vec> siteStarts(const Molecule& cluster, const std::string& ion,
                            int starts, unsigned seed);

/// Lets the ion settle from every start and merges places that are equal by
/// symmetry.  `next` is called before each start and stops the scan with false.
SiteScan scanSites(const Molecule& cluster, const std::string& ion, int starts,
                   unsigned seed, const Force& force,
                   const std::function<bool(int start)>& next);

/// Cluster and ion as one molecule, the ion last.
Molecule withIon(const Molecule& cluster, const std::string& ion, const Vec& at);

/// A place too far for any bond: GFN-FF then takes the ion as a separate piece.
Vec farAway(const Molecule& cluster);

/// The charge of each piece of the drawing, in the order of the first atoms:
/// free ions their usual one, the largest piece the rest.
std::vector<int> pieceCharges(const Molecule& cluster, int charge);

/// The last atom's gradient and the energy from the Turbomole files of xtb.
bool readXtbGradient(const std::string& energyFile, const std::string& gradientFile,
                     double& energy, Vec& gradient);

} // namespace ionstarts

#endif
