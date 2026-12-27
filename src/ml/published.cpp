#include "published.hpp"
#include "sha256.hpp"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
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
// SHA-256: of the files on their pages, downloaded in December 2026.  The pages
// themselves give a value for small-omat-0 only; it is the same.
// functional: of the training data, none of which has a dispersion correction:
// MPtrj, sAlex and OMat24 are PBE (with U for some oxides), MatPES is PBE or r2SCAN
// (arXiv:2401.00096, arXiv:2410.12771, arXiv:2503.04070).
struct Entry { const char *name, *release, *file, *licence, *sha256, *functional = "pbe"; };
const Entry kPublished[] = {
    {"medium-mpa-0", "mace-mp/releases/tag/mace_mpa_0", "mace-mpa-0-medium.model", "MIT",
     "75428afe3a1d7d8062e19bcaabd5c433623cabf308242ec9fb493e38604fb638"},
    {"medium-0b3", "mace-mp/releases/tag/mace_mp_0b3", "mace-mp-0b3-medium.model", "MIT",
     "2f2be696351ac9e94fbe01cdfb6f017679acdbd2db7645209ef55fec9826b012"},
    {"small", "mace-mp/releases/tag/mace_mp_0", "2023-12-10-mace-128-L0_energy_epoch-249.model", "MIT",
     "2ddb079cee0e131eaaf6912ba581b394551ead283e95c99cfe78c605d10b5736"},
    {"medium", "mace-mp/releases/tag/mace_mp_0", "2023-12-03-mace-128-L1_epoch-199.model", "MIT",
     "01bfe22100139f424713cf921144e5509cbe353d67aa9fa1be9c6e1e0ed35845"},
    {"large", "mace-mp/releases/tag/mace_mp_0", "MACE_MPtrj_2022.9.model", "MIT",
     "f80e992b65ab8f88fdf26964511357c022e92704e4d9bcd086652635a8495b32"},
    {"medium-omat-0", "mace-mp/releases/tag/mace_omat_0", "mace-omat-0-medium.model", "ASL",
     "d4b14be9afa294eebdbe31a0280b26a0fa29715771e978cbfd3ca24e0d90307a"},
    {"small-omat-0", "mace-mp/releases/tag/mace_omat_0", "mace-omat-0-small.model", "ASL",
     "0abfde07862cf1e93b8b4d03cb702f29ce9c344ff2fc4de2ec0d7166d6c113a5"},
    {"mace-matpes-pbe-0", "mace-foundations/releases/tag/mace_matpes_0", "MACE-matpes-pbe-omat-ft.model", "ASL",
     "e618ad582b84239905b9c3b77ce6e9ce111b0ecd1533223a1a6aac7a696b8aa0"},
    {"mace-matpes-r2scan-0", "mace-foundations/releases/tag/mace_matpes_0", "MACE-matpes-r2scan-omat-ft.model", "ASL",
     "8f147ecffa1d06a696e5648b13b81abda9c96fda9d0fb3faba3cd3fb27d9bba9", "r2scan"}};

std::string cacheName(const std::string& file) {
  std::string s;
  for (char c : file) if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') s += c;
  return s;
}

// The folder BELOW the one an environment variable names; empty when unset.
fs::path folder(const char* variable, const char* below) {
  // Windows: the wide environment, as the narrow one has the letters of the
  // code page only.
#ifdef _WIN32
  const wchar_t* v = _wgetenv(fs::path(variable).c_str());
#else
  const char* v = std::getenv(variable);
#endif
  if (!v || !*v) return {};
  return *below ? (fs::path(v) / below).make_preferred() : fs::path(v);
}

