// Orbitals of equal energy, lined up with the molecule's symmetry axes.
#pragma once
#include "basis.hpp"
#include "common.hpp"
#include "molecule.hpp"
#include "scf.hpp"

namespace qm {

// Largest step in energy (hartree) between neighbours of one set.  The DFT grid
// splits a set by up to 2e-5 in a tilted molecule (SF6), a geometry given to
// 0.001 angstrom by up to 1e-4 (benzene).  Members of another symmetry that lie as close
// are still told apart, so the limit need not be tight.
constexpr double kEqualEnergy = 1e-4;

// The symmetry operations of the geometry (3 x 3 orthogonal matrices about
// `centre`) and the molecule's own axes, the columns of `axes`:
//  z  the main axis; with several (tetrahedron, octahedron, icosahedron) one of
//     three perpendicular fourfold or twofold axes;
//  x  along a twofold axis or in a mirror plane at right angles to z, the one
//     through the atoms nearest to the centre.
// Of equivalent axes, one along an axis of the input counts first, then the
// order of the atoms decides.  A linear molecule and an atom take what the
// geometry leaves open from the input's axes.
struct SymmetryFrame {
  Eigen::Vector3d centre = Eigen::Vector3d::Zero();
  Eigen::Matrix3d axes = Eigen::Matrix3d::Identity();
  std::vector<Eigen::Matrix3d> ops;    // for a linear molecule or an atom a few that stand for all
  std::vector<Eigen::Matrix3d> about;  // the smallest turns about z, without and with reflection
  bool degenerate = false;             // the group has irreducible representations of dimension > 1
};
SymmetryFrame symmetry_frame(const Molecule& mol);

// Turns the orbitals of each set of equal energy and equal occupation within
// itself (alpha and beta apart in an unrestricted run).  The set is split by the
// turns about z, then by the reflections and half turns of x, y and z.  Members
// these cannot tell apart, but which the symmetry requires to be equal, are
// fixed by position: the first carries the whole amplitude at the first atom
// where there is any, the next vanishes there.  A set that the symmetry does not
// map onto itself (equal by accident, or a density of lower symmetry than the
// nuclei) stays as it is.  Density and energy do not change.
void align_orbitals(const Basis& basis, const Molecule& mol, ScfResult& r);

}  // namespace qm
