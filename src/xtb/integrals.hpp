// Slater functions as sums of Gaussians, their overlap, and the dipole and
// quadrupole integrals with the operator's origin on the atom of the row.
#pragma once
#include "molecule.hpp"

#include <array>

namespace eccextb {

struct Shell {
  int atom, l, first;  // first: index of its first orbital
  int index;           // 0, 1, 2 within the atom
  std::vector<double> alpha, coeff;
  int size() const { return 2 * l + 1; }
};

struct Integrals {
  Eigen::MatrixXd s;
  std::array<Eigen::MatrixXd, 3> dipole;      // <row|(r-R)_a|col>, R = atom of row
  std::array<Eigen::MatrixXd, 6> quadrupole;  // xx yy zz xy xz yz
};

std::vector<Shell> makeShells(const Molecule& mol);
Integrals computeIntegrals(const Molecule& mol, const std::vector<Shell>& shells);
}  // namespace eccextb
