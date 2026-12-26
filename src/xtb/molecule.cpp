// SPDX-License-Identifier: ECL-2.0
#include "molecule.hpp"
#include "../qm/molecule.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>

namespace eccextb {
Molecule readXyz(const std::string& path) {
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
    m.z.push_back(qm::atomic_number(s));
    m.xyz.col(i) = Eigen::Vector3d(x, y, z) / kBohrInAngstrom;
  }
  return m;
}

qm::Molecule toQm(const Molecule& m) {
  qm::Molecule out;
  out.charge = m.charge;
  out.multiplicity = 1 + m.unpaired;
  for (int a = 0; a < m.size(); ++a) {
    qm::Atom atom;
    atom.Z = m.z[a];
    for (int k = 0; k < 3; ++k) atom.x[k] = m.xyz(k, a);
    out.atoms.push_back(atom);
  }
  return out;
}

}  // namespace eccextb
