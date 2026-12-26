#include "lebedev.hpp"
#include <iterator>
#include <string>
#include "common.hpp"

namespace qm {
namespace {
#include "lebedev_data.inc"
}  // namespace

const std::vector<LebEntry>& lebedev_table() {
  static const std::vector<LebEntry> table(std::begin(leb_registry), std::end(leb_registry));
  return table;
}

std::vector<int> lebedev_sizes() {
  std::vector<int> v;
  for (const auto& e : lebedev_table()) v.push_back(e.npts);
  return v;
}

std::vector<std::array<double, 4>> lebedev_rule(int npts) {
  for (const auto& e : lebedev_table())
    if (e.npts == npts) {
      std::vector<std::array<double, 4>> v(npts);
      for (int i = 0; i < npts; ++i) for (int c = 0; c < 4; ++c) v[i][c] = e.data[i][c];
      return v;
    }
  throw Error("no Lebedev grid with " + std::to_string(npts) + " points");
}

}  // namespace qm
