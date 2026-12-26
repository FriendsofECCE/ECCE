// SPDX-License-Identifier: ECL-2.0
// Which molecules have a mirror image of their own, and what a search says
// when the final optimisation moves a proton. No energies: the optimiser is a stand-in.
#include "../../src/xtb/conformers.hpp"

#include "../../src/qm/molecule.hpp"

#include <cstdio>
#include <sstream>

using namespace eccextb;

namespace {
int bad = 0;
void check(bool ok, const char* what, const std::string& detail = "") {
  std::printf("%s  %s %s\n", ok ? "ok  " : "FAIL", what, ok ? "" : detail.c_str());
  if (!ok) ++bad;
}

Molecule read(const char* text) {  // symbol x y z in angstrom
  std::istringstream in(text);
  Molecule m;
  std::vector<double> at;
  std::string symbol;
  double x, y, z;
  while (in >> symbol >> x >> y >> z) {
    for (int e = 1; e < 87; ++e)
      if (symbol == qm::element_symbol(e)) { m.z.push_back(e); break; }
    for (double v : {x, y, z}) at.push_back(v / 0.529177210903);
  }
  m.xyz = Eigen::Map<Eigen::Matrix3Xd>(at.data(), 3, Eigen::Index(at.size() / 3));
  return m;
}

// 2,3-difluorobutane
const char* kMeso =
    "C -0.510 1.440 0.000\n"
    "C 0.000 0.000 0.000\n"
    "C 1.530 0.000 0.000\n"
    "C 2.053 -1.438 0.000\n"
    "F -0.453 -0.657 1.138\n"
    "H -0.355 -0.515 -0.893\n"
    "F 1.983 0.657 -1.138\n"
    "H 1.885 0.515 0.893\n"
    "H -0.152 1.962 -0.887\n"
    "H -1.600 1.449 -0.000\n"
    "H -0.152 1.962 0.887\n"
    "H 1.700 -1.963 -0.887\n"
    "H 3.143 -1.438 0.000\n"
    "H 1.700 -1.963 0.887\n";
const char* kChiral =
    "C -0.510 1.440 0.000\n"
    "C 0.000 0.000 0.000\n"
    "C 1.530 0.000 0.000\n"
    "C 2.053 -1.438 0.000\n"
    "F -0.453 -0.657 1.138\n"
    "H -0.355 -0.515 -0.893\n"
    "F 1.983 0.657 1.138\n"
    "H 1.885 0.515 -0.893\n"
    "H -0.152 1.962 -0.887\n"
    "H -1.600 1.449 -0.000\n"
    "H -0.152 1.962 0.887\n"
    "H 1.700 -1.963 -0.887\n"
    "H 3.143 -1.438 0.000\n"
    "H 1.700 -1.963 0.887\n";
// The zwitterion of glycine
const char* kGlycine =
    "C 0.000 0.000 0.000\n"
    "C 1.550 0.000 0.000\n"
    "N -0.520 1.400 0.000\n"
    "O 2.098 1.123 0.000\n"
    "O 2.098 -1.123 0.000\n"
    "H -0.355 -0.515 -0.893\n"
    "H -0.355 -0.515 0.893\n"
    "H -0.189 1.899 -0.838\n"
    "H -1.550 1.393 -0.000\n"
    "H -0.189 1.899 0.838\n";
}  // namespace

int main() {
  const Molecule meso = read(kMeso), one = read(kChiral), glycine = read(kGlycine);
  check(!chiral(meso, bondGraph(meso)), "a meso compound is its own mirror image");
  check(chiral(one, bondGraph(one)), "two centres of the same hand are not");
  check(!chiral(glycine, bondGraph(glycine)), "a molecule without a centre is its own mirror image");

  // The final stage takes H8 from the nitrogen to the nearest oxygen.
  const auto moves = [](const Molecule& m, bool coarse) {
    Optimised o{m, -1, true};
    if (coarse) return o;
    const int to = (m.xyz.col(3) - m.xyz.col(2)).norm() < (m.xyz.col(4) - m.xyz.col(2)).norm() ? 3 : 4;
    const Eigen::Vector3d away = (m.xyz.col(to) - m.xyz.col(1)).normalized();
    o.mol.xyz.col(7) = m.xyz.col(to) + 1.8 * away;
    return o;
  };
  std::ostringstream os;
  std::string said;
  try { searchConformers(glycine, SearchOptions(), moves, os); } catch (const std::exception& e) { said = e.what(); }
  check(said.find("H8 moved from N3 to O") != std::string::npos && said.find("broke") == std::string::npos,
        "a proton that moved in the final stage is named", said);
  std::printf("      %s\n", said.c_str());

  const auto never = [](const Molecule& m, bool coarse) { return Optimised{m, -1, coarse}; };
  said.clear();
  try { searchConformers(glycine, SearchOptions(), never, os); } catch (const std::exception& e) { said = e.what(); }
  check(said.find("converged") != std::string::npos, "no convergence is told as that", said);
  return bad ? 1 : 0;
}
