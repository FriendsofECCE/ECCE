#include "published.hpp"

#include <cctype>
#include <cstdlib>
#include "util/Filesystem.H"
#include <stdexcept>

namespace eccml {
namespace {

namespace fs = ecce::fs;

const char* const kSymbols[] = {
    "X",  "H",  "He", "Li", "Be", "B",  "C",  "N",  "O",  "F",  "Ne", "Na", "Mg", "Al", "Si", "P",  "S",  "Cl", "Ar", "K",
    "Ca", "Sc", "Ti", "V",  "Cr", "Mn", "Fe", "Co", "Ni", "Cu", "Zn", "Ga", "Ge", "As", "Se", "Br", "Kr", "Rb", "Sr", "Y",
    "Zr", "Nb", "Mo", "Tc", "Ru", "Rh", "Pd", "Ag", "Cd", "In", "Sn", "Sb", "Te", "I",  "Xe", "Cs", "Ba", "La", "Ce", "Pr",
    "Nd", "Pm", "Sm", "Eu", "Gd", "Tb", "Dy", "Ho", "Er", "Tm", "Yb", "Lu", "Hf", "Ta", "W",  "Re", "Os", "Ir", "Pt", "Au",
    "Hg", "Tl", "Pb", "Bi", "Po", "At", "Rn", "Fr", "Ra", "Ac", "Th", "Pa", "U",  "Np", "Pu", "Am", "Cm", "Bk", "Cf", "Es",
    "Fm", "Md", "No", "Lr", "Rf", "Db", "Sg", "Bh", "Hs", "Mt", "Ds", "Rg", "Cn", "Nh", "Fl", "Mc", "Lv", "Ts", "Og"};
constexpr int kElements = int(sizeof kSymbols / sizeof *kSymbols);

// The names are those of the panel (scripts/codereg/mlptheory.py); the files
// are as mace-torch names them in its cache: letters, digits and "_" only.
struct Entry { const char *name, *release, *file, *licence; };
const Entry kPublished[] = {
    {"medium-mpa-0", "mace-mp/releases/tag/mace_mpa_0", "mace-mpa-0-medium.model", "MIT"},
    {"medium-0b3", "mace-mp/releases/tag/mace_mp_0b3", "mace-mp-0b3-medium.model", "MIT"},
    {"small", "mace-mp/releases/tag/mace_mp_0", "2023-12-10-mace-128-L0_energy_epoch-249.model", "MIT"},
    {"medium", "mace-mp/releases/tag/mace_mp_0", "2023-12-03-mace-128-L1_epoch-199.model", "MIT"},
    {"large", "mace-mp/releases/tag/mace_mp_0", "MACE_MPtrj_2022.9.model", "MIT"},
    {"medium-omat-0", "mace-mp/releases/tag/mace_omat_0", "mace-omat-0-medium.model", "ASL"},
    {"small-omat-0", "mace-mp/releases/tag/mace_omat_0", "mace-omat-0-small.model", "ASL"},
    {"mace-matpes-pbe-0", "mace-foundations/releases/tag/mace_matpes_0", "MACE-matpes-pbe-omat-ft.model", "ASL"},
    {"mace-matpes-r2scan-0", "mace-foundations/releases/tag/mace_matpes_0", "MACE-matpes-r2scan-omat-ft.model", "ASL"}};

std::string cacheName(const std::string& file) {
  std::string s;
  for (char c : file) if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') s += c;
  return s;
}

std::vector<fs::path> modelFolders() {
  std::vector<fs::path> out;
  // Windows: the wide environment, as the narrow one has the letters of the
  // code page only.
  const auto add = [&](const char* variable, const char* below) {
#ifdef _WIN32
    const wchar_t* v = _wgetenv(fs::path(variable).c_str());
#else
    const char* v = std::getenv(variable);
#endif
    if (v && *v) out.push_back(*below ? (fs::path(v) / below).make_preferred() : fs::path(v));
  };
  add("ECCE_ML_MODELS", "");
  add("XDG_CACHE_HOME", "mace");
  add("HOME", ".cache/mace");
  add("HOME", "ecce-mlp/venv/cache/mace");  // ecce-mlp-setup in its default folder
  add("USERPROFILE", ".cache/mace");
  return out;
}

fs::path findModel(const Entry& p) {
  std::string tried;
  for (const fs::path& d : modelFolders()) {
    for (const std::string& f : {cacheName(p.file), std::string(p.file)}) {
      std::error_code ec;
      if (fs::is_regular_file(d / f, ec)) return d / f;
    }
    tried += "\n    " + d.u8string();
  }
  throw std::runtime_error(std::string("The file of the model ") + p.name + " is not on this machine.\n  File:   " + p.file +
                           "\n  Page:   https://github.com/ACEsuit/" + p.release +
                           "\n  Download the file from this page and put it into one of these folders:" + tried);
}

}  // namespace

int atomicNumber(const std::string& symbol) {
  for (int e = 1; e < kElements; ++e) if (symbol == kSymbols[e]) return e;
  return 0;
}

const char* symbolOf(int z) { return z > 0 && z < kElements ? kSymbols[z] : kSymbols[0]; }

std::string missingModel(const std::string& name) {
  for (const Entry& p : kPublished) {
    if (name != p.name) continue;
    try {
      findModel(p);
    } catch (const std::exception& x) {
      return x.what();
    }
  }
  return "";
}

Published openPublished(const std::string& name, bool single, const std::vector<int>& elements) {
  for (const Entry& p : kPublished) {
    if (name != p.name) continue;
    const fs::path file = findModel(p);
    Published out;
    out.licence = p.licence;
    out.folder = file.parent_path().u8string();
    std::shared_ptr<const Model> m;
    try {
      m = std::make_shared<const Model>(file.u8string());
    } catch (const std::exception& x) {
      throw std::runtime_error("ECCE-ML cannot read the model file " + file.u8string() + ": " + x.what() +
                               "\nIf the file is complete, select \"Python environment\" as the program for this model.");
    }
    for (int z : elements)
      if (m->elementOf(z) < 0) throw std::runtime_error("The model " + name + " has no parameters for the element " + symbolOf(z) + ".");
    out.evaluator = Evaluator::create(m, single);
    return out;
  }
  throw std::runtime_error("ECCE-ML does not know the model " + name + ". Select \"Python environment\" as the program for this model.");
}

}  // namespace eccml
