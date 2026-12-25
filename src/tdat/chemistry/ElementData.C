#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "tdat/ElementData.H"
#include "util/Ecce.H"
#include "util/SFile.H"

namespace {
const double EV_TO_KJMOL = 96.4853;

std::vector<std::string> split(const std::string& s, char sep)
{
  std::vector<std::string> out;
  std::string cur;
  std::istringstream in(s);
  while (std::getline(in, cur, sep)) out.push_back(cur);
  if (!s.empty() && s[s.size()-1] == sep) out.push_back("");
  return out;
}

double num(const std::string& s) { return s == "-" ? -1.0 : atof(s.c_str()); }

std::string fmt(const char* f, double v)
{
  char b[64];
  snprintf(b, sizeof b, f, v);
  return b;
}

const char* const SUPER[10] = {"\xE2\x81\xB0", "\xC2\xB9", "\xC2\xB2", "\xC2\xB3",
  "\xE2\x81\xB4", "\xE2\x81\xB5", "\xE2\x81\xB6", "\xE2\x81\xB7", "\xE2\x81\xB8", "\xE2\x81\xB9"};

bool digit(char c) { return c >= '0' && c <= '9'; }

// "54.92" measured, "e54.92" estimated, "c43.0" calculated.
IonisationStep ionisationStep(const std::string& s)
{
  IonisationStep i = {0.0, 0, 'm'};
  const size_t at = digit(s[0]) ? 0 : 1;
  if (at) i.origin = s[0];
  i.ev = atof(s.c_str() + at);
  const size_t dot = s.find('.');
  if (dot != std::string::npos) i.decimals = std::min<int>(2, (int)(s.size() - dot) - 1);
  return i;
}
}

