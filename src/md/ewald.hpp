// Coulomb interactions: Ewald summation in a box (conducting surroundings),
// the plain double sum without one.
#pragma once
#include <vector>
#include "forces.hpp"

namespace md {

// The accuracy eps is the size of the first neglected contribution relative
// to the bare 1/r, the same in both halves: exp(-(alpha rc)^2) = eps and
// exp(-(kmax / 2 alpha)^2) = eps.
double ewald_alpha(double cutoff, double accuracy);
double ewald_kmax(double cutoff, double accuracy);

// g(s) = erf(alpha r)/r as a function of s = r^2, smooth down to s = 0, as
// cubic Hermite pieces.  The derivative is the one of the interpolant, so
// forces belong to the energy exactly.
class ErfTable {
 public:
  ErfTable() = default;
  ErfTable(double alpha, double rmax);
  void eval(double s, double& g, double& dg) const {
    const double u = s * inv_;
    const int i = static_cast<int>(u);
    const double t = u - i;
    const double* c = &c_[4 * static_cast<size_t>(i)];
    g = c[0] + t * (c[1] + t * (c[2] + t * c[3]));
    dg = (c[1] + t * (2.0 * c[2] + 3.0 * t * c[3])) * inv_;
  }
 private:
  std::vector<double> c_;
  double inv_ = 0;
};

// Reciprocal-space sum, self energy and, for a charged cell, the uniform
// neutralising background.  The real-space part is in the pair loop.
class EwaldReciprocal : public ForceTerm {
 public:
  EwaldReciprocal(double cutoff, double accuracy)
      : alpha_(ewald_alpha(cutoff, accuracy)), kmax_(ewald_kmax(cutoff, accuracy)) {}
  void add(const System& s, const NeighborList&, ForceResult& out) override;
 private:
  struct Row { int nx, ny; size_t first, last; };   // k vectors of one (nx, ny)
  struct K { int nz; Vec3 k; double a; };
  void setup(const Vec3& box);
  double alpha_, kmax_;
  Vec3 box_;
  int n_[3] = {0, 0, 0};
  std::vector<Row> rows_;
  std::vector<K> ks_;
  std::vector<double> phase_[3][2];   // cos, sin of 2 pi n x / L, [n * natoms + i]
  ThreadForces tf_;
};

class DirectCoulomb : public ForceTerm {
 public:
  void add(const System& s, const NeighborList&, ForceResult& out) override;
 private:
  ThreadForces tf_;
};

}  // namespace md
