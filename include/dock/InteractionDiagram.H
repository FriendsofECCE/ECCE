/**
 * @file InteractionDiagram.H
 * What a 2-D ligand-interaction diagram would show for one docked pose
 * (#1295): which receptor residues interact with the ligand, by what kind of
 * interaction, which ligand atoms are involved, and where each residue sits
 * on the page.  wx-free: nothing here knows about a window, so the same
 * answer is available to a test, a script and whatever draws it.
 *
 * Contact detection is ResidueContacts' (#1294) -- same 4.5 A heavy-atom
 * rule, same cap, same water/ion/additive exclusion -- and the hydrogen bond
 * is HBondGeometry's, so the diagram marks the bonds the viewer draws.
 *
 * The layout is deterministic by construction, because a picture that moves
 * between runs makes screenshots and tests worthless: the plane comes from
 * the ligand's own principal axes (not the lab frame, which is an arbitrary
 * crystal orientation), the angle and radius from the residue's 3-D position
 * in that plane, and the separation pass is a fixed number of ordered passes.
 */
#ifndef INTERACTIONDIAGRAM_HH
#define INTERACTIONDIAGRAM_HH

#include <string>
#include <vector>

#include "dock/ResidueContacts.H"

namespace InteractionDiagram {

/// What a residue does to the ligand.  Only these three are decided here; see
/// the header note in InteractionDiagram.C for what is deliberately left out.
enum class Kind {
  Contact,        ///< close, but neither a hydrogen bond nor apolar
  Hydrophobic,    ///< carbon/sulfur on both sides, within kApolarDistance
  HydrogenBond    ///< HBondGeometry's criterion, either direction
};

const char *kindName(Kind k);

/// A residue that would be drawn, with its place on the page.
struct Interaction {
  ResidueContacts::Residue residue;
  Kind kind = Kind::Contact;
  int contacts = 0;                ///< ligand heavy atoms within the contact distance
  double closest = 0;              ///< nearest heavy-atom approach, Angstrom
  int anchor = -1;                 ///< ligand atom index the connector points at
  std::vector<int> ligandAtoms;    ///< ligand atoms this residue touches, ascending
  std::vector<int> hbondAtoms;     ///< ligand atoms in a hydrogen bond, ascending
  double x = 0, y = 0;             ///< page position, Angstrom-like, ligand centroid at (0,0)
  double angle = 0;                ///< final angle, radians, in the ligand plane
  double radius = 0;               ///< final distance from the centroid on the page
  int ring = 0;                    ///< 0 = inner ring; overflow goes outwards
};

struct Options {
  double distance = ResidueContacts::kDistance;  ///< contact cutoff, Angstrom
  double apolarDistance = 4.0;   ///< C/S to C/S, the usual hydrophobic-contact cutoff
  double hbondMaxDist = 3.5;     ///< HydrogenBondsCmd's defaults; pass the user's
  double hbondMaxAngle = 35.0;
  size_t max = ResidueContacts::kMax;  ///< residues drawn, ranked as the Poses panel ranks them
  /// Layout, in the same Angstrom-like units as the projected ligand.
  double label = 3.0;            ///< radius of the disc a residue label needs
  double gap = 1.0;              ///< clear space between two label discs
  double margin = 4.0;           ///< inner ring sits this far outside the ligand's extent
};

struct Diagram {
  std::vector<Interaction> residues;  ///< best first, as ResidueContacts ranks them
  std::vector<int> ligandAtoms;       ///< ligand heavy atoms, ascending
  /// Ligand heavy atoms projected into the layout plane, 2 doubles each, in
  /// ligandAtoms order: the ligand drawn flat under the same transform.
  std::vector<double> ligandXY;
  double centroid[3] = {0, 0, 0};     ///< ligand heavy-atom centroid, 3-D
  double axisU[3] = {0, 0, 0};        ///< the layout plane's axes in 3-D
  double axisV[3] = {0, 0, 0};
  double ligandRadius = 0;            ///< largest projected ligand atom distance
  int total = 0;                      ///< residues in contact, before the cap
  bool hasHydrogens = false;          ///< false: no hydrogen bond could be judged
};

/// elements/xyz/residueOf/residues/ligand as ResidueContacts::ligandContacts takes
/// them: every atom of the pose, per-atom residue index or -1, ligand atom indices.
Diagram build(const std::vector<int>& elements, const std::vector<double>& xyz,
              const std::vector<int>& residueOf,
              const std::vector<ResidueContacts::Residue>& residues,
              const std::vector<int>& ligand, const Options& opt = Options());

/// Smallest centre-to-centre distance between two placed residues; a diagram is
/// clear when this is at least 2*label.  Infinity for fewer than two residues.
double minSeparation(const Diagram& d);

}

#endif