ElementData::ElementData(const std::string& path)
  : p_hasLevels(false), p_hasDensity(false)
{
  std::string file = path;
  if (file.empty()) file = SFile(std::string(Ecce::ecceDataPrefPath()) + "/ElementData").path(true);
  std::ifstream in(file.c_str());
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::vector<std::string> f = split(line, '|');
    if (f.size() < 14) continue;
    ElementRecord r;
    r.z = atoi(f[0].c_str());
    r.symbol = f[1]; r.name = f[2]; r.massText = f[3];
    r.mass = atof(f[3].c_str() + (f[3][0] == '[' ? 1 : 0));
    r.group = f[4] == "f" ? 0 : atoi(f[4].c_str());
    r.period = atoi(f[5].c_str());
    r.config = f[6];
    if (f[7] != "-")
      for (size_t i = 0, n = split(f[7], ',').size(); i < n; i++)
        r.oxidation.push_back(atoi(split(f[7], ',')[i].c_str()));
    r.en = num(f[8]); r.ie1 = num(f[9]); r.ea = num(f[10]);
    r.covalent = num(f[11]); r.vdw = num(f[12]);
    r.ionic = -1.0; r.ionicCharge = 0;
    r.density = -1.0;
    if (f[13] != "-") {
      std::vector<std::string> p = split(f[13], '@');
      if (p.size() == 2) { r.ionic = atof(p[0].c_str()); r.ionicCharge = atoi(p[1].c_str()); }
    }
    if (r.z == (int)p_rec.size() + 1) p_rec.push_back(r);
  }

  // Isotopes (Z,symbol,A,mass,abundance %): the table of the isotope pattern
  // too, so both show the same abundances. It lies beside ElementData.
  const size_t slash = file.rfind('/');
  const std::string folder = slash == std::string::npos ? "" : file.substr(0, slash + 1);
  std::ifstream iso((folder + "IsotopeData.csv").c_str());
  while (std::getline(iso, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::vector<std::string> f = split(line, ',');
    if (f.size() < 5) continue;
    const int z = atoi(f[0].c_str());
    const double percent = atof(f[4].c_str());
    if (z < 1 || z > (int)p_rec.size() || percent <= 0) continue;
    IsotopeRecord i = {atoi(f[2].c_str()), atof(f[3].c_str()), percent};
    p_rec[z-1].isotopes.push_back(i);
  }

  // Standard reduction potentials (symbol|half-reaction|E in V).
  std::ifstream red((folder + "ReductionPotentials").c_str());
  while (std::getline(red, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::vector<std::string> f = split(line, '|');
    if (f.size() < 3) continue;
    for (ElementRecord& r : p_rec)
      if (r.symbol == f[0]) r.couples.push_back(std::make_pair(f[1], f[2]));
  }

  // Ground level and further ionisation energies (symbol|term|IE2,IE3,... in eV).
  std::ifstream lev((folder + "IonisationLevels").c_str());
  while (std::getline(lev, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::vector<std::string> f = split(line, '|');
    if (f.size() < 3) continue;
    p_hasLevels = true;
    for (ElementRecord& r : p_rec) {
      if (r.symbol != f[0]) continue;
      if (f[1] != "-") r.term = f[1];
      if (f[2] == "-") continue;
      for (const std::string& e : split(f[2], ','))
        if (!e.empty()) r.further.push_back(ionisationStep(e));
    }
  }

  // Density (symbol|value|note); a note that starts with "gas" means g/L.
  std::ifstream den((folder + "Densities").c_str());
  while (std::getline(den, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::vector<std::string> f = split(line, '|');
    if (f.size() < 3) continue;
    p_hasDensity = true;
    for (ElementRecord& r : p_rec)
      if (r.symbol == f[0]) { r.density = num(f[1]); r.densityNote = f[2]; }
  }
}

const ElementRecord* ElementData::get(int z) const
{
  return (z >= 1 && z <= (int)p_rec.size()) ? &p_rec[z-1] : 0;
}

std::string ElementData::prettyConfig(const std::string& c)
{
  std::string out;
  bool afterOrbital = false;
  for (size_t i = 0; i < c.size(); i++) {
    char ch = c[i];
    if (ch == 's' || ch == 'p' || ch == 'd' || ch == 'f') {
      out += ch;
      // an orbital letter is only inside a term when a digit precedes it
      afterOrbital = i > 0 && c[i-1] >= '0' && c[i-1] <= '9';
    } else if (afterOrbital && ch >= '0' && ch <= '9') {
      out += SUPER[ch - '0'];
    } else {
      afterOrbital = false;
      out += ch;
    }
  }
  return out;
}

std::string ElementData::prettyTerm(const std::string& t)
{
  std::string out;
  size_t i = 0;
  if (t[0] == '(') {             // jj coupling: "(1/2,1/2)0", only J is lowered
    i = t.find(')') + 1;
    out = t.substr(0, i);
  } else {
    for (; i < t.size() && digit(t[i]); i++) out += SUPER[t[i] - '0'];
    for (; i < t.size() && !digit(t[i]); i++) out += t[i];
  }
  for (; i < t.size(); i++) {
    if (digit(t[i])) { out += "\xE2\x82"; out += (char)(0x80 + (t[i] - '0')); }
    else out += t[i];
  }
  return out;
}

std::string ElementData::describe(int z) const
{
  const ElementRecord* r = get(z);
  if (!r) return "";
  const std::string dash = "\xE2\x80\x93";
  std::ostringstream o;
  o << r->name << " (" << r->symbol << ")\n";
  o << "Atomic number: " << r->z << "\n";
  o << "Atomic mass: " << r->massText << " u"
    << (r->massText[0] == '[' ? " (mass number of a long-lived isotope)" : "") << "\n";
  o << "Group: " << (r->group ? std::to_string(r->group) : std::string("f-block (lanthanoid/actinoid)"))
    << ", period " << r->period << "\n";
  o << "Electron configuration: " << prettyConfig(r->config)
    << (r->z >= 104 ? " (predicted)" : "") << "\n";
  if (p_hasLevels) o << "Ground-state term: " << (r->term.empty() ? dash : prettyTerm(r->term)) << "\n";
  o << "Common oxidation states: ";
  if (r->oxidation.empty()) o << dash;
  for (size_t i = 0; i < r->oxidation.size(); i++) {
    char b[8];
    snprintf(b, sizeof b, "%+d", r->oxidation[i]);
    o << (i ? ", " : "") << b;
  }
  o << "\n";
  o << "Electronegativity (Pauling): " << (r->en < 0 ? dash : fmt("%.2f", r->en)) << "\n";
  o << "First ionisation energy: ";
  if (r->ie1 < 0) o << dash;
  else o << fmt("%.0f", r->ie1 * EV_TO_KJMOL) << " kJ/mol (" << fmt("%.2f", r->ie1) << " eV)";
  o << "\n";
  if (p_hasLevels) {
    static const char* const nth[4] = {"2nd", "3rd", "4th", "5th"};
    o << "Further ionisation energies: ";
    if (r->further.empty()) o << dash;
    for (size_t i = 0; i < r->further.size() && i < 4; i++) {
      const IonisationStep& s = r->further[i];
      char ev[32];
      snprintf(ev, sizeof ev, "%.*f", s.decimals, s.ev);
      o << "\n  " << nth[i] << "   " << fmt("%.0f", s.ev * EV_TO_KJMOL) << " kJ/mol (" << ev << " eV"
        << (s.origin == 'e' ? ", estimated" : s.origin == 'c' ? ", calculated" : "") << ")";
    }
    o << "\n";
  }
  o << "Electron affinity: ";
  if (r->ea < 0) o << dash;
  else o << fmt("%.0f", r->ea * EV_TO_KJMOL) << " kJ/mol (" << fmt("%.2f", r->ea) << " eV)";
  o << "\n";
  if (p_hasDensity) {
    o << "Density: ";
    if (r->density < 0) o << dash;
    else {
      o << fmt("%.4g", r->density) << (r->densityNote.compare(0, 3, "gas") == 0 ? " g/L" : " g/cm\xC2\xB3");
      if (!r->densityNote.empty()) o << " (" << r->densityNote << ")";
    }
    o << "\n";
  }
  o << "Covalent radius: " << (r->covalent < 0 ? dash : fmt("%.2f", r->covalent) + " \xC3\x85") << "\n";
  o << "Van der Waals radius: " << (r->vdw < 0 ? dash : fmt("%.2f", r->vdw) + " \xC3\x85") << "\n";
  o << "Ionic radius: ";
  if (r->ionic < 0) o << dash;
  else {
    char b[8];
    snprintf(b, sizeof b, "%+d", r->ionicCharge);
    o << fmt("%.2f", r->ionic) << " \xC3\x85 (" << r->symbol << b << ", six-coordinate)";
  }
  o << "\n";
  o << "Natural isotopes: ";
  if (r->isotopes.empty()) o << dash;
  for (size_t i = 0; i < r->isotopes.size(); i++)
    o << (i ? ", " : "") << r->symbol << "-" << r->isotopes[i].a << " "
      << fmt("%.4g", r->isotopes[i].percent) << " %";
  o << "\n";
  o << "Standard reduction potentials (25 \xC2\xB0""C, water): ";
  if (r->couples.empty()) o << dash;
  for (const std::pair<std::string, std::string>& c : r->couples) {
    std::string e = c.second;
    if (e[0] == '-') e.replace(0, 1, "\xE2\x88\x92");
    o << "\n  " << c.first << "   " << e << " V";
  }
  o << "\n";
  return o.str();
}
