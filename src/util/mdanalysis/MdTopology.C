#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>

#include "util/MdTopology.H"

namespace {

std::string trim(const std::string& s)
{
  size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

std::string dirOf(const std::string& path)
{
  size_t p = path.find_last_of("/\\");
  return p == std::string::npos ? std::string(".") : path.substr(0, p);
}

bool isNumber(const std::string& s)
{
  if (s.empty()) return false;
  char *end = 0;
  strtod(s.c_str(), &end);
  return end && *end == 0;
}

struct Parser
{
  MdTopology& top;
  std::map<std::string, double> typeMass;
  std::string section;
  int depth = 0;
  bool between = false;   // bonds between molecules, in atoms of the whole system

  explicit Parser(MdTopology& t) : top(t) {}

  void file(const std::string& path)
  {
    std::ifstream in(path.c_str());
    if (!in || depth > 8) return;
    depth++;
    std::string line;
    while (std::getline(in, line)) {
      size_t c = line.find(';');
      if (c != std::string::npos) line = line.substr(0, c);
      line = trim(line);
      if (line.empty()) continue;
      if (line[0] == '#') {
        std::istringstream ls(line);
        std::string d, name;
        ls >> d >> name;
        if (d == "#include" && name.size() > 2)
          file(dirOf(path) + "/" + name.substr(1, name.size() - 2));
        continue;
      }
      if (line[0] == '[') {
        size_t e = line.find(']');
        section = trim(line.substr(1, e == std::string::npos ? std::string::npos : e - 1));
        between = between || section == "intermolecular_interactions";
        continue;
      }
      std::istringstream ls(line);
      std::vector<std::string> f;
      std::string w;
      while (ls >> w) f.push_back(w);
      if (section == "atomtypes") {
        // name [bond_type] [at.num] mass charge ptype sigma epsilon: the
        // particle-type letter is the anchor, the mass sits two fields before.
        for (size_t i = 2; i < f.size(); i++)
          if (f[i].size() == 1 && strchr("ASVD", f[i][0]) && isNumber(f[i - 2])) {
            typeMass[f[0]] = atof(f[i - 2].c_str());
            break;
          }
      } else if (section == "moleculetype" && !f.empty()) {
        top.types.push_back(MdTopology::MolType());
        top.types.back().name = f[0];
      } else if (section == "atoms" && f.size() >= 5 && !top.types.empty() &&
                 isNumber(f[0])) {
        MdTopology::Atom a;
        a.type = f[1];
        a.name = f[4];
        if (f.size() >= 8 && isNumber(f[7])) a.mass = atof(f[7].c_str());
        else if (typeMass.count(f[1])) a.mass = typeMass[f[1]];
        top.types.back().atoms.push_back(a);
      } else if (!between && !top.types.empty() && f.size() >= 3 &&
                 (section == "bonds" || section == "constraints")) {
        //  Not the harmonic and distance restraints (6, 10) nor constraints
        //  without a chemical bond (2): they reach across the molecule.
        const int kind = atoi(f[2].c_str());
        if (section == "bonds" ? kind != 6 && kind != 10 : kind != 2)
          top.types.back().bonds.push_back({atoi(f[0].c_str()) - 1, atoi(f[1].c_str()) - 1});
      } else if (!between && !top.types.empty() && section == "settles") {
        const int o = atoi(f[0].c_str()) - 1;
        top.types.back().bonds.push_back({o, o + 1});
        top.types.back().bonds.push_back({o, o + 2});
      } else if (section == "molecules" && f.size() >= 2) {
        MdTopology::Entry e;
        e.type = f[0];
        e.count = atoi(f[1].c_str());
        top.molecules.push_back(e);
      }
    }
    depth--;
  }
};

}  // namespace

std::vector<std::pair<int, int>> MdTopology::MolType::walk() const
{
  const int n = (int)atoms.size();
  std::vector<std::vector<int>> next(n);
  for (const std::pair<int, int>& b : bonds) {
    if (std::min(b.first, b.second) < 0 || std::max(b.first, b.second) >= n) continue;
    next[b.first].push_back(b.second);
    next[b.second].push_back(b.first);
  }
  std::vector<std::pair<int, int>> steps;
  std::vector<bool> seen(n, false);
  for (int start = 0; start < n; start++) {
    if (seen[start]) continue;
    seen[start] = true;
    if (start) steps.push_back({start - 1, start});
    std::vector<int> queue(1, start);
    for (size_t q = 0; q < queue.size(); q++) {
      const int at = queue[q];   // a copy: the loop appends to queue
      for (int to : next[at]) {
        if (seen[to]) continue;
        seen[to] = true;
        steps.push_back({at, to});
        queue.push_back(to);
      }
    }
  }
  return steps;
}

int MdTopology::atomCount() const
{
  int n = 0;
  for (const Entry& e : molecules) {
    const MolType *t = find(e.type);
    if (t) n += e.count * (int)t->atoms.size();
  }
  return n;
}

const MdTopology::MolType *MdTopology::find(const std::string& name) const
{
  for (const MolType& t : types) if (t.name == name) return &t;
  return 0;
}

void MdTopology::expand(std::vector<double>& mass, std::vector<int>& molecule,
                        std::vector<int>& typeIndex) const
{
  mass.clear(); molecule.clear(); typeIndex.clear();
  int mol = 0;
  for (const Entry& e : molecules) {
    const MolType *t = find(e.type);
    if (!t) continue;
    const int ti = (int)(t - &types[0]);
    for (int k = 0; k < e.count; k++, mol++)
      for (const Atom& a : t->atoms) {
        mass.push_back(a.mass);
        molecule.push_back(mol);
        typeIndex.push_back(ti);
      }
  }
}

bool readTopology(const std::string& path, MdTopology& top, std::string& error)
{
  top = MdTopology();
  std::ifstream probe(path.c_str());
  if (!probe) {
    error = "cannot open " + path;
    return false;
  }
  Parser p(top);
  p.file(path);
  if (top.molecules.empty() || top.atomCount() == 0) {
    error = path + " has no [ molecules ] with atoms";
    return false;
  }
  // A massless atom is a virtual site (TIP4P's M); a molecule needs some mass.
  for (const MdTopology::MolType& t : top.types) {
    double total = 0;
    for (const MdTopology::Atom& a : t.atoms) {
      if (a.mass < 0) {
        error = "negative mass for atom " + a.name + " of " + t.name + " in " + path;
        return false;
      }
      total += a.mass;
    }
    if (total <= 0) {
      error = "no mass for molecule " + t.name + " in " + path;
      return false;
    }
  }
  return true;
}

double mdpReferenceTemperature(const std::string& path)
{
  std::ifstream in(path.c_str());
  std::string line;
  while (std::getline(in, line)) {
    size_t c = line.find(';');
    if (c != std::string::npos) line = line.substr(0, c);
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string key = trim(line.substr(0, eq));
    std::replace(key.begin(), key.end(), '_', '-');
    if (key == "ref-t") return atof(trim(line.substr(eq + 1)).c_str());
  }
  return 0;
}

bool readEcceMd(const std::string& input, const std::string& gro, MdTopology& top,
                double& refT, double& production, bool& reduced, std::string& error)
{
  top = MdTopology();
  refT = production = 0;
  reduced = false;
  std::ifstream in(input.c_str());
  if (!in) { error = "cannot open " + input; return false; }
  std::map<std::string, double> mass;
  std::map<std::string, std::string> kinds;  // as cut to the five columns of .gro
  std::string line, ensemble = "nve", runtype;
  double temperature = 0, equilibration = 0, timestep = 0.002;  // ecce-md's own default
  while (std::getline(in, line)) {
    std::istringstream ls(line);
    std::string a, b, c;
    ls >> a >> b;
    if (a == "ensemble") ensemble = b;
    else if (a == "runtype") runtype = b;
    else if (a == "temperature") temperature = atof(b.c_str());
    else if (a == "timestep") timestep = atof(b.c_str());
    else if (a == "equilibration_steps") equilibration = atof(b.c_str());
    else if (a == "#" && b == "ecce-type") {
      double m = 0;
      if (ls >> c >> m) mass[c.substr(0, 5)] = m;
    } else if (a == "#" && b == "ecce-beads" && ls >> c) {
      reduced = true;
      kinds[c.substr(0, 5)] = c;
    } else if (a == "#" && b == "ecce-atom" && ls >> a >> c) kinds[c.substr(0, 5)] = c;
  }
  if (runtype == "minimize") { error = input + " is a minimisation: it has no dynamics"; return false; }
  if (mass.empty()) {
    error = input + " does not say the masses of its atoms (# ecce-type lines): it was not made by this version of ECCE";
    return false;
  }
  if (ensemble != "nve") refT = temperature;
  production = equilibration * timestep;

  std::ifstream g(gro.c_str());
  int n = 0;
  if (!g || !std::getline(g, line) || !std::getline(g, line) || (n = atoi(line.c_str())) < 1) {
    error = "cannot read " + gro;
    return false;
  }
  std::string last;
  MdTopology::MolType mol;
  auto finish = [&]() {
    if (mol.atoms.empty()) return;
    if (!top.find(mol.name)) top.types.push_back(mol);
    if (top.molecules.empty() || top.molecules.back().type != mol.name)
      top.molecules.push_back(MdTopology::Entry{mol.name, 0});
    top.molecules.back().count++;
    mol.atoms.clear();
  };
  for (int i = 0; i < n; i++) {
    if (!std::getline(g, line) || line.size() < 20) { error = gro + " has no whole frame"; return false; }
    //  The number and name of the molecule; the number starts again at 100000.
    if (line.substr(0, 10) != last) finish();
    last = line.substr(0, 10);
    mol.name = trim(line.substr(5, 5));
    if (kinds.count(mol.name)) mol.name = kinds[mol.name];
    MdTopology::Atom a;
    a.name = a.type = trim(line.substr(10, 5));
    if (!mass.count(a.type)) { error = input + " does not say the mass of " + a.type; return false; }
    a.mass = mass[a.type];
    mol.atoms.push_back(a);
  }
  finish();
  return true;
}

std::string elementForMass(double m)
{
  static const struct { const char *sym; double mass; } kElements[] = {
    {"H", 1.008}, {"He", 4.0026}, {"Li", 6.94}, {"C", 12.011}, {"N", 14.007},
    {"O", 15.9994}, {"F", 18.998}, {"Ne", 20.18}, {"Na", 22.99}, {"Mg", 24.305},
    {"Al", 26.9815}, {"Si", 28.0855}, {"P", 30.974},
    {"S", 32.06}, {"Cl", 35.45}, {"Ar", 39.948}, {"K", 39.098}, {"Ca", 40.078},
    {"Ti", 47.867}, {"Fe", 55.845}, {"Zn", 65.38},
    {"Kr", 83.798}, {"Xe", 131.293}};
  for (const auto& e : kElements)
    if (std::fabs(e.mass - m) < 0.02 * (m > 5 ? 1 : 0.1)) return e.sym;
  return "";
}
