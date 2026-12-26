// SPDX-License-Identifier: ECL-2.0
#pragma once
#include "../qm/molecule.hpp"

#include <Eigen/Dense>
#include <string>
#include <vector>

namespace eccextb {

// The levels are given in eV: this value, not the present CODATA one, is part of
// the method (the difference is about 1e-6 hartree for caffeine).
constexpr double kHartreeInEV = 27.21138505;
constexpr double kBohrInAngstrom = 0.52917721092;

struct Molecule {
  std::vector<int> z;
  Eigen::Matrix3Xd xyz;  // bohr
  int charge = 0;
  int unpaired = -1;     // -1: 0 or 1, by the number of electrons
  int size() const { return int(z.size()); }
};

Molecule readXyz(const std::string& path);  // throws std::runtime_error
qm::Molecule toQm(const Molecule& m);      // for the parts shared with ecce-qm
}  // namespace eccextb
