/**
 * @file ResidueContacts.H
 * Which receptor residues matter for a ligand, defined once (#1294): the
 * residues are ranked by how many ligand heavy atoms they touch and only the
 * kMax top ones are kept.  PocketFinder ranks its lining residues by the same
 * rule and cap; the Poses panel applies both to a docked pose.  Also the
 * in-place ligand RMSD against the input structure, and the test that decides
 * whether the input structure is a meaningful reference at all.  wx-free.
 */
#ifndef RESIDUECONTACTS_HH
#define RESIDUECONTACTS_HH

#include <string>
#include <vector>

namespace ResidueContacts {

constexpr size_t kMax = 14;          ///< residues shown; the full list buries the picture
constexpr double kDistance = 4.5;    ///< ligand heavy atom to residue heavy atom, Angstrom

/// Indices with a count above 0, highest count first (ties keep input order), at most max.
std::vector<size_t> topByCount(const std::vector<int>& counts, size_t max = kMax);

struct Residue { std::string name; int number = 0; char chain = ' '; };
struct Contact { Residue residue; int contacts = 0; bool hbond = false; bool saltBridge = false; };

/// Where the hydrogens behind the hydrogen-bond marks came from.
enum class Hydrogens {
  None,      ///< no hydrogen bond could be judged, none is marked (see hydrogenNote)
  Present,   ///< in the structure as given
  Added      ///< placed on a copy of the receptor for this analysis only
};

/// Whether a salt bridge could be looked for at all (#1295).  Formal charges default to 0,
/// so 0 is not "neutral" unless the source said so: "none found" and "could not be
/// judged" are different claims.
enum class SaltBridges {
  NotJudged,  ///< charges unknown for the ligand or a contacting residue (see saltBridgeNote)
  Judged      ///< looked for; the marks (possibly none) are the answer
};

/// Per-atom formal charges, same indexing as the elements; known[i] is false where the
/// source never stated a charge (PDB/PDBQT/XYZ ligand, residue without an assignment).
struct Charges {
  std::vector<int> formal;
  std::vector<char> known;
};

/// Receptor side: true when the residue name is a standard amino acid (charges assigned
/// at pH 7); q is then the formal charge of that atom (Asp OD1/OD2, Glu OE1/OE2 -1;
/// Lys NZ, Arg NE/NH1/NH2 +1; any other atom 0).
bool receptorCharge(const std::string& residue, const std::string& atom, int& q);

struct Result {
  std::vector<Contact> shown;    ///< at most kMax, best first
  int total = 0;                 ///< residues in contact, before the cap
  Hydrogens hydrogens = Hydrogens::None;
  std::string hydrogenNote;      ///< why None, or what was added
  SaltBridges saltBridges = SaltBridges::NotJudged;
  std::string saltBridgeNote;    ///< why NotJudged
};

constexpr double kSaltBridgeDistance = 4.0;  ///< charged receptor atom to opposite ligand atom, Angstrom

/// "yes" or "no" (could not be judged), as `poses contacts` prints it.
const char* saltBridgesWord(const Result& r);
/// Legend text: "could not be judged" with the reason, empty when judged.
std::string saltBridgeLegend(const Result& r);

/// "yes", "added" or "no", as `poses contacts` prints it.
const char* hydrogensWord(const Result& r);
/// Legend text: says when a marked bond rests on hydrogens added here, not observed.
std::string hydrogenLegend(const Result& r);

/// elements/xyz: every atom of a pose (3 doubles each); residueOf: per atom an index
/// into residues or -1; ligand: atom indices.  Waters, ions and additives (LigandSelect::
/// residueClass) never count.  hbondMaxDist/hbondMaxAngle: HydrogenBondsCmd's settings.
Result ligandContacts(const std::vector<int>& elements, const std::vector<double>& xyz,
                      const std::vector<int>& residueOf, const std::vector<Residue>& residues,
                      const std::vector<int>& ligand, double hbondMaxDist, double hbondMaxAngle,
                      double distance = kDistance, const Charges* charges = nullptr);

/// As ligandContacts, but a structure without hydrogens gets polar receptor hydrogens
/// (DockProtonator, the code behind ecce-pdbqt) on a COPY, for the marks only; the
/// inputs are never changed.  names: PDB atom name per atom.  If the placement fails
/// the result is Hydrogens::None with the reason, never a silent "no hydrogen bonds".
Result ligandContactsAddingH(const std::vector<int>& elements, const std::vector<double>& xyz,
                             const std::vector<int>& residueOf,
                             const std::vector<Residue>& residues,
                             const std::vector<std::string>& names,
                             const std::vector<int>& ligand, double hbondMaxDist,
                             double hbondMaxAngle, double distance = kDistance,
                             const Charges* charges = nullptr);

struct Box { bool valid = false; double centre[3] = {0, 0, 0}, size[3] = {0, 0, 0}; };

struct Reference {
  bool ok = false;
  std::string why;               ///< the reason when !ok
  std::vector<int> atoms;        ///< ligand heavy atoms compared
};

/// Whether the input structure can serve as a reference for in-place RMSD: matching
/// atoms, ligand heavy atoms present, a box recorded, and the input ligand in a box that
/// holds at least minReceptor receptor atoms (the rule vina.launchpp uses for #1296).
Reference inputReference(const Box& box, const std::vector<int>& inputElements,
                         const std::vector<double>& inputXyz,
                         const std::vector<int>& poseElements,
                         const std::vector<int>& ligand, int minReceptor = 10);

/// Heavy-atom RMSD of the pose's ligand against the input, in place: NO fit.  Index order
/// as docked, no symmetry correction.
double rmsdInPlace(const Reference& ref, const std::vector<double>& poseXyz,
                   const std::vector<double>& inputXyz);

}

#endif
