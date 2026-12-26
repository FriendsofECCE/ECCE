// The Lebedev-Laikov rules on the unit sphere, tabulated in lebedev_data.inc.
#pragma once
#include <array>
#include <vector>

namespace qm {

struct LebEntry {
  int npts;
  int degree;
  const double (*data)[4];  // rows {x, y, z, weight}; the weights sum to 1
};
// By increasing number of points.
const std::vector<LebEntry>& lebedev_table();
std::vector<int> lebedev_sizes();
// Rows {x, y, z, weight} of the npts-point rule; throws if there is none.
std::vector<std::array<double, 4>> lebedev_rule(int npts);

}  // namespace qm