std::vector<fs::path> modelFolders() {
  std::vector<fs::path> out;
  const auto add = [&](const char* variable, const char* below) {
    const fs::path d = folder(variable, below);
    if (!d.empty()) out.push_back(d);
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

// Throws unless the file is the published one.  What was found is remembered in
// the user's cache folder, not beside a model others may share: a large file is
// read once, by --check before a launch or by the run.
void checkPublished(const Entry& p, const fs::path& file) {
  std::error_code ec;
  std::ostringstream key;
  key << p.sha256 << ' ' << fs::file_size(file, ec) << ' '
      << static_cast<long long>(fs::last_write_time(file, ec).time_since_epoch().count()) << ' ' << fs::absolute(file, ec).u8string();
  fs::path cache;
  for (const auto& c : {folder("LOCALAPPDATA", "ECCE"), folder("XDG_CACHE_HOME", "ecce"), folder("HOME", ".cache/ecce")})
    if (cache.empty()) cache = c;
  const fs::path list = cache / "checked-models.txt";
  const std::string wrong = "wrong ";
  bool known = false, right = false;
  if (!ec && !cache.empty()) {
    std::ifstream in(list, std::ios::binary);
    for (std::string line; !known && std::getline(in, line);) {
      if (!line.empty() && line.back() == '\r') line.pop_back();  // a list edited on Windows
      right = line == key.str();
      known = right || line == wrong + key.str();
    }
  }
  if (!known) {
    std::ifstream in(file, std::ios::binary);
    if (!in) throw std::runtime_error("The model file cannot be opened: " + file.u8string());
    right = sha256(in) == p.sha256;
    if (!ec && !cache.empty()) {
      fs::create_directories(cache, ec);
      std::ofstream(list, std::ios::binary | std::ios::app) << (right ? "" : wrong) + key.str() + "\n";  // without it: read again next time
    }
  }
  if (!right)
    throw std::runtime_error("The file " + file.u8string() + " is not the published model " + p.name + ", download it again.\n  File:   " + p.file +
                             "\n  Page:   https://github.com/ACEsuit/" + p.release +
                             "\n  A model of your own is used by its path: model=/path/to/file.model in line 1 of the input.");
}

// A path, not the name of a published model.
bool isPath(const std::string& name) { return name.find_first_of("/\\") != std::string::npos; }

void open(Published& out, const fs::path& file, const std::string& name, bool single, const std::vector<int>& elements) {
  std::shared_ptr<const Model>& m = out.model;
  try {
    m = std::make_shared<const Model>(file.u8string());
  } catch (const std::exception& x) {
    throw std::runtime_error(std::string(x.what()) + "\nIf the file is complete, select \"Python environment\" as the program for this model.");
  }
  for (int z : elements)
    if (m->elementOf(z) < 0) throw std::runtime_error("The model " + name + " has no parameters for the element " + symbolOf(z) + ".");
  out.evaluator = Evaluator::create(m, single);
}

}  // namespace

int atomicNumber(const std::string& symbol) {
  for (int e = 1; e < kElements; ++e) if (symbol == kSymbols[e]) return e;
  return 0;
}

const char* symbolOf(int z) { return z > 0 && z < kElements ? kSymbols[z] : kSymbols[0]; }

std::string functionalOf(const std::string& name) {
  for (const Entry& p : kPublished)
    if (name == p.name) return p.functional;
  return "";
}

std::string missingModel(const std::string& name) {
  std::error_code ec;
  if (isPath(name) && !fs::is_regular_file(fs::u8path(name), ec)) return "The model file " + name + " is not on this machine.";
  for (const Entry& p : kPublished) {
    if (name != p.name) continue;
    try {
      checkPublished(p, findModel(p));
    } catch (const std::exception& x) {
      return x.what();
    }
  }
  return "";
}

Published openPublished(const std::string& name, bool single, const std::vector<int>& elements) {
  Published out;
  if (isPath(name)) {
    const std::string missing = missingModel(name);
    if (!missing.empty()) throw std::runtime_error(missing);
    const fs::path file = fs::u8path(name);
    out.own = true;
    out.licence = "that of the model file";
    out.folder = file.parent_path().u8string();
    open(out, file, name, single, elements);
    return out;
  }
  for (const Entry& p : kPublished) {
    if (name != p.name) continue;
    const fs::path file = findModel(p);
    checkPublished(p, file);
    out.licence = p.licence;
    out.functional = p.functional;
    out.folder = file.parent_path().u8string();
    open(out, file, name, single, elements);
    return out;
  }
  throw std::runtime_error("ECCE-ML does not know the model " + name + ". Select \"Python environment\" as the program for this model.");
}

}  // namespace eccml
