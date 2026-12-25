#pragma once
#include <Eigen/Dense>
#include <string>
#include <vector>

namespace eccextb {

// The parameters were fitted with these older constants; newer ones move the
// energy of a molecule in the sixth decimal.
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
}  // namespace eccextb
