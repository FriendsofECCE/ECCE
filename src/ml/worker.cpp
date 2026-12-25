#include "worker.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <vector>

#include "evaluator.hpp"
#ifdef _WIN32
#include <io.h>
#define fdopen _fdopen
#endif

namespace eccml {
namespace {

namespace fs = std::filesystem;

// The names are those of the panel (scripts/codereg/mlptheory.py); the files
// are as mace-torch names them in its cache: letters, digits and "_" only.
struct Published { const char *name, *file, *licence; };
const Published kPublished[] = {
    {"medium-mpa-0", "mace-mpa-0-medium.model", "MIT"},
    {"medium-0b3", "mace-mp-0b3-medium.model", "MIT"},
    {"small", "2023-12-10-mace-128-L0_energy_epoch-249.model", "MIT"},
    {"medium", "2023-12-03-mace-128-L1_epoch-199.model", "MIT"},
    {"large", "MACE_MPtrj_2022.9.model", "MIT"},
    {"medium-omat-0", "mace-omat-0-medium.model", "ASL"},
    {"small-omat-0", "mace-omat-0-small.model", "ASL"},
    {"mace-matpes-pbe-0", "MACE-matpes-pbe-omat-ft.model", "ASL"},
    {"mace-matpes-r2scan-0", "MACE-matpes-r2scan-omat-ft.model", "ASL"}};

std::string cacheName(const std::string& file) {
  std::string s;
  for (char c : file) if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') s += c;
  return s;
}

std::vector<fs::path> modelFolders() {
  std::vector<fs::path> out;
  const auto add = [&](const char* variable, const char* below) {
    const char* v = std::getenv(variable);
    if (v && *v) out.push_back(*below ? fs::path(v) / below : fs::path(v));
  };
  add("ECCE_ML_MODELS", "");
  add("XDG_CACHE_HOME", "mace");
  add("HOME", ".cache/mace");
  add("HOME", "ecce-mlp/cache/mace");  // ecce-mlp-setup's default folder
  add("USERPROFILE", ".cache/mace");
  return out;
}

}  // namespace

std::string findModel(const std::string& name, std::string* licence) {
  for (const Published& p : kPublished) {
    if (name != p.name) continue;
    if (licence) *licence = p.licence;
    std::string tried;
    for (const fs::path& d : modelFolders()) {
      for (const std::string& f : {cacheName(p.file), std::string(p.file)}) {
        std::error_code ec;
        if (fs::is_regular_file(d / f, ec)) return (d / f).u8string();
      }
      tried += "\n  " + d.u8string();
    }
    throw std::runtime_error("The file of the model " + name + " (" + p.file + ") is not on this machine. Folders searched:" + tried +
                             "\nECCE-ML does not download models. Download the file from the MACE project "
                             "(github.com/ACEsuit/mace-foundations) into one of these folders, or select \"Python environment\" as the program.");
  }
  throw std::runtime_error("ECCE-ML does not know the model " + name + ". Select \"Python environment\" as the program for this model.");
}

int runWorker() {
  FILE* reply = fdopen(3, "w");
  if (!reply) { std::fprintf(stderr, "ecce-ml --worker is started by ecce-mlp-driver.\n"); return 2; }
  const auto refuse = [&](std::string text) {
    std::printf("ecce-ml: ERROR: %s\n", text.c_str());
    std::fflush(stdout);
    std::fputs("error\tthe model could not be loaded (see above)\n", reply);
    std::fflush(reply);
    return 1;
  };
  std::string line, word, model, precision, dispersion;
  long n = 0;
  int periodic = 0;
  std::getline(std::cin, line);
  std::istringstream head(line);
  if (!(head >> word >> n >> periodic >> model >> precision >> dispersion) || word != "init" || n < 1) return refuse("bad init line");
  Structure s;
  std::unique_ptr<Evaluator> e;
  std::string licence, file;
  try {
    std::getline(std::cin, line);
    std::istringstream symbols(line);
    while (symbols >> word) {
      s.z.push_back(atomicNumber(word));
      if (!s.z.back()) throw std::runtime_error("Unknown element: " + word);
    }
    if (long(s.z.size()) != n) throw std::runtime_error("bad list of elements");
    s.x.resize(n);
    if (periodic) s.periodic = {{true, true, true}};
    if (dispersion == "on") throw std::runtime_error("ECCE-ML has no D3 dispersion. Clear that setting, or select \"Python environment\" as the program.");
    if (precision != "float32" && precision != "float64") throw std::runtime_error("The precision must be float32 or float64.");
    file = findModel(model, &licence);
    std::shared_ptr<const Model> m;
    try {
      m = std::make_shared<const Model>(file);
    } catch (const std::exception& x) {
      throw std::runtime_error("ECCE-ML cannot read the model " + model + ": " + x.what() + "\nSelect \"Python environment\" as the program for this model.");
    }
    for (size_t k = 0; k < s.z.size(); ++k)
      if (m->elementOf(s.z[k]) < 0) throw std::runtime_error("The model " + model + " has no parameters for atomic number " + std::to_string(s.z[k]) + ".");
    e = Evaluator::create(m, precision == "float32");
  } catch (const std::exception& x) {
    return refuse(x.what());
  }
  std::printf("ECCE-ML evaluates the MACE potentials [1]; the published MACE-MP models are described in [2].\n"
              "  [1] I. Batatia, D. P. Kovacs, G. N. C. Simm, C. Ortner, G. Csanyi, Adv. Neural Inf. Process. Syst. 35 (2022).\n"
              "  [2] I. Batatia et al., arXiv:2401.00096.\n");
  std::fflush(stdout);
  std::fprintf(reply, "ok\tMACE %s\tECCE-ML 1.0\t%s\t%s\n", model.c_str(), licence.c_str(), fs::u8path(file).parent_path().u8string().c_str());
  std::fflush(reply);
  while (std::getline(std::cin, line) && line == "eval") {
    std::string cell, positions;
    std::getline(std::cin, cell);
    std::getline(std::cin, positions);
    try {
      std::istringstream c(cell), p(positions);
      if (periodic) for (auto& v : s.cell) for (double& q : v) if (!(c >> q)) throw std::runtime_error("bad cell");
      for (auto& v : s.x) for (double& q : v) if (!(p >> q)) throw std::runtime_error("bad positions");
      const Result r = e->compute(s, true);
      std::fprintf(reply, "ok %.17g\n", r.energy);
      for (const auto& f : r.forces) std::fprintf(reply, "%.17g %.17g %.17g ", f[0], f[1], f[2]);
      const auto& t = r.stress;  // Voigt: xx yy zz yz xz xy
      if (periodic) std::fprintf(reply, "\n%.17g %.17g %.17g %.17g %.17g %.17g\n", t[0][0], t[1][1], t[2][2], t[1][2], t[0][2], t[0][1]);
      else std::fputs("\nnone\n", reply);
      std::fflush(reply);
    } catch (const std::exception& x) {
      std::fprintf(reply, "error %s\n", x.what());
      std::fflush(reply);
      return 1;
    }
  }
  return 0;
}

}  // namespace eccml
