// Implicit solvent: conductor-like polarisable continuum (CPCM) on a union-of-
// spheres cavity with smooth Gaussian surface charges.
//
// Sources (formulas re-derived and checked against ORCA 6.1.1 and the Born
// ion, tests/qm/unit_test.cpp and docs/claude/codereg/ecceqm-cpcm-solvent.md):
//  * Barone & Cossi, J. Phys. Chem. A 102, 1995 (1998): CPCM, K q = -f(eps) V.
//  * York & Karplus, J. Phys. Chem. A 103, 11060 (1999) and Scalmani & Frisch,
//    J. Chem. Phys. 132, 114110 (2010): Gaussian surface charges whose
//    self-interaction is divided by a switching function, so that the energy
//    is continuous when the cavity changes (SWIG/ISWIG).
#pragma once
#include <array>
#include <string>
#include <vector>
#include "common.hpp"
#include "molecule.hpp"

namespace qm {

// Static dielectric constant of a named solvent (case-insensitive); false if
// the name is unknown.
bool solvent_epsilon(const std::string& name, double& eps);
std::string solvent_names();  // "water, methanol, ..."

// Cavity radius of element Z in angstrom before scaling (Bondi; H 1.10 as in
// ORCA).  Throws for elements without a value.
double cavity_radius(int Z);

// Lebedev points for each atom that cover all spheres about as densely as
// carbon_points cover that of carbon.
std::vector<int> even_points(const Molecule& mol, int carbon_points);

// The surface charges of a molecule in a dielectric.
class Cpcm {
 public:
  // Spheres of cavity_radius(Z) * radius_scale on every atom, nang Lebedev
  // points on each.
  Cpcm(const Molecule& mol, double eps, double radius_scale = 1.2, int nang = 302);
  // A number of points for each atom, all of them sizes with positive weights.
  Cpcm(const Molecule& mol, double eps, double radius_scale, const std::vector<int>& nang);

  int size() const { return static_cast<int>(pos_.size()); }
  const std::vector<std::array<double, 3>>& points() const { return pos_; }  // bohr
  double factor() const { return f_; }                                        // f(eps)
  // Exposed fraction (switching function) of each point, in (0, 1].
  const std::vector<double>& weight() const { return F_; }
  // Potential of the nuclei at the points.
  Vec nuclear_potential(const Molecule& mol) const;
  // Charges q with A q = -f V; the energy of the polarised medium is q.V/2.
  Vec charges(const Vec& V) const;
  // Adds to g (3 per atom) the part of dE_pol/dx that does not involve the
  // electrons: q.dV_nuc/dx and q.(dA/dx).q/(2f), A q = -f V.  Points move with
  // their atom; the Gaussian exponents are fixed.
  void add_gradient(const Molecule& mol, const Vec& q, std::vector<double>& g) const;
  // The part of it that has no charges of the molecule: q.(dA/dx).q/(2f).
  void add_surface_gradient(const Molecule& mol, const Vec& q, std::vector<double>& g) const;
  int atom_of(int k) const { return atom_[k]; }
  // A^-1 Y column by column (charges(V) = solve(-f V)).
  Mat solve(const Mat& Y) const;
  // Analytic Hessian pieces with the electrons held fixed: adds
  // q.d2V_nuc/dxdy + q.(d2A/dxdy).q/(2f) to H, and returns U (points x 3N),
  // U(:,x) = f dV_nuc/dx + (dA/dx) q.  Points move with their atom.
  void add_hessian(const Molecule& mol, const Vec& q, Mat& H) const;
  Mat first_derivatives(const Molecule& mol, const Vec& q) const;

 private:
  double f_;
  std::vector<int> atom_;
  std::vector<double> R_;
  std::vector<std::array<double, 3>> pos_;
  std::vector<double> zeta_, F_;
  // Cholesky factor of F^1/2 A F^1/2, which stays finite as a point is switched
  // off (F -> 0).
  Mat L_;
};

}  // namespace qm
