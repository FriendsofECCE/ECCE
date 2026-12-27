// Density fitting (resolution of the identity, Coulomb metric): products of
// two basis functions are expanded in an auxiliary set, (ij|kl) ~ sum_PQ
// (ij|P) (P|Q)^-1 (Q|kl), so that the three-index tensor B = L^-1 (P|ij),
// with (P|Q) = L L^T, replaces the four-index integrals.
#pragma once
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "basis.hpp"
#include "card.hpp"
#include "integrals.hpp"

namespace qm {

// The fitting set used with an orbital basis; empty when none has been shown
// to suit it.
std::string fitting_set_for(const std::string& orbital_basis);
// The orbital sets that have one, for messages.
std::string fitting_orbital_sets();

class DfStore : public TwoElectron {
 public:
  // Throws qm::Error for an orbital basis without a fitting set, an element
  // the set does not cover, Cartesian d functions, or no basis library.
  // set: the fitting set by library name; empty takes fitting_set_for().
  explicit DfStore(Basis& b, double max_bytes = 12e9, const std::string& set = "");
  void jk(const std::vector<Mat>& D, std::vector<Mat>& J, std::vector<Mat>& K, bool want_k = true) const override;
  void jk_rough(const std::vector<Mat>& D, std::vector<Mat>& J, std::vector<Mat>& K, bool want_k = true) const override;
  // Derivative of the fitted Coulomb and exact exchange energy with respect to
  // the nuclei at fixed orbitals, added to grad.  C: occupied orbitals, alpha
  // and beta, or one set that stands for both spins of a closed shell.
  void gradient(Basis& b, const std::vector<Mat>& C, const Mat& Dt, double exx, std::vector<double>& grad) const;
  // The same for the second derivatives: H += d2E/dxdy at fixed orbitals, and
  // Fx[s][x] += d(J - exx K_s)/dx, the derivative Fock matrix of each set in C.
  void hessian(Basis& b, const std::vector<Mat>& C, const Mat& Dt, double exx, Mat& H, std::vector<std::vector<Mat>>& Fx) const;
  // X(P,i; m) = sum_n B_P,mn C_n,i, as a (naux m) x nbf matrix.
  template <class Real>
  MatOf<Real> half_transform(const double* C, int m) const;
  // Made for these shells at these places?
  bool same_geometry(const Basis& b) const;
  int naux() const { return naux_; }
  const std::string& set_name() const { return set_; }
  // Null: the processor does everything (card.hpp).  drop_card() after an error.
  DfCard* card() const;
  void drop_card(const std::string& why) const;
  static double bytes_needed(int nbf, int naux) { return 8.0 * naux * nbf * (nbf + 1.0) / 2; }

 private:
  template <class Real>
  void build_jk(const std::vector<Mat>& D, std::vector<Mat>& J, std::vector<Mat>& K, bool want_k) const;
  int n_ = 0, naux_ = 0;
  std::string set_;
  std::vector<double> key_;  // shells and centres of the orbital basis
  Mat B_;  // naux x pairs; a pair without overlap has no column
  std::vector<std::pair<int, int>> pairs_;                  // i >= j of each column
  std::vector<int> col_;                                    // of i(i+1)/2 + j, or -1
  std::vector<std::vector<std::pair<int, int>>> partners_;  // per function: (other one, column)
  Mat L_;  // (P|Q) = L L^T
  mutable std::shared_ptr<DfCard> card_;
  mutable bool asked_card_ = false;
  struct Fit;
  Fit fit_density(const std::vector<Mat>& C, const Mat& Dt, double exx) const;
};

// J and K of first-order densities W C^T + C W^T times C, for the CPHF
// equations; what depends on C alone is made once.
class DfResponse {
 public:
  DfResponse(const DfStore& s, std::vector<Mat> C, double exx);
  // out[s] = (J(sum_s' w D_s') - exx K(D_s)) C_s, w the weight of a spin set.
  void apply(const std::vector<const Mat*>& W, double w, std::vector<Mat>& out) const;
  // Single precision from here on, or double again: 1e-7 of the response, for
  // the iterations.
  void single(bool on);

 private:
  template <class Real>
  struct Half { std::vector<MatOf<Real>> X, b; };
  template <class Real>
  void set(Half<Real>& h);
  template <class Real>
  void apply(const Half<Real>& h, const std::vector<const Mat*>& W, double w, std::vector<Mat>& out) const;
  const DfStore& s_;
  std::vector<Mat> C_;
  Half<double> double_;
  Half<float> single_;
  mutable bool on_card_ = false;
  double exx_;
};

// Shells of the orbital and the auxiliary basis in one libcint environment:
// auxiliary shell P is shell ns + P.
struct JointBasis {
  std::unique_ptr<Basis> aux;
  std::vector<int> bas;
  std::vector<double> env;
  int ns = 0, nx = 0;
  explicit JointBasis(Basis& orbital, const std::string& set = "");
};

}  // namespace qm
