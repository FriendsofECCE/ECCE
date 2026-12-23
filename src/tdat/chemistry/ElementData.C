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
}

ElementData::ElementData(const std::string& path)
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
    if (f[13] != "-") {
      std::vector<std::string> p = split(f[13], '@');
      if (p.size() == 2) { r.ionic = atof(p[0].c_str()); r.ionicCharge = atoi(p[1].c_str()); }
    }
    if (r.z == (int)p_rec.size() + 1) p_rec.push_back(r);
  }
}

const ElementRecord* ElementData::get(int z) const
{
  return (z >= 1 && z <= (int)p_rec.size()) ? &p_rec[z-1] : 0;
}

std::string ElementData::prettyConfig(const std::string& c)
{
  static const char* sup[10] = {"\xE2\x81\xB0", "\xC2\xB9", "\xC2\xB2", "\xC2\xB3",
    "\xE2\x81\xB4", "\xE2\x81\xB5", "\xE2\x81\xB6", "\xE2\x81\xB7", "\xE2\x81\xB8", "\xE2\x81\xB9"};
  std::string out;
  bool afterOrbital = false;
  for (size_t i = 0; i < c.size(); i++) {
    char ch = c[i];
    if (ch == 's' || ch == 'p' || ch == 'd' || ch == 'f') {
      out += ch;
      // an orbital letter is only inside a term when a digit precedes it
      afterOrbital = i > 0 && c[i-1] >= '0' && c[i-1] <= '9';
    } else if (afterOrbital && ch >= '0' && ch <= '9') {
      out += sup[ch - '0'];
    } else {
      afterOrbital = false;
      out += ch;
    }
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
  o << "Electron affinity: ";
  if (r->ea < 0) o << dash;
  else o << fmt("%.0f", r->ea * EV_TO_KJMOL) << " kJ/mol (" << fmt("%.2f", r->ea) << " eV)";
  o << "\n";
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
  return o.str();
}
