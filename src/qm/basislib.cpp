#include "basislib.hpp"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include "common.hpp"
#include "molecule.hpp"

#ifndef ECCE_QM_DEFAULT_BASIS_DIR
#define ECCE_QM_DEFAULT_BASIS_DIR ""
#endif

namespace qm {

static bool is_dir(const std::string& p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

BasisLibrary::BasisLibrary(const std::string& dir) : dir_(dir) {
  if (!dir_.empty()) return;
  std::vector<std::string> cand;
  if (const char* e = std::getenv("ECCE_BASIS_DIR")) cand.push_back(e);
  if (const char* h = std::getenv("ECCE_HOME")) cand.push_back(std::string(h) + "/data/admin/basissets");
  cand.push_back(ECCE_QM_DEFAULT_BASIS_DIR);
  for (const auto& c : cand)
    if (!c.empty() && is_dir(c)) { dir_ = c; return; }
  // Not an error yet: an input that carries its own basis (ECCE writes one)
  // needs no library.  find_file() complains when one is asked for.
  dir_.clear();
}

// A name is looked up the way ECCE's library names its files: "+" is P and
// "*" is S (6-31+G* is 6-31PGS), and a set that ECCE stores in pieces has a
// whole-set "-AGG" file next to them.  A "+" between two names (a+b) still
// means two files to combine.
static bool is_pople_diffuse(const std::string& name) {
  return name.find("+G") != std::string::npos || name.find("++") != std::string::npos;
}

std::vector<std::string> BasisLibrary::expand_name(const std::string& name) {
  if (is_pople_diffuse(name)) {
    std::string m;
    for (char c : name) m += (c == '+' ? 'P' : c == '*' ? 'S' : c);
    return {m};
  }
  std::vector<std::string> out;
  std::stringstream ss(name);
  std::string part;
  while (std::getline(ss, part, '+'))
    if (!part.empty()) out.push_back(part);
  std::vector<std::string> files;
  for (auto& p : out) {
    size_t n = 0;
    while (!p.empty() && p.back() == '*') { p.pop_back(); ++n; }
    files.push_back(p);
    if (n) files.push_back(p + std::string(n, 'S'));
  }
  return files;
}

static std::string norm_key(const std::string& s) {
  std::string k;
  for (char c : s) k += (c == '-' ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  return k;
}

std::string BasisLibrary::find_file(const std::string& base, const std::string& ext) const {
  if (dir_.empty()) throw Error("basis library directory not found; set ECCE_BASIS_DIR or pass --basis-dir");
  std::string exact = dir_ + "/" + base + "." + ext;
  struct stat st;
  if (stat(exact.c_str(), &st) == 0) return exact;
  DIR* d = opendir(dir_.c_str());
  if (!d) throw Error("cannot read basis directory " + dir_);
  std::string want = norm_key(base + "." + ext), best;
  while (dirent* e = readdir(d)) {
    std::string f = e->d_name;
    if (norm_key(f) == want && (best.empty() || f < best)) best = f;
  }
  closedir(d);
  if (best.empty()) throw Error("basis set file for '" + base + "' not found in " + dir_);
  return dir_ + "/" + best;
}

static int l_of(char c) {
  static const std::string L = "SPDFGHIKLM";
  size_t i = L.find(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
  if (i == std::string::npos) throw Error(std::string("bad shell letter ") + c);
  // Letters run S P D F G H I then K L M (J is skipped by convention).
  return static_cast<int>(i);
}

static double read_double(const std::string& tok) {
  std::string t = tok;
  for (auto& c : t) if (c == 'D' || c == 'd') c = 'E';
  return std::strtod(t.c_str(), nullptr);
}

// Z of an element named in a library file, 0 for one this program does not
// know.  Not atomic_number(): it would read Np as a label of N.
static int file_element(const std::string& s) {
  for (int Z = 1; Z <= 86; ++Z)
    if (s == element_symbol(Z)) return Z;
  return 0;
}

const BasisLibrary::Table& BasisLibrary::load_file(const std::string& base) {
  auto it = cache_.find(base);
  if (it != cache_.end()) return it->second;
  std::string path = find_file(base);
  std::ifstream in(path);
  if (!in) throw Error("cannot open " + path);
  Table t;
  std::string line;
  int Z = 0;
  while (std::getline(in, line)) {
    if (line.compare(0, 5, "atom=") == 0) {
      std::string s = line.substr(5);
      s.erase(s.find_last_not_of(" \t\r\n") + 1);
      Z = file_element(s);
    } else if (line.compare(0, 12, "contraction ") == 0) {
      size_t p = line.find("shell=");
      std::string letters = line.substr(p + 6, line.find(' ', p) - p - 6);
      int np = 0, nc = 0;
      std::sscanf(line.c_str() + line.find("num_primitives="), "num_primitives=%d num_coefficients=%d", &np, &nc);
      if (static_cast<int>(letters.size()) != nc) throw Error("shell/coefficient count mismatch in " + path);
      std::vector<ShellDef> cols(nc);
      for (int c = 0; c < nc; ++c) cols[c].l = l_of(letters[c]);
      for (int k = 0; k < np; ++k) {
        if (!std::getline(in, line)) throw Error("truncated basis file " + path);
        std::stringstream ss(line);
        std::string tok;
        ss >> tok;
        double e = read_double(tok);
        for (int c = 0; c < nc; ++c) {
          if (!(ss >> tok)) throw Error("short contraction row in " + path);
          cols[c].exps.push_back(e);
          cols[c].coefs.push_back(read_double(tok));
        }
      }
      for (auto& c : cols) t[Z].push_back(std::move(c));
    }
  }
  return cache_.emplace(base, std::move(t)).first->second;
}

std::vector<ShellDef> BasisLibrary::shells(const std::string& name, int Z) {
  std::vector<ShellDef> out;
  bool any = false;
  if (!explicit_.empty()) {
    auto e = explicit_.find(Z);
    if (e == explicit_.end())
      throw Error("basis '" + name + "' has no functions for element " + element_symbol(Z));
    return e->second;
  }
  auto files = expand_name(name);
  if (files.size() == 1) {
    // The plain file of an augmented set holds only the added functions; the
    // complete set is the -AGG file.  An empty -AGG placeholder does not count.
    std::string agg;
    try { agg = find_file(files[0] + "-AGG"); } catch (const Error&) {}
    struct stat st;
    if (!agg.empty() && stat(agg.c_str(), &st) == 0 && st.st_size > 0) {
      files[0] += "-AGG";
    } else {
      std::string low;
      for (char c : files[0]) low += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      if (low.compare(0, 4, "aug-") == 0 || low.compare(0, 5, "daug-") == 0 || low.compare(0, 6, "d-aug-") == 0)
        throw Error("basis '" + name + "' is only the diffuse augmentation in the library and no complete set exists; "
                    "ecce-qm will not run a partial basis");
    }
  }
  for (size_t i = 0; i < files.size(); ++i) {
    // Polarisation files omit light elements; the first file must cover Z.
    const Table& t = load_file(files[i]);
    auto it = t.find(Z);
    if (it == t.end()) continue;
    any = true;
    out.insert(out.end(), it->second.begin(), it->second.end());
  }
  if (!any) throw Error("basis '" + name + "' has no functions for element " + element_symbol(Z));
  return out;
}

static std::map<int, EcpDef> read_pot(const std::string& path) {
  std::map<int, EcpDef> t;
  std::ifstream in(path);
  // Without its potential a valence-only set would run with all electrons.
  if (!in) throw Error("cannot open the core potential file " + path + ", which the basis set needs");
  std::string line;
  EcpDef* cur = nullptr;
  int lmax = 0, elements = 0;
  while (std::getline(in, line)) {
    if (line.compare(0, 5, "atom=") == 0) {
      std::string s = line.substr(5, line.find(' ') - 5);
      s.erase(s.find_last_not_of(" \t\r\n") + 1);
      const int Z = file_element(s);
      ++elements;
      cur = Z ? &t[Z] : nullptr;
      if (!cur) continue;
      *cur = EcpDef();
      const size_t p = line.find("ncore=");
      if (p == std::string::npos || std::sscanf(line.c_str() + p, "ncore=%d lmax=%d", &cur->ncore, &lmax) != 2)
        throw Error("bad core potential header in " + path);
    } else if (cur && line.compare(0, 13, "ecp_potential") == 0) {
      int l = 0, n = 0;
      const size_t pl = line.find("l="), pn = line.find("num_exponents=");
      if (pl == std::string::npos || pn == std::string::npos || std::sscanf(line.c_str() + pl, "l=%d", &l) != 1 ||
          std::sscanf(line.c_str() + pn, "num_exponents=%d", &n) != 1)
        throw Error("bad core potential line in " + path);
      auto& terms = l == lmax ? cur->local : cur->semilocal[l];
      for (int k = 0; k < n; ++k) {
        std::string a, b, c;
        if (!std::getline(in, line) || !(std::stringstream(line) >> a >> b >> c)) throw Error("truncated core potential file " + path);
        terms.push_back({std::atoi(a.c_str()), read_double(b), read_double(c)});
      }
    }
  }
  if (in.bad()) throw Error("cannot read the core potential file " + path);
  // An element it leaves out has all its electrons in the set; a file without
  // any element is damaged, and iodine would run with a valence-only set.
  if (!elements) throw Error("the core potential file " + path + ", which the basis set needs, holds no potential");
  return t;
}

// The library's index ECPOrbital says which .POT goes with a set (def2-svp.BAS
// with DEF2_ECP.POT); a set it does not list has a .POT of its own name.
std::string BasisLibrary::pot_file(const std::string& base) const {
  if (dir_.empty()) return "";
  const std::string want = norm_key(base);
  std::ifstream in(dir_ + "/ECPOrbital");
  std::string line;
  bool named = false;
  while (std::getline(in, line)) {
    std::stringstream ss(line);
    std::string key, w, pot;
    ss >> key;
    if (key == "name=") {
      std::getline(ss >> std::ws, w);
      w.erase(w.find_last_not_of(" \t\r") + 1);
      named = norm_key(w) == want;
    }
    if (key != "files=") continue;
    bool holds = named;
    while (ss >> w) {
      const std::string stem = norm_key(w.substr(0, w.rfind('.')));
      if (w.size() > 4 && w.compare(w.size() - 4, 4, ".POT") == 0) pot = w;
      else holds = holds || stem == want || stem == want + "_agg";
    }
    if (holds && !pot.empty()) return dir_ + "/" + pot;
  }
  try { return find_file(base, "POT"); } catch (const Error&) { return ""; }
}

const EcpDef* BasisLibrary::library_ecp(const std::string& name, int Z) {
  for (const auto& f : expand_name(name)) {
    std::string pot = pot_file(f);
    if (pot.empty()) continue;
    auto c = ecp_cache_.find(pot);
    if (c == ecp_cache_.end()) c = ecp_cache_.emplace(pot, read_pot(pot)).first;
    const auto e = c->second.find(Z);
    if (e == c->second.end() || e->second.ncore == 0) continue;
    // A file whose potentials all stand one angular momentum too high shows it
    // by an empty local part.
    if (e->second.local.empty())
      throw Error("the core potential of " + std::string(element_symbol(Z)) + " in " + pot +
                  " has no local part: its potentials are stored under the wrong angular momentum");
    return &e->second;
  }
  return nullptr;
}

const EcpDef* BasisLibrary::ecp(const std::string& name, int Z) {
  const auto e = explicit_ecp_.find(Z);
  if (e != explicit_ecp_.end()) return &e->second;
  if (explicit_.empty()) return library_ecp(name, Z);
  if (library_ecp(name, Z))
    throw Error("basis '" + name + "' needs an effective core potential for " + element_symbol(Z) +
                ", which the input does not give (ecp block)");
  return nullptr;
}

void BasisLibrary::set_cores(const std::string& name, Molecule& mol) {
  for (Atom& a : mol.atoms) {
    if (a.Z == 0) continue;
    const EcpDef* e = ecp(name, a.Z);
    a.core = e ? e->ncore : 0;
    if (a.core >= a.Z || a.core < 0)
      throw Error("the core potential of " + std::string(element_symbol(a.Z)) + " replaces " + std::to_string(a.core) +
                  " electrons, but the atom has " + std::to_string(a.Z));
  }
}

}  // namespace qm
