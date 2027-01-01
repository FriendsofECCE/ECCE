// The way from a reactant to a product for a transition-state search that is
// given both ends (#1480): superposition, an interpolated path that keeps
// atoms apart, its highest point, and whether the mode found belongs to it.
// Geometry only; the energies come from the caller.
#pragma once
#include <string>
#include <vector>
#include "molecule.hpp"

namespace qm {

// Throws, naming the first atom that differs, unless both have the same
// elements in the same order.  names: what the message calls the two.
void require_same_atoms(const Molecule& a, const Molecule& b, const std::string& name_a, const std::string& name_b);

// mol shifted and rotated (never reflected) onto ref, mass weighted: that is
// the frame of the vibrational modes.
Molecule superpose(const Molecule& ref, const Molecule& mol);

// Length of the straight Cartesian line between two superposed structures, bohr.
double straight_length(const Molecule& a, const Molecule& b);

// A pair of like atoms whose exchange in the product shortens the way much,
// or an empty string.  Nothing is renumbered.
std::string numbering_warning(const Molecule& reactant, const Molecule& product);

struct TsPath {
  std::vector<Molecule> images;   // the first is the reactant, the last the product
  std::vector<double> s;          // length along the path from the reactant, bohr
};

// Image dependent pair potential: each image's interatomic distances are
// fitted to those interpolated between the ends, close pairs weighted most,
// with the images kept evenly spaced.  images >= 3.
TsPath interpolate_path(const Molecule& reactant, const Molecule& product, int images);

// The images in a common frame, each superposed on the one before, with s.
TsPath path_through(const std::vector<Molecule>& images);

// A bond made or broken between the ends: shorter than 1.3x the covalent sum
// at one end and longer than 1.6x it at the other.  Lengths in bohr.
struct ReactionBond {
  int i = 0, j = 0;
  double reactant = 0, product = 0, covalent = 0;
};
std::vector<ReactionBond> reaction_bonds(const Molecule& reactant, const Molecule& product);

struct PathTop {
  int highest = 0;          // image with the highest energy (0-based)
  bool barrier = false;     // false: the highest image is one of the ends
  double s = 0;             // where the parabola through it has its top
  Molecule mol;             // structure there
  Vec tangent;              // direction of the path there, unit length, 3N
};
PathTop path_top(const TsPath& path, const std::vector<double>& energy);

// Direction from reactant to product at a structure between them, unit
// length: the tangent of the parabola reactant - at - product.
Vec path_direction(const Molecule& reactant, const Molecule& product, const Molecule& at);

// How far a Cartesian mode at `at` leads from reactant to product, 0 to 1: the
// larger of its overlap with path_direction and of the overlap between the
// changes of the interatomic distances.  The second does not suffer from the
// motion of bystanders, the first is needed where the ends are mirror images.
double mode_overlap(const Molecule& reactant, const Molecule& product, const Molecule& at, const Vec& mode);

}  // namespace qm
