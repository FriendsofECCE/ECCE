// ecce-ml: energy, forces and stress of a structure from a MACE model file.
#include <algorithm>
#include <cmath>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include "util/Filesystem.H"
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "evaluator.hpp"
#include "published.hpp"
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

const char kUsage[] =
    "ecce-ml MODEL FILE.xyz [options]\n"
    "Energy, forces and stress of a structure from a MACE model file, as PyTorch wrote it.\n"
    "A crystal has its cell in the second line of the XYZ file, in Angstrom:\n"
    "    Lattice=\"ax ay az bx by bz cx cy cz\"  and, unless all three directions repeat, pbc=\"T T F\"\n"
    "  --card         on an NVIDIA graphics card, 32-bit numbers\n"
    "  --single       32-bit numbers: faster, energies to about 1e-6 eV per atom\n"
    "  --threads N    processor cores to use (default: all)\n"
    "  --energy       the energy only\n"
    "  --repeat N     compute N times and print the time of one\n"
    "Optimisation, dynamics and vibrations: ecce-mlp-driver, with engine=ecce-ml in its input.\n";

// The value of key="..." in the second line; a cell written in another way is
// an error, not a molecule.
std::string quoted(const std::string& line, const std::string& key) {
  const auto lower = [](std::string s) { for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c))); return s; };
  const std::string low = lower(line), name = lower(key);
  size_t at = low.find(name);
  for (; at != std::string::npos; at = low.find(name, at + 1)) {
    const size_t next = low.find_first_not_of(" \t", at + name.size());
    if ((at == 0 || !std::isalnum(static_cast<unsigned char>(low[at - 1]))) && next != std::string::npos && low[next] == '=') break;
  }
  if (at == std::string::npos) return "";
  if (line.compare(at, key.size() + 2, key + "=\"") != 0)
    throw std::runtime_error("The second line of the XYZ file has a cell that cannot be read: write " + key + "=\"...\", with quotation marks.");
  const size_t from = at + key.size() + 2, to = line.find('"', from);
  if (to == std::string::npos) throw std::runtime_error("The second line of the XYZ file has an open quotation mark.");
  return line.substr(from, to - from);
}

Structure readXyz(const std::string& path) {
  std::ifstream in(ecce::fs::u8path(path));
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
    std::string more;
    for (auto& v : s.cell) for (double& q : v) if (!(f >> q)) throw std::runtime_error("Lattice in the XYZ file needs nine numbers.");
    if (f >> more) throw std::runtime_error("Lattice in the XYZ file needs nine numbers.");
    s.periodic = {{true, true, true}};
  }
  if (!pbc.empty()) {
    std::istringstream g(pbc);
    std::string w;
    for (bool& p : s.periodic) {
      g >> w;
      const bool yes = w == "T" || w == "True" || w == "1";
      if (!g || (!yes && w != "F" && w != "False" && w != "0")) throw std::runtime_error("pbc in the XYZ file needs three letters T or F.");
      if (yes && cell.empty()) throw std::runtime_error("The XYZ file has pbc but no Lattice=\"...\".");
      p = yes;
    }
    if (g >> w) throw std::runtime_error("pbc in the XYZ file needs three letters T or F.");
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
  std::vector<std::string> files;
  bool single = false, gradient = true;
  int card = 0;
  int repeat = 1;
  for (int k = 1; k < argc; ++k) {
    const std::string a = argv[k];
    const auto number = [&] {
      const int v = k + 1 < argc ? std::atoi(argv[++k].c_str()) : 0;
      if (v < 1) throw std::runtime_error(a + " needs a number of at least 1.");
      return v;
    };
    if (a == "--single") single = true;
    else if (a == "--card") card = 1;
    else if (a == "--card-on-processor") card = 2;  // the card's kernels, for tests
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
  const auto model = std::make_shared<const Model>(files[0]);
  const auto e = card ? createOnCard(model, card == 2) : Evaluator::create(model, single);
  if (card) std::printf("computing on %s\n", e->simd());
  Result r = e->compute(s, gradient);
  if (repeat > 1) {
    // The atoms move a little, as in dynamics; the last call is at the structure of the file.
    std::vector<double> time;
    for (int k = 0; k < repeat; ++k) {
      Structure t = s;
      if (k + 1 < repeat) for (size_t i = 0; i < t.x.size(); ++i) for (size_t d = 0; d < 3; ++d) t.x[i][d] += 0.02 * std::sin(0.2 * k + double(i) + 2.0 * double(d));
      const auto t0 = std::chrono::steady_clock::now();
      r = e->compute(t, gradient);
      time.push_back(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    }
    std::sort(time.begin(), time.end());
    std::printf("time %.4f s (median; fastest %.4f s)\n", time[time.size() / 2], time[0]);
  }
  std::printf("energy %.10f eV\n", r.energy);
  if (!gradient) return 0;
  std::printf("forces eV/Angstrom\n");
  for (size_t k = 0; k < s.z.size(); ++k) std::printf("%-2s %16.10f %16.10f %16.10f\n", symbolOf(s.z[k]), r.forces[k][0], r.forces[k][1], r.forces[k][2]);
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
    for (int k = 0; k < argc; ++k) out.push_back(ecce::fs::path(w[k]).u8string());
    LocalFree(w);
  }
  return out;
#else
  return {argv, argv + argc};
#endif
}

}  // namespace

int main(int argc, char** argv) {
  // An exception inside a parallel loop ends here, and it is the memory.
  std::set_terminate([] {
    std::fputs("ecce-ml: the calculation stopped; there is probably not enough memory for this structure.\n", stderr);
    std::fflush(stderr);
    std::_Exit(1);
  });
  try {
    return run(arguments(argc, argv));
  } catch (const std::exception& e) {
    std::fprintf(stderr, "ecce-ml: %s\n", e.what());
    return 1;
  }
}
