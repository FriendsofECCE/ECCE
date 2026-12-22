#include "symmetry_cpp.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

// Command-line counterpart to cleansym.f. The input/output layout remains
// identical so SymmetryOps and the corpus runner can swap implementations.
int main() {
  int atomCount = 0;
  double threshold = 0.0;
  std::string group;
  if (!(std::cin >> atomCount)) return 1;
  if (atomCount > 2000) return 2;
  if (atomCount < 0 || !(std::cin >> threshold >> group)) return 1;

  std::vector<ecce_symmetry::Point> atoms(static_cast<std::size_t>(atomCount));
  for (auto& atom : atoms)
    if (!(std::cin >> atom[0] >> atom[1] >> atom[2])) return 1;

  const auto& names = ecce_symmetry::molecularGroups();
  std::vector<ecce_symmetry::Matrix> operations;
  if (std::find(names.begin(), names.end(), group) == names.end() ||
      !ecce_symmetry::molecularGroupOperations(group, operations))
    return ecce_symmetry::errorExit("cleansym: unsupported point group " + group, 3);
  const auto cleaned = ecce_symmetry::projectToSymmetry(atoms, operations);

  // In the frame that Find gives, Clean moves no atom by twice the threshold.
  // Far more means the wrong group or frame, and the result is no molecule.
  // The floor keeps a tight threshold from refusing an ordinary clean-up.
  const double limit = std::max(10.0 * threshold, 0.1);
  double farthest = 0.0;
  for (std::size_t n = 0; n < atoms.size(); ++n)
    farthest = std::max(farthest, std::hypot(cleaned[n][0] - atoms[n][0],
                                             cleaned[n][1] - atoms[n][1],
                                             cleaned[n][2] - atoms[n][2]));
  if (farthest > limit)
    return ecce_symmetry::errorExit(
        "cleansym: " + group + " would move an atom by " +
            std::to_string(farthest) + " A, more than " + std::to_string(limit),
        4);

  std::cout << std::setw(8) << atomCount << '\n' << std::scientific
            << std::setprecision(14);
  for (const auto& atom : cleaned) {
    for (double coordinate : atom) std::cout << std::setw(24) << coordinate;
    std::cout << '\n';
  }
  return 0;
}
