/**
 * @file PocketFinder.H
 *
 * LIGSITE-style binding-pocket detection (#1320).  A grid is laid over the
 * structure, each point is marked protein or free from van der Waals radii,
 * and each free point is scored by how many of 7 directions (3 axes, 4 cube
 * diagonals) are closed by protein on BOTH sides within maxRay.  Contiguous
 * points scoring at least minScore form a pocket.  Everything here is wx-free.
 *
 * LIMITATION: detection is good but ranking is not.  On 35 diverse complexes
 * the real ligand site is among the top five pockets about 86% of the time
 * but ranked first only about 40% of the time.  Callers must not present the
 * best-ranked pocket as the answer; offer several and let the user choose.
 *
 * Two limits of the PDB reader shape the design:
 *  - HETATM/ATOM is not kept on import (Fragment::restorePDB treats them
 *    alike), so "a ligand is already in the file" is decided by residue-name
 *    class (LigandSelect), which misclassifies modified residues such as MSE.
 *  - SITE records ARE kept now (Fragment::sites), and a pocket covering one is
 *    named by it and ranked first; see Options::useSites.
 */
#ifndef POCKETFINDER_HH
#define POCKETFINDER_HH

#include <array>
#include <string>
#include <vector>

class Fragment;

namespace PocketFinder {

enum class Ranking {
  ByVolume,       ///< enclosure-weighted volume (the default)
  ByDescriptors,  ///< that score times apolar fraction, enclosure and closedness, each to a weight
  // fpocket's live score (src/pscoring.c) is a LINEAR sum of descriptors that
  // are min-max normalised across the pockets of the same structure, not an
  // absolute score: that is what lets one fixed set of weights work on any
  // protein.  The signs below are fpocket's (size and spread count for, open
  // surface against); the magnitudes are ours, because our descriptors are
  // scaled differently from its alpha-sphere ones.
  ByLinear
};

struct Options {
  double spacing = 1.0;       ///< grid step, Angstrom
  double margin = 4.0;        ///< grid padding around the atoms, Angstrom
  double probe = 1.4;         ///< a pocket point must fit a sphere this big, Angstrom
  double maxRay = 12.0;       ///< how far a ray looks for protein, Angstrom
  // minScore/minVolume: 5/20 discarded real pockets before they could be
  // ranked. 3/10 was chosen against 35 diverse complexes (best pocket within
  // 8 A of the ligand: top-5 63% -> 86%) and coronavirus main-protease
  // structures with the ligand removed (two found no pocket at 5/20).
  int minScore = 3;           ///< of 7 directions
  double minVolume = 10.0;    ///< smaller clusters are dropped, cubic Angstrom
  double liningDistance = 4.0;///< protein atom within this of a pocket point
  bool ignoreWater = true;    ///< waters do not close a pocket
  bool ignoreLigands = true;  ///< bound ligands are removed, so their site shows
  // A SITE record is the depositor's own answer and beats any detector, so a
  // pocket that covers one is reported as that site and ranked first (#1320).
  bool useSites = true;       ///< honour the structure's PDB SITE records
  double siteOverlap = 0.5;   ///< this fraction of a site's residues must line the pocket
  int siteResidues = 2;       ///< and at least this many of them
  int threads = 0;            ///< 0 = hardware concurrency
  Ranking ranking = Ranking::ByVolume;
  // Exponents of the three descriptors in the alternative ranking; 0 drops one.
  double wApolar = 1.0, wEnclosure = 1.0, wMouth = 1.0;
  /// ByLinear: weights on the per-structure normalised descriptors.
  double wSize = 0.48, wSpread = 0.09, wVolume = 0.04, wOpen = -0.40;
};

// Only the kFacingMax residues touching the most pocket points are drawn: the full
// lining buries the cavity in colour.
constexpr size_t kFacingMax = 14;   // = ResidueContacts::kMax, the rule the Poses panel shares
// Kept on top of the cap: a residue with an N or O this close to a ligand N or O
// faces the cavity however few points it touches.  A heavy-atom contact, not a
// hydrogen bond, because crystal structures carry no hydrogens; it decides only
// what is drawn and claims no interaction type.
constexpr double kFacingPolar = 3.5;

struct LiningResidue {
  std::string name;
  int number = 0;
  char chain = ' ';
  int contacts = 0;     ///< pocket points within the lining distance of the residue
  bool facing = false;  ///< among the few residues that actually face the cavity (see kFacing*)
};

struct Pocket {
  std::array<double,3> centre{};   ///< centroid of the points; may lie in protein for a curved pocket
  std::array<double,3> anchor{};   ///< the pocket point nearest the centroid; always free
  std::array<double,3> lo{}, hi{}; ///< bounding box of the points
  int points = 0;
  double volume = 0;               ///< cubic Angstrom
  double meanEnclosure = 0;        ///< mean point score, 0..7
  double score = 0;                ///< enclosure-weighted volume; the default ranking key
  double apolarFraction = 0;       ///< lining atoms that are C or S, 0..1
  double mouthFraction = 0;        ///< pocket points open to free space on a face, 0..1; low = closed
  double spread = 0;               ///< RMS distance of the points from the centre, Angstrom
  double rankScore = 0;            ///< the key actually used for ordering under Options::ranking
  std::string site;                ///< the PDB SITE record this pocket covers, "" for none
  double siteFraction = 0;         ///< how much of that site's residues line it, 0..1
  std::vector<std::array<double,3>> pointCoords;
  std::vector<LiningResidue> lining; ///< sorted by chain, number
};

struct Result {
  std::vector<Pocket> pockets;     ///< best first
  int atomsUsed = 0;               ///< atoms that closed pockets
  int atomsIgnoredWater = 0;
  int atomsIgnoredLigand = 0;
  // TPerTab::vwr returns 0.0 silently for an element without an oxidation-state
  // entry; those atoms would vanish from the grid, so they get a fallback radius.
  int radiusFromCovalent = 0;      ///< atoms whose vdW radius was missing, covalent + 0.8 used
  int radiusFromDefault = 0;       ///< atoms with no radius at all, 1.8 used
  std::vector<int> fallbackElements; ///< atomic numbers that needed a fallback
};

/** Pockets in the structure, best first; empty result for no atoms. */
Result findPockets(const Fragment& frag, const Options& opt = Options());

}

#endif
