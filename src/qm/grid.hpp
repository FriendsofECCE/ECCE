// Molecular integration grid for DFT: Treutler-Ahlrichs (M4) radial points x
// Lebedev angular points per atom, with Becke atomic partition weights.
#pragma once
#include <array>
#include <vector>
#include <Eigen/Dense>
#include "molecule.hpp"

namespace qm {

struct Grid {
  std::vector<double> x, y, z, w;  // bohr; weights include r^2 and 4*pi
  std::vector<int> atom;           // the atom each point belongs to and moves with
  size_t size() const { return w.size(); }
};

// Becke's partition of space among the atoms, with his size adjustment.
// One object per thread: the calls share scratch space.
class BeckePartition {
 public:
  explicit BeckePartition(const Molecule& mol);
  // Share of atom A at the point p.
  double share(int A, const double* p);
  // g[3B+c] += f d ln(share of A at p)/dR_B, the point moving with atom A.
  void add_log_gradient(int A, const double* p, double f, double* g);
  // First and second derivatives for n points xyz (3 per point) that all move
  // with atom A: dw(g, x) = w_g d ln(share)/dx, n x 3 natm, and
  // H += sum_g w_g e_g d2(share)/dxdy / share, 3 natm x 3 natm, both
  // column-major; H is symmetric.
  void add_hessian(int A, int n, const double* xyz, const double* w, const double* e, double* dw, double* H);

 private:
  void cells(const double* p);
  const Molecule& mol_;
  int na_;
  std::vector<double> aij_, rij_;     // size adjustment, distances
  std::vector<double> d_, P_, u_, dB_;
  double sum_ = 0;
  Eigen::MatrixXd S_, X_, XT_, XX_;  // add_hessian: sum, outer products to come
  Eigen::VectorXd coef_;
};

// nrad radial points and nang Lebedev points per atom (nang must be one of
// the tabulated sizes, see lebedev_sizes()).  With prune, the angular grid is
// thinned close to the nucleus, where the density is nearly spherical; the
// full nang points are kept from half a Bragg radius outwards.
Grid make_grid(const Molecule& mol, int nrad, int nang, bool prune = true);
std::vector<int> lebedev_sizes();
// Rows {x, y, z, weight} of the npts-point Lebedev rule on the unit sphere
// (weights sum to 1).
std::vector<std::array<double, 4>> lebedev_rule(int npts);

}  // namespace qm
