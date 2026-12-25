// ecce-ml: energy, forces and stress of a structure from a MACE model file.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "evaluator.hpp"
#include "worker.hpp"
#ifdef _OPENMP
#include <omp.h>
#endif
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#endif

using namespace eccml;

namespace {

const char* const kSymbols[] = {
    "X",  "H",  "He", "Li", "Be", "B",  "C",  "N",  "O",  "F",  "Ne", "Na", "Mg", "Al", "Si", "P",  "S",  "Cl", "Ar", "K",
    "Ca", "Sc", "Ti", "V",  "Cr", "Mn", "Fe", "Co", "Ni", "Cu", "Zn", "Ga", "Ge", "As", "Se", "Br", "Kr", "Rb", "Sr", "Y",
    "Zr", "Nb", "Mo", "Tc", "Ru", "Rh", "Pd", "Ag", "Cd", "In", "Sn", "Sb", "Te", "I",  "Xe", "Cs", "Ba", "La", "Ce", "Pr",
    "Nd", "Pm", "Sm", "Eu", "Gd", "Tb", "Dy", "Ho", "Er", "Tm", "Yb", "Lu", "Hf", "Ta", "W",  "Re", "Os", "Ir", "Pt", "Au",
    "Hg", "Tl", "Pb", "Bi", "Po", "At", "Rn", "Fr", "Ra", "Ac", "Th", "Pa", "U",  "Np", "Pu", "Am", "Cm", "Bk", "Cf", "Es",
    "Fm", "Md", "No", "Lr", "Rf", "Db", "Sg", "Bh", "Hs", "Mt", "Ds", "Rg", "Cn", "Nh", "Fl", "Mc", "Lv", "Ts", "Og"};
constexpr int kElements = int(sizeof kSymbols / sizeof *kSymbols);

const char kUsage[] =
    "ecce-ml MODEL FILE.xyz [options]\n"
    "Energy, forces and stress of a structure from a MACE model file, as PyTorch wrote it.\n"
    "A crystal has its cell in the second line of the XYZ file, in Angstrom:\n"
    "    Lattice=\"ax ay az bx by bz cx cy cz\"  and, unless all three directions repeat, pbc=\"T T F\"\n"
    "  --single       32-bit numbers: faster, energies to about 1e-6 eV per atom\n"
    "  --threads N    processor cores to use (default: all)\n"
    "  --energy       the energy only\n"
    "  --repeat N     compute N times and print the time of one\n"
    "ecce-ml --worker    answers ecce-mlp-driver (optimisation, dynamics, vibrations)\n";

std::string quoted(const std::string& line, const std::string& key) {
  const size_t at = line.find(key + "=\"");
  if (at == std::string::npos) return "";
  const size_t from = at + key.size() + 2, to = line.find('"', from);
  if (to == std::string::npos) throw std::runtime_error("The second line of the XYZ file has an open quotation mark.");
  return line.substr(from, to - from);
}

Structure readXyz(const std::string& path) {
  std::ifstream in(std::filesystem::u8path(path));
  if (!in) throw std::runtime_error("The structure file cannot be opened: " + path);
  std::string line, comment;
  long n = 0;
  std::getline(in, line);
  if (!(std::istringstream(line) >> n) || n < 1) throw std::runtime_error("The first line of the XYZ file is not a number of atoms.");
  std::getline(in, comment);
  Structure s;
  const std::string cell = quoted(comment, "Lattice"), pbc = quoted(comment, "pbc");
  if (!cell.empty()) {
    std::istringstream f(cell);
    for (auto& v : s.cell) for (double& q : v) if (!(f >> q)) throw std::runtime_error("Lattice in the XYZ file needs nine numbers.");
    s.periodic = {{true, true, true}};
    if (!pbc.empty()) {
      std::istringstream g(pbc);
      for (bool& p : s.periodic) { std::string w; g >> w; p = w == "T" || w == "True" || w == "1"; }
    }
  }
  for (long k = 0; k < n; ++k) {
    std::string name;
    std::array<double, 3> x{};
    if (!std::getline(in, line) || !(std::istringstream(line) >> name >> x[0] >> x[1] >> x[2]))
      throw std::runtime_error("Atom " + std::to_string(k + 1) + " of the XYZ file cannot be read.");
    const int z = atomicNumber(name);
    if (z == 0) throw std::runtime_error("Unknown element in the XYZ file: " + name);
    s.z.push_back(z);
    s.x.push_back(x);
  }
  return s;
}

int run(const std::vector<std::string>& argv) {
  const int argc = int(argv.size());
  if (argc == 2 && argv[1] == "--worker") return runWorker();
  std::vector<std::string> files;
  bool single = false, gradient = true;
  int repeat = 1;
  for (int k = 1; k < argc; ++k) {
    const std::string a = argv[k];
    const auto number = [&] {
      const int v = k + 1 < argc ? std::atoi(argv[++k].c_str()) : 0;
      if (v < 1) throw std::runtime_error(a + " needs a number of at least 1.");
      return v;
    };
    if (a == "--single") single = true;
    else if (a == "--energy") gradient = false;
    else if (a == "--repeat") repeat = number();
    else if (a == "--threads") {
      const int t = number();
#ifdef _OPENMP
      omp_set_num_threads(t);
#else
      (void)t;
#endif
    } else if (a == "--help" || a == "-h") { std::fputs(kUsage, stdout); return 0; }
    else if (a.size() > 1 && a[0] == '-') throw std::runtime_error("Unknown option: " + a);
    else files.push_back(a);
  }
  if (files.size() != 2) { std::fputs(kUsage, stderr); return 2; }
  const Structure s = readXyz(files[1]);
  const auto e = Evaluator::create(std::make_shared<const Model>(files[0]), single);
  Result r = e->compute(s, gradient);
  if (repeat > 1) {
    const auto t0 = std::chrono::steady_clock::now();
    for (int k = 0; k < repeat; ++k) r = e->compute(s, gradient);
    std::printf("time %.4f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / repeat);
  }
  std::printf("energy %.10f eV\n", r.energy);
  if (!gradient) return 0;
  std::printf("forces eV/Angstrom\n");
  for (size_t k = 0; k < s.z.size(); ++k) std::printf("%-2s %16.10f %16.10f %16.10f\n", kSymbols[s.z[k]], r.forces[k][0], r.forces[k][1], r.forces[k][2]);
  if (s.periodic[0] && s.periodic[1] && s.periodic[2]) {
    std::printf("stress eV/Angstrom^3 (positive: the crystal wants to shrink)\n");
    for (const auto& v : r.stress) std::printf("   %16.10f %16.10f %16.10f\n", v[0], v[1], v[2]);
  }
  return 0;
}

// UTF-8, on Windows too, where main() gets the letters of the code page only.
std::vector<std::string> arguments(int argc, char** argv) {
#ifdef _WIN32
  (void)argv;
  std::vector<std::string> out;
  if (LPWSTR* w = CommandLineToArgvW(GetCommandLineW(), &argc)) {
    for (int k = 0; k < argc; ++k) out.push_back(std::filesystem::path(w[k]).u8string());
    LocalFree(w);
  }
  return out;
#else
  return {argv, argv + argc};
#endif
}

}  // namespace

int eccml::atomicNumber(const std::string& symbol) {
  for (int e = 1; e < kElements; ++e) if (symbol == kSymbols[e]) return e;
  return 0;
}

int main(int argc, char** argv) {
  try {
    return run(arguments(argc, argv));
  } catch (const std::exception& e) {
    std::fprintf(stderr, "ecce-ml: %s\n", e.what());
    return 1;
  }
}
