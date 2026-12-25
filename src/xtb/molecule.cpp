// SPDX-License-Identifier: LGPL-3.0-or-later
#include "molecule.hpp"

#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>

namespace eccextb {
Molecule readXyz(const std::string& path) {
  static const std::map<std::string, int> kSymbols = {{"H", 1}, {"C", 6},  {"N", 7},  {"O", 8},
                                                      {"F", 9}, {"P", 15}, {"S", 16}, {"Cl", 17}};
  std::ifstream in(path);
  std::string line;
  int n = 0;
  if (!std::getline(in, line) || !(std::istringstream(line) >> n) || n < 1 || !std::getline(in, line))
    throw std::runtime_error("cannot read " + path);
  Molecule m;
  m.xyz.resize(3, n);
  for (int i = 0; i < n; ++i) {
    std::string s;
    double x, y, z;
    if (!std::getline(in, line) || !(std::istringstream(line) >> s >> x >> y >> z))
      throw std::runtime_error("bad atom line in " + path);
    const auto it = kSymbols.find(s);
    if (it == kSymbols.end()) throw std::runtime_error("no GFN2-xTB parameters for element " + s);
    m.z.push_back(it->second);
    m.xyz.col(i) = Eigen::Vector3d(x, y, z) / kBohrInAngstrom;
  }
  return m;
}
}  // namespace eccextb
