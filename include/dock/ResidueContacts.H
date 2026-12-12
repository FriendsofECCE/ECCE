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
struct Contact {
  Residue residue; int contacts = 0; bool hbond = false; bool saltBridge = false;
  bool saltBridgeUnjudged = false;   ///< this residue has no charge assignment (e.g. HEM)
};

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
  NotJudged,  ///< the ligand's charges are unknown (see saltBridgeNote)
  Judged      ///< looked for; the marks (possibly none) are the answer, except on rows
              ///< flagged saltBridgeUnjudged
};

/// Per-atom formal charges, same indexing as the elements; known[i] is false where the
/// source never stated a charge (PDB/PDBQT/XYZ ligand, residue without an assignment).
struct Charges {
  std::vector<int> formal;
  std::vector<char> known;
  std::string ligandNote;   ///< why the ligand's charges are unknown, names the atom
};

struct LigandBond { int i = 0, j = 0; double order = 1; };

/// Formal charges of the ligand atoms from their bonding: q = bond-order sum minus the
/// lowest allowed valence that holds it (DockProtonator::allowedValences; S 2/4/6,
/// P 3/5).  Known only when the ligand has hydrogens and every atom fits the
/// rule: no metal, no element without a rule (Se, ...), no radical, and a 1.5 bond order must
/// have a Kekule form.  A resonance pair (carboxylate, guanidinium) gets its group's
/// charge on each member, since the bridge test only asks whether any member is near.
/// formal is sized like elements; on false, why names the atom or the missing hydrogens.
bool ligandFormalCharges(const std::vector<int>& elements, const std::vector<int>& ligand,
                         const std::vector<LigandBond>& bonds, std::vector<int>& formal,
                         std::string& why);

/// Charges for ligandContacts: receptor atoms by residue (receptorCharge), ligand atoms
/// from ligandFormalCharges.  names: PDB atom name per atom.
Charges makeCharges(const std::vector<int>& elements, const std::vector<std::string>& names,
                    const std::vector<int>& residueOf, const std::vector<Residue>& residues,
                    const std::vector<int>& ligand, const std::vector<LigandBond>& bonds);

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
  double saltBridgeMin = -1;     ///< shortest charged ligand atom to opposite receptor atom, A; -1 none
  std::string unjudgedResidues;  ///< "HEM401, ..." when Judged but some rows were not
  /// Why not one residue could be named: the structure carries no residue information
  /// at all (#1414).  Empty when it does, and "no contact" then means what it says.
  std::string residueNote;
};

constexpr double kSaltBridgeDistance = 4.0;  ///< charged receptor atom to opposite ligand atom, Angstrom

/// "yes" or "no" (could not be judged), as `poses contacts` prints it.
const char* saltBridgesWord(const Result& r);
/// Legend text: "could not be judged" with the reason; when only some residues could
/// not be, names them; empty when everything was judged.
std::string saltBridgeLegend(const Result& r);

/// "yes", "added" or "no", as `poses contacts` prints it.
const char* hydrogensWord(const Result& r);
/// Legend text: says when a marked bond rests on hydrogens added here, not observed.
std::string hydrogenLegend(const Result& r);

/// The same two caveats in a few words, for a labelled line in a narrow panel; the
/// sentence above belongs in that line's tooltip (#1417).  Empty when there is no
/// caveat to make.
std::string hydrogenShort(const Result& r);
std::string saltBridgeShort(const Result& r);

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

/// A box holding fewer non-ligand atoms than this is not on a binding site: Vina
/// searches open space and still returns ordinary-looking poses (#1296, #1423).
/// scripts/parsers/vina.launchpp keeps the same number for the launch-time check.
const int kMinReceptorAtoms = 10;

/// Vina's own guidance: a search space over this volume is not recommended.
/// At a given exhaustiveness the search is spread over the whole box, so a
/// box far larger than the pocket samples the site less, not more (#1411).
const double kMaxBoxVolume = 27000.0;        ///< A^3, i.e. 30 A cubed

/// What is wrong with the box's size, as one sentence to append to a warning,
/// or "" when it is a sensible size for this ligand (#1411).  Too large: over
/// kMaxBoxVolume.  Too small: a side shorter than the ligand's longest
/// dimension, which no rotation of the ligand can fit into.  xyz holds 3
/// doubles per atom and ligand the ligand's atom indices; with no ligand only
/// the volume is judged.
std::string boxSizeNote(const Box& box, const std::vector<double>& xyz,
                        const std::vector<int>& ligand);

/// Non-ligand atoms of the structure inside the box.  xyz: 3 doubles per atom;
/// ligand: atom indices.  0 when the box is not valid.
int receptorAtomsInBox(const Box& box, const std::vector<double>& xyz,
                       const std::vector<int>& ligand);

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
                         const std::vector<int>& ligand,
                         int minReceptor = kMinReceptorAtoms);

/// Heavy-atom RMSD of the pose's ligand against the input, in place: NO fit.  Index order
/// as docked, no symmetry correction.
double rmsdInPlace(const Reference& ref, const std::vector<double>& poseXyz,
                   const std::vector<double>& inputXyz);

}

#endif
