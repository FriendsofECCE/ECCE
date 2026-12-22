#include "upf.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace pw {
namespace {

std::string trim(const std::string& s) {
  const char* ws = " \t\r\n";
  const std::size_t b = s.find_first_not_of(ws);
  return b == std::string::npos ? "" : s.substr(b, s.find_last_not_of(ws) - b + 1);
}

std::string lower(std::string s) {
  for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return s;
}

// Fortran numbers: 1.0D+00, and 1.0-100 where the exponent took three digits.
double number(const std::string& word, const std::string& where) {
  std::string w = word;
  for (char& c : w) if (c == 'D' || c == 'd' || c == 'E') c = 'e';
  const bool plain = w.find_first_not_of("0123456789+-.e") == std::string::npos;
  if (plain && w.find('e') == std::string::npos) {
    const std::size_t s = w.find_first_of("+-", 1);
    if (s != std::string::npos) w.insert(s, "e");
  }
  char* end = nullptr;
  const double v = plain ? std::strtod(w.c_str(), &end) : 0;
  if (!plain || w.empty() || *end || end == w.c_str() || !std::isfinite(v))
    throw Error(where + ": '" + word.substr(0, 40) + "' is not a number");
  return v;
}

int integer(const std::string& word, const std::string& where) {
  const double v = number(word, where);
  if (v != std::floor(v) || std::fabs(v) > 1e7) throw Error(where + ": '" + word + "' is not a whole number");
  return static_cast<int>(v);
}

std::string at(const XmlNode& n) { return "line " + std::to_string(n.line) + ": <" + n.name + ">"; }

const XmlNode& need(const XmlNode& parent, const char* tag) {
  if (const XmlNode* c = parent.child(tag)) return *c;
  throw Error("<" + std::string(tag) + "> is missing");
}

std::string attribute(const XmlNode& n, const std::string& key) {
  const auto it = n.attributes.find(key);
  if (it == n.attributes.end()) throw Error(at(n) + " has no " + key);
  return trim(it->second);
}

std::string attribute(const XmlNode& n, const std::string& key, const std::string& otherwise) {
  const auto it = n.attributes.find(key);
  return it == n.attributes.end() ? otherwise : trim(it->second);
}

bool flag(const XmlNode& n, const std::string& key) {
  const std::string v = lower(attribute(n, key, "f"));
  if (v == "t" || v == "true" || v == ".true.") return true;
  if (v == "f" || v == "false" || v == ".false.") return false;
  throw Error(at(n) + ": " + key + "=\"" + v + "\" is neither true nor false");
}

std::vector<double> array(const XmlNode& n, std::size_t count) {
  std::vector<double> v;
  v.reserve(count);
  std::istringstream in(n.text);
  std::string w;
  while (in >> w) v.push_back(number(w, at(n)));
  if (v.size() != count)
    throw Error(at(n) + " has " + std::to_string(v.size()) + " numbers, " + std::to_string(count) + " expected");
  return v;
}

int angularMomentum(const XmlNode& n, const std::string& key) {
  const int l = integer(attribute(n, key), at(n));
  if (l < 0 || l > 3) throw Error(at(n) + ": " + key + "=" + std::to_string(l) + ", ecce-pw does s, p, d and f");
  return l;
}

Functional functionalOf(const std::string& text) {
  std::istringstream in(lower(text));
  std::string all, w;
  while (in >> w) all += (all.empty() ? "" : " ") + w;
  if (all == "pbe" || all == "sla pw pbx pbc" || all == "sla pw pbe pbe") return Functional::PBE;
  if (all == "pw" || all == "sla pw nogx nogc" || all == "sla pw") return Functional::LDA_PW;
  if (all == "pz" || all == "lda" || all == "sla pz nogx nogc" || all == "sla pz") return Functional::LDA_PZ;
  return Functional::Other;
}

// What the file is, before anything is read from it.
void refuseOtherKinds(const XmlNode& h) {
  const std::string type = attribute(h, "pseudo_type");
  if (flag(h, "is_paw") || type == "PAW")
    throw Error("this is a PAW data set; ecce-pw needs a norm-conserving pseudopotential (pseudo_type NC)");
  if (flag(h, "is_ultrasoft") || type == "US" || type == "USPP")
    throw Error("this is an ultrasoft pseudopotential; ecce-pw needs a norm-conserving one (pseudo_type NC)");
  if (flag(h, "is_coulomb") || type == "1/r")
    throw Error("this is a bare Coulomb potential, which plane waves cannot represent; "
                "ecce-pw needs a norm-conserving pseudopotential (pseudo_type NC)");
  if (type != "NC")
    throw Error("pseudo_type is \"" + type + "\"; ecce-pw needs a separable norm-conserving "
                "pseudopotential (pseudo_type NC)");
  if (flag(h, "has_so") || lower(attribute(h, "relativistic", "")) == "full")
    throw Error("this is a fully relativistic pseudopotential (spin-orbit coupling); ecce-pw needs a "
                "scalar relativistic one");
}

void readMesh(const XmlNode& root, std::size_t n, Pseudopotential& p) {
  const XmlNode& mesh = need(root, "PP_MESH");
  const XmlNode& r = need(mesh, "PP_R");
  p.r = array(r, n);
  p.rab = array(need(mesh, "PP_RAB"), n);
  if (p.r[0] < 0) throw Error(at(r) + ": the first radius is negative");
  for (std::size_t i = 1; i < n; ++i)
    if (!(p.r[i] > p.r[i - 1])) throw Error(at(r) + ": the radii do not increase at point " + std::to_string(i + 1));
  // Every integral hangs on dr/di; 2 % allows for the four decimals of some files.
  for (std::size_t i = 1; i + 1 < n; ++i) {
    const double slope = 0.5 * (p.r[i + 1] - p.r[i - 1]);
    if (std::fabs(p.rab[i] - slope) > 0.02 * slope + 1e-4)
      throw Error("<PP_RAB> is not the derivative of <PP_R> at point " + std::to_string(i + 1));
  }
}

void readNonlocal(const XmlNode& root, std::size_t n, int count, Pseudopotential& p) {
  if (count == 0) return;
  const XmlNode& nl = need(root, "PP_NONLOCAL");
  for (int i = 1; i <= count; ++i) {
    const XmlNode& b = need(nl, ("PP_BETA." + std::to_string(i)).c_str());
    p.projectors.push_back({angularMomentum(b, "angular_momentum"), array(b, n)});
  }
  const std::size_t m = p.projectors.size();
  p.d = array(need(nl, "PP_DIJ"), m * m);
  double largest = 0;
  for (double& x : p.d) { x *= 0.5; largest = std::max(largest, std::fabs(x)); }
  for (std::size_t i = 0; i < m; ++i)
    for (std::size_t j = 0; j < i; ++j) {
      if (std::fabs(p.dij(i, j) - p.dij(j, i)) > 1e-6 * largest) throw Error("<PP_DIJ> is not symmetric");
      if (p.projectors[i].l != p.projectors[j].l && std::fabs(p.dij(i, j)) > 1e-10 * largest)
        throw Error("<PP_DIJ> couples projectors of different angular momentum");
    }
}

Pseudopotential build(const std::string& text) {
  const std::size_t first = text.find_first_not_of(" \t\r\n");
  // Version 1 has no enclosing element: <PP_INFO> or <PP_HEADER> come first.
  if (text.find("<UPF") == std::string::npos) {
    if (first != std::string::npos && text.find("<PP_HEADER>") != std::string::npos)
      throw Error("this is a UPF version 1 file; convert it to version 2 with Quantum ESPRESSO's upfconv.x -u");
    throw Error("this is not a UPF file");
  }
  const XmlNode root = parseXml(text);
  if (root.name != "UPF") throw Error("this is not a UPF version 2 file (the outer element is <" + root.name + ">)");
  const std::string version = attribute(root, "version");
  if (version.compare(0, 2, "2.") != 0) throw Error("UPF version " + version + "; ecce-pw reads version 2");

  const XmlNode& h = need(root, "PP_HEADER");
  refuseOtherKinds(h);
  Pseudopotential p;
  p.element = attribute(h, "element");
  p.relativistic = attribute(h, "relativistic", "");
  p.functionalText = attribute(h, "functional");
  p.functional = functionalOf(p.functionalText);
  p.zValence = number(attribute(h, "z_valence"), at(h));
  p.coreCorrection = flag(h, "core_correction");
  const int mesh = integer(attribute(h, "mesh_size"), at(h));
  const int nproj = integer(attribute(h, "number_of_proj"), at(h));
  const int nwfc = integer(attribute(h, "number_of_wfc"), at(h));
  if (p.element.empty() || p.element.size() > 2) throw Error(at(h) + ": element=\"" + p.element + "\"");
  if (!(p.zValence > 0) || p.zValence > 120) throw Error(at(h) + ": z_valence is " + attribute(h, "z_valence"));
  if (mesh < 10 || mesh > 100000) throw Error(at(h) + ": mesh_size is " + std::to_string(mesh));
  if (nproj < 0 || nproj > 32 || nwfc < 0 || nwfc > 32) throw Error(at(h) + ": number of projectors or orbitals");
  const std::size_t n = static_cast<std::size_t>(mesh);

  readMesh(root, n, p);
  p.vlocal = array(need(root, "PP_LOCAL"), n);
  for (double& v : p.vlocal) v *= 0.5;
  readNonlocal(root, n, nproj, p);
  if (p.coreCorrection) p.rhoCore = array(need(root, "PP_NLCC"), n);
  p.rhoAtom = array(need(root, "PP_RHOATOM"), n);
  for (int i = 1; i <= nwfc; ++i) {
    const XmlNode& c = need(need(root, "PP_PSWFC"), ("PP_CHI." + std::to_string(i)).c_str());
    p.orbitals.push_back({angularMomentum(c, "l"), number(attribute(c, "occupation"), at(c)),
                          attribute(c, "label", ""), array(c, n)});
  }

  // A wrong unit or a wrong z_valence would pass everything above.  The limit
  // is wide because some generated files carry a 0.004 error far out.
  std::size_t i = 0;
  while (i + 1 < n && p.r[i] < 5) ++i;
  if (std::fabs(p.r[i] * p.vlocal[i] + p.zValence) > 0.05)
    throw Error("the local potential does not go as -Z/r: r V is " + std::to_string(p.r[i] * p.vlocal[i]) +
                " Hartree bohr at " + std::to_string(p.r[i]) + " bohr, z_valence " + std::to_string(p.zValence));
  return p;
}

}  // namespace

Pseudopotential parseUpf(const std::string& text, const std::string& name) {
  try {
    return build(text);
  } catch (const Error& e) {
    throw Error(name + ": " + e.what());
  }
}

Pseudopotential readUpf(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::string text;
  // Real files are below 10 MB; the limit keeps a wrong path from filling memory.
  constexpr std::size_t limit = 64u << 20;
  std::vector<char> block(1u << 16);
  while (in && text.size() <= limit) {
    in.read(block.data(), static_cast<std::streamsize>(block.size()));
    text.append(block.data(), static_cast<std::size_t>(in.gcount()));
  }
  if (text.empty()) throw Error(path + ": cannot be read, or is empty");
  if (text.size() > limit) throw Error(path + ": larger than 64 MB, not a pseudopotential file");
  return parseUpf(text, path);
}

}  // namespace pw
