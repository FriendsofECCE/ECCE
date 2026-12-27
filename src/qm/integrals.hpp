// Gaussian integrals through libcint, and Coulomb/exchange matrices built
// from the in-core, 8-fold-packed two-electron integrals.
#pragma once
#include <array>
#include <vector>
#include "basis.hpp"
#include "common.hpp"

namespace qm {

struct OneElectron {
  Mat S, T, V;               // overlap, kinetic, nuclear attraction
  std::array<Mat, 3> dip;    // <i|r_k|j> about the origin (bohr)
};

OneElectron one_electron(Basis& b);

// Quartets whose Cauchy-Schwarz bound Q_IJ*Q_KL is below this are dropped.
// Each dropped integral is < 1e-12 Eh, far below the 1e-7 Eh the energy is
// held to, and a large molecule has most quartets below it.
constexpr double kSchwarzThreshold = 1e-12;

// Shell-pair bounds, ns*ns row-major.  deriv = false: Q_IJ = sqrt(max|(ij|ij)|).
// deriv = true: Q'_IJ = sqrt(max|(d_x i j|d_x i j)|) over x, y, z, which bounds
// the integrals with the derivative on the first function of the pair.
std::vector<double> schwarz_bounds(Basis& b, bool deriv);

// While it lives, every two-electron integral of the basis, derivatives and
// shell-pair bounds included, is over erf(omega r)/r instead of 1/r.
class AttenuatedCoulomb {
 public:
  AttenuatedCoulomb(Basis& b, double omega);
  ~AttenuatedCoulomb();
  AttenuatedCoulomb(const AttenuatedCoulomb&) = delete;
  AttenuatedCoulomb& operator=(const AttenuatedCoulomb&) = delete;

 private:
  Basis& b_;
  double before_;
};

// Coulomb and exchange matrices from stored integrals, exact or fitted (df.hpp).
class TwoElectron {
 public:
  virtual ~TwoElectron() = default;
  // J_ij = sum_kl (ij|kl) D_kl ; K_ik = sum_jl (ij|kl) D_jl, one pair per D.
  // D must be symmetric.  If want_k is false, K is left empty.
  virtual void jk(const std::vector<Mat>& D, std::vector<Mat>& J, std::vector<Mat>& K, bool want_k = true) const = 0;
  // The same, where 1e-6 is good enough and single precision may be faster.
  virtual void jk_rough(const std::vector<Mat>& D, std::vector<Mat>& J, std::vector<Mat>& K, bool want_k = true) const { jk(D, J, K, want_k); }
};

// All (ij|kl) with i>=j, k>=l, ij>=kl, ij = i(i+1)/2 + j.
class EriStore : public TwoElectron {
 public:
  // max_bytes guards against a molecule too large for in-core storage.
  // omega > 0: over erf(omega r)/r.
  EriStore(Basis& b, double max_bytes = 12e9, double omega = 0);
  static double bytes_needed(int nbf);

  void jk(const std::vector<Mat>& D, std::vector<Mat>& J, std::vector<Mat>& K, bool want_k = true) const override;

  // The same with D[nsym..] antisymmetric: their K is antisymmetric too and
  // their J is not to be used.  For excited states, whose
  // exchange needs a density that is not symmetric.
  void jk_mixed(const std::vector<Mat>& D, int nsym, std::vector<Mat>& J, std::vector<Mat>& K) const {
    contract(D, nsym, J, K, true);
  }
  double get(int i, int j, int k, int l) const;
  int nbf() const { return n_; }
  // (ij|kl) at [IJ (IJ+1)/2 + KL], IJ = i(i+1)/2 + j >= KL; for transformations.
  const double* packed() const { return v_.data(); }

 private:
  void contract(const std::vector<Mat>& D, int nsym, std::vector<Mat>& J, std::vector<Mat>& K, bool want_k) const;
  int n_;
  std::vector<double> v_;
};

}  // namespace qm
