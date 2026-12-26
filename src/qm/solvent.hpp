// The implicit solvent of cavity.hpp coupled to the electrons of a basis set.
#pragma once
#include <vector>
#include "basis.hpp"
#include "cavity.hpp"
#include "common.hpp"
#include "molecule.hpp"

namespace qm {

// Surface charges coupled to the electrons of a basis set: V(D) at the points
// and the Fock contribution of a set of charges.
class CpcmField {
 public:
  // cache = false skips the per-point integral table (gradients only need V once).
  CpcmField(Basis& basis, const Molecule& mol, double eps, double radius_scale = 1.2, bool cache = true);
  const Cpcm& cavity() const { return cav_; }
  // Total potential (nuclei minus electrons of density Dt) at the points.
  Vec potential(const Mat& Dt);
  // Fock matrix term -sum_k q_k <mu|1/|r-r_k||nu> (both spins alike).
  Mat fock(const Vec& q);
  // Adds q.dV_el/dx (basis-centre and point derivatives of the electronic
  // potential) to g.
  void add_electronic_gradient(const Mat& Dt, const Vec& q, std::vector<double>& g);
  // Batched: electronic potential -<D|1/|r-r_k||> of each density (points x m),
  // and -sum_k Q(k,j) <mu|1/|r-r_k||nu> for each column j of Q.
  Mat electronic_potential(const std::vector<Mat>& D);
  std::vector<Mat> fock_many(const Mat& Q);
  // Reaction-field Fock response to first-order total densities D1.
  std::vector<Mat> response(const std::vector<Mat>& D1) { return fock_many(cav_.solve(-cav_.factor() * electronic_potential(D1))); }

 private:
  Basis& basis_;
  Cpcm cav_;
  Vec vnuc_;
  // <mu|1/|r-r_k||nu> per point, one row each, if it fits in memory; else
  // recomputed in every SCF cycle.
  Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic, Eigen::RowMajor> P_;
  bool cached_ = false;
  void point_matrix(int k, std::vector<double>& env, std::vector<double>& buf, std::vector<double>& cache, Mat& out) const;
};

}  // namespace qm
