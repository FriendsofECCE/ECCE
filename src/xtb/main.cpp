// ecce-xtb FILE.xyz [--chrg N] [--uhf N] [--etemp K] [--no-multipoles] [--no-dispersion]
#include "data.hpp"
#include "gfn2.hpp"

#include <cstdio>
#include <cstring>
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

int main(int argc, char** argv) try {
  using namespace eccextb;
  std::string file;
  int charge = 0, unpaired = -1;
  Options opt;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    const auto value = [&] {
      if (i + 1 >= argc) throw std::runtime_error(a + " needs a value");
      return std::string(argv[++i]);
    };
    if (a == "--chrg") charge = std::stoi(value());
    else if (a == "--uhf") unpaired = std::stoi(value());
    else if (a == "--etemp") opt.temperature = std::stod(value());
    else if (a == "--no-multipoles") opt.multipoles = false;
    else if (a == "--no-dispersion") opt.dispersion = false;
    else if (a[0] != '-' && file.empty()) file = a;
    else throw std::runtime_error("unknown option " + a);
  }
  if (file.empty()) throw std::runtime_error("usage: ecce-xtb FILE.xyz [--chrg N] [--uhf N]");
  Molecule mol = readXyz(file);
  mol.charge = charge;
  mol.unpaired = unpaired;
  const Result r = singlePoint(mol, opt);
  const Energies& e = r.e;
  std::printf("%-22s %18.12f Eh\n", "total energy", e.total());
  std::printf("%-22s %18.12f Eh\n", "SCC energy", e.electronic());
  std::printf("%-22s %18.12f Eh\n", "isotropic ES", e.isotropic);
  std::printf("%-22s %18.12f Eh\n", "anisotropic ES", e.anisotropic);
  std::printf("%-22s %18.12f Eh\n", "anisotropic XC", e.anisotropicXC);
  std::printf("%-22s %18.12f Eh\n", "dispersion", e.dispersion);
  std::printf("%-22s %18.12f Eh\n", "repulsion energy", e.repulsion);
  std::printf("%-22s %18.12f eV\n", "HOMO-LUMO gap", r.gap * kHartreeInEV);
  std::printf("%-22s %d\n", "iterations", r.iterations);
  std::printf("atomic charges\n");
  for (int i = 0; i < mol.size(); ++i) std::printf("%4d %12.8f\n", mol.z[i], r.charges[i]);
  if (!r.converged) {
    std::fprintf(stderr, "ecce-xtb: the charges did not converge\n");
    return 2;
  }
  return 0;
} catch (const std::exception& e) {
  std::fprintf(stderr, "ecce-xtb: %s\n", e.what());
  return 1;
}
