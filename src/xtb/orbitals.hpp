// SPDX-License-Identifier: ECL-2.0
// The orbitals of one geometry's iterations: F C = S C e.
#pragma once
#include <Eigen/Dense>

namespace eccextb {

class Orbitals {
 public:
  explicit Orbitals(const Eigen::MatrixXd& s);  // throws if s is not positive definite
  // All orbitals and their energies.
  void diagonalise(const Eigen::MatrixXd& f);
  // Only the space of the first nocc orbitals, by turning the last ones: a few
  // matrix products, which are faster than a diagonalisation and use every
  // thread. The orbitals are then no eigenvectors and energies() is out of
  // date. error: largest element of f left between occupied and empty. False,
  // with nothing changed, if f is too far from the last one.
  bool turn(const Eigen::MatrixXd& f, int nocc, double error);
  const Eigen::MatrixXd& c() const { return c_; }
  const Eigen::VectorXd& energies() const { return e_; }

 private:
  Eigen::LLT<Eigen::MatrixXd> s_;
  Eigen::MatrixXd c_;
  Eigen::VectorXd e_;
};
}  // namespace eccextb
