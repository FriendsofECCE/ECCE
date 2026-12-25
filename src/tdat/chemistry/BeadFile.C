#include "tdat/BeadFile.H"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <utility>
#include <vector>

#include "tdat/BeadTypes.H"
#include "tdat/Fragment.H"
#include "tdat/Residue.H"
#include "tdat/TAtm.H"
#include "util/STLUtil.H"

using std::string;
using std::vector;

namespace {

string s_message;

// The colours of scripts/parsers/gmx_beads.py, by the first letters of the type.
const char* const COLOURS[][2] = {
  {"W", "#7fb2e5"}, {"TQ", "#8a4fc7"}, {"SQ", "#8a4fc7"}, {"Q1", "#3050f8"}, {"Q", "#ff8000"},
  {"P", "#2f9e77"}, {"N", "#e04040"}, {"C1", "#b0b0a0"}, {"C", "#8c8c4a"}, {"X", "#40a040"}};

string colourOf(const string& kind)
{
  const string names[2] = {kind, kind.find_first_not_of("ST") == string::npos ? kind
                                 : kind.substr(kind.find_first_not_of("ST"))};
  for (const auto& c : COLOURS)
    for (const string& n : names)
      if (n.compare(0, strlen(c[0]), c[0]) == 0) return c[1];
  return "#c0c0c0";
}

// Without a topology: the bead type a Martini bead name stands for.
string kindOfName(const string& name)
{
  if (name == "W" || name == "WF" || name == "PW" || name == "WN") return "W";
  if (name == "NC3" || name == "NH3") return "Q0";
  if (name == "PO4") return "Qa";
  if (name == "ION" || name == "NA+" || name == "CL-") return "Q0";
  if (name == "GL1" || name == "GL2" || name == "AM1" || name == "AM2" || name == "ROH") return "Na";
  if (name[0] == 'D') return "C4";
  if (name[0] == 'C') return "C1";
  return "P2";   // BB, SC1 ..
}

double radiusOfKind(const string& kind)
{
  if (kind[0] == 'T') return 1.6;
  if (kind[0] == 'S') return 2.15;
  return 2.35;
}

bool nameLooksBead(const string& n)
{
  static const std::regex re("^(NC3|NH3|PO4|GL[12]|AM[12]|ROH|BB|SC[1-5N]|W[FN]?|PW|ION|NA\\+|CL-|[CD][1-5][ABCD]?)$");
  return std::regex_match(n, re);
}

bool residueLooksBead(const string& r)
{
  static const std::set<string> names = {
    "W", "WF", "PW", "WN", "ION", "NA+", "CL-", "CHOL", "POPC", "DPPC", "DOPC", "DLPC", "DMPC",
    "DSPC", "DAPC", "POPE", "DPPE", "DOPE", "POPG", "DPPG", "DOPG", "POPS", "DPPS", "DOPS",
    "PPCS", "DPSM", "PIPC", "ALA", "ARG", "ASN", "ASP", "CYS", "GLN", "GLU", "GLY", "HIS", "ILE",
    "LEU", "LYS", "MET", "PHE", "PRO", "SER", "THR", "TRP", "TYR", "VAL"};
  return names.count(r) > 0;
}

struct TopAtom { string type, name, resName; double mass; };
struct Molecule { vector<TopAtom> atoms; vector<std::pair<int,int> > bonds; };
struct Topology {
  std::map<string, Molecule> molecules;
  vector<std::pair<string,int> > system;
  std::map<string, double> typeMass, typeSigma;
  int combRule = 1;
  std::map<string, std::pair<double,double> > selfPair;   // c6/c12 of a type with itself
};

string dirOf(const string& p) { size_t k = p.rfind('/'); return k == string::npos ? "." : p.substr(0, k); }

bool isNumber(const string& s)
{
  char* end = 0;
  strtod(s.c_str(), &end);
  return !s.empty() && *end == 0;
}

void readTopology(const string& path, Topology& top, string& section, string& current, int depth)
{
  std::ifstream in(path.c_str());
  string line;
  while (depth < 8 && std::getline(in, line)) {
    const size_t semi = line.find(';');
    if (semi != string::npos) line.erase(semi);
    std::istringstream ss(line);
    vector<string> w;
    for (string t; ss >> t;) w.push_back(t);
    if (w.empty()) continue;
    if (w[0] == "#include" && w.size() > 1) {
      string f = w[1];
      f.erase(std::remove(f.begin(), f.end(), '"'), f.end());
      if (!f.empty() && f[0] != '/' && f[0] != '<') f = dirOf(path) + "/" + f;
      readTopology(f, top, section, current, depth + 1);   // a missing one (the force field) is skipped
      continue;
    }
    if (w[0][0] == '#') continue;
    if (w[0][0] == '[') {
      // GROMACS takes "[atoms]" as well as "[ atoms ]"; the Martini lipid files write the first.
      const size_t open = line.find('['), close = line.find(']', open);
      if (close != string::npos) section = STLUtil::trim(line.substr(open + 1, close - open - 1));
      continue;
    }
    if (section == "defaults" && w.size() > 1) top.combRule = atoi(w[1].c_str());
    else if (section == "atomtypes") {
      // name [bond type] [atomic number] mass charge ptype c6 c12
      size_t p = 3;
      while (p < w.size() && !(w[p].size() == 1 && isalpha((unsigned char)w[p][0]))) p++;
      if (p < w.size() && isNumber(w[p - 2])) {
        top.typeMass[w[0]] = atof(w[p - 2].c_str());
        if (p + 2 < w.size()) top.selfPair[w[0]] = {atof(w[p + 1].c_str()), atof(w[p + 2].c_str())};
      }
    } else if (section == "nonbond_params" && w.size() >= 5 && w[0] == w[1]) {
      top.selfPair[w[0]] = {atof(w[3].c_str()), atof(w[4].c_str())};
    } else if (section == "moleculetype") current = w[0], top.molecules[current];
    else if (section == "atoms" && w.size() >= 5 && !current.empty()) {
      TopAtom a{w[1], w[4], w[3], -1};
      if (w.size() >= 8 && isNumber(w[7])) a.mass = atof(w[7].c_str());
      top.molecules[current].atoms.push_back(a);
    } else if ((section == "bonds" || section == "constraints") && w.size() >= 2 && !current.empty())
      top.molecules[current].bonds.push_back({atoi(w[0].c_str()) - 1, atoi(w[1].c_str()) - 1});
    else if (section == "molecules" && w.size() >= 2)
      top.system.push_back({w[0], atoi(w[1].c_str())});
  }
}

string findTopology(const string& path)
{
  const string base = path.substr(0, path.rfind('.'));
  for (const char* ext : {".top", ".itp"}) {
    std::ifstream f((base + ext).c_str());
    if (f.good()) return base + ext;
  }
  const string topol = dirOf(path) + "/topol.top";
  return std::ifstream(topol.c_str()).good() ? topol : string();
}

// Mass of a bead of Martini 2 and 3: two to four heavy atoms; no element has one.
bool beadMass(double m)
{
  for (double b : {36.0, 45.0, 54.0, 72.0}) if (std::fabs(m - b) < 0.5) return true;
  return false;
}

double sigmaOf(const Topology& top, const string& type)
{
  auto it = top.selfPair.find(type);
  if (it == top.selfPair.end()) return 0;
  const double v = it->second.first, w = it->second.second;
  if (top.combRule != 1) return std::fabs(v);
  return v > 0 && w > 0 ? std::pow(w / v, 1.0 / 6) : 0;
}

int beadType(const string& name, double radius, double mass, const string& kind)
{
  BeadType t;
  t.name = name;
  t.radius = radius;
  t.color = colourOf(kind);
  t.mass = mass;
  return BeadTypes::add(t);
}

void makeBeads(Fragment& frag, const vector<string>& kinds, const vector<double>& radii,
               const vector<double>& masses, bool byName)
{
  std::map<string, int> made;
  for (int i = 0; i < frag.numAtoms(); i++) {
    TAtm* a = frag.atomRef(i);
    // atom names are padded to four characters; a bead type is one word
    const string name = byName ? STLUtil::trim(a->atomName()) : kinds[i];
    const string key = name + "/" + std::to_string(radii[i]);
    if (!made.count(key)) made[key] = beadType(name, radii[i], masses[i], kinds[i]);
    const string keep = a->atomName();
    a->bead(made[key]);
    a->atomName(keep.c_str());
  }
}

}  // namespace

namespace BeadFile {

string takeMessage()
{
  string m;
  m.swap(s_message);
  return m;
}

string apply(Fragment& frag, const string& path)
{
  s_message.clear();
  const int n = frag.numAtoms();
  if (n == 0 || frag.numBeads() > 0) return "";

  const string topPath = findTopology(path);
  const string topShort = topPath.substr(topPath.rfind('/') + 1);
  if (!topPath.empty()) {
    Topology top;
    string section, current;
    readTopology(topPath, top, section, current, 0);
    vector<std::pair<const Molecule*, int> > parts;
    long total = 0;
    for (const auto& m : top.system) {
      auto it = top.molecules.find(m.first);
      if (it == top.molecules.end()) { total = -1; break; }
      parts.push_back({&it->second, m.second});
      total += (long)it->second.atoms.size() * m.second;
    }
    if (total == n && total > 0) {
      vector<string> kinds;
      vector<double> radii, masses;
      vector<std::pair<int,int> > bonds;
      bool allBeads = true;
      for (const auto& p : parts)
        for (int c = 0; c < p.second; c++) {
          const int first = (int)kinds.size();
          for (const TopAtom& a : p.first->atoms) {
            const double ofType = top.typeMass.count(a.type) ? top.typeMass[a.type] : 0;
            // Martini 3 gives its chloride bead the mass of the ion: the type decides.
            const double mass = a.mass >= 0 && !beadMass(ofType) ? a.mass : ofType;
            if (mass > 0 && !beadMass(mass)) allBeads = false;
            const double sigma = sigmaOf(top, a.type);
            kinds.push_back(a.type);
            radii.push_back(std::round((sigma > 0 ? 5 * sigma : radiusOfKind(a.type)) * 1000) / 1000);
            masses.push_back(mass);
          }
          for (const auto& b : p.first->bonds) bonds.push_back({first + b.first, first + b.second});
        }
      if (allBeads) {
        // Kinds are topology type names (P5, Qa ..): a bead's own name stays its atom name.
        makeBeads(frag, kinds, radii, masses, false);
        frag.deleteAllBonds();
        for (const auto& b : bonds)
          if (b.first >= 0 && b.second >= 0 && b.first < n && b.second < n && b.first != b.second)
            frag.addBond(b.first, b.second, 1.0);
        s_message = "Coarse-grained structure: bead types, sizes and " + std::to_string(bonds.size()) +
                    " bonds taken from " + topShort + ". Atom names such as C1 are not elements.";
        return s_message;
      }
      s_message = topShort + " lists masses of atoms, not of beads: the structure is shown as atoms.";
      return s_message;
    }
    s_message = topShort + " has " + (total < 0 ? string("molecules the file does not define")
                : std::to_string(total) + " atoms, the structure " + std::to_string(n)) +
                ": the topology is not used.";
  }

  // By residue and atom names: every residue must be a Martini one.
  std::map<Residue*, vector<int> > byRes;
  for (int i = 0; i < n; i++) byRes[frag.atomRef(i)->getResidue()].push_back(i);
  int beadRes = 0;
  bool all = !byRes.empty();
  for (const auto& r : byRes) {
    bool ok = r.first && residueLooksBead(STLUtil::trim(r.first->name()));
    for (int i : r.second) ok = ok && nameLooksBead(STLUtil::trim(frag.atomRef(i)->atomName()));
    if (ok) beadRes++; else all = false;
  }
  if (!all) {
    if (beadRes > 0)
      s_message += string(s_message.empty() ? "" : " ") +
                   "Some residues have bead names but others have atoms: shown as atoms.";
    return s_message;
  }
  vector<string> kinds(n);
  vector<double> radii(n), masses(n, 72);
  for (int i = 0; i < n; i++) {
    const string name = STLUtil::trim(frag.atomRef(i)->atomName());
    kinds[i] = kindOfName(name);
    radii[i] = name.compare(0, 2, "SC") == 0 ? 2.15 : 2.35;
  }
  frag.deleteAllBonds();
  makeBeads(frag, kinds, radii, masses, true);
  s_message += string(s_message.empty() ? "" : " ") +
               "Coarse-grained structure by residue and atom names (Martini); no bonds, as there is no topology beside the file. "
               "Names such as C1 and W are not elements.";
  return s_message;
}


// Columns of the Atoms section by its "# style" comment: where type and x are.
static bool atomColumns(const string& style, int& type, int& x)
{
  if (style == "atomic" || style == "dpd" || style == "") { type = 1; x = 2; }
  else if (style == "full") { type = 2; x = 4; }
  else if (style == "charge") { type = 1; x = 3; }
  else if (style == "bond" || style == "angle" || style == "molecular") { type = 2; x = 3; }
  else return false;
  return true;
}

bool readLammpsData(std::istream& is, Fragment& frag)
{
  string line, section, style;
  int natoms = 0, ntypes = 0;
  std::map<int, std::pair<double, string> > masses;
  struct Row { int id, type; double x[3]; };
  vector<Row> rows;
  vector<std::pair<int,int> > bonds;
  bool sawAtoms = false;
  std::getline(is, line);   // the first line is a title
  while (std::getline(is, line)) {
    string comment;
    const size_t hash = line.find('#');
    if (hash != string::npos) { comment = STLUtil::trim(line.substr(hash + 1)); line.erase(hash); }
    std::istringstream ss(line);
    vector<string> w;
    for (string t; ss >> t;) w.push_back(t);
    if (w.empty()) continue;
    const bool header = w.size() >= 2 && isNumber(w[0]) && (section.empty());
    if (header && w[1] == "atoms") { natoms = atoi(w[0].c_str()); continue; }
    if (header && w.size() >= 3 && w[1] == "atom" && w[2] == "types") { ntypes = atoi(w[0].c_str()); continue; }
    if (header) continue;
    if (!isNumber(w[0])) {
      section = w[0];
      if (section == "Atoms") { style = comment; sawAtoms = true; }
      continue;
    }
    if (section == "Masses" && w.size() >= 2)
      masses[atoi(w[0].c_str())] = {atof(w[1].c_str()), comment};
    else if (section == "Atoms") {
      int tc, xc;
      if (!atomColumns(style, tc, xc) || (int)w.size() < xc + 3) return false;
      // A type the header does not count: no data file, and no colour below.
      const int type = atoi(w[tc].c_str());
      if (type < 1 || type > ntypes) return false;
      rows.push_back({atoi(w[0].c_str()), type,
                      {atof(w[xc].c_str()), atof(w[xc + 1].c_str()), atof(w[xc + 2].c_str())}});
    } else if (section == "Bonds" && w.size() >= 4)
      bonds.push_back({atoi(w[2].c_str()), atoi(w[3].c_str())});
  }
  if (!sawAtoms || natoms <= 0 || (int)rows.size() != natoms || ntypes <= 0) return false;

  std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.id < b.id; });
  std::map<int, int> index;
  std::ostringstream xyz;
  xyz.precision(10);
  xyz << rows.size() << "\n\n";
  for (const Row& r : rows) {
    const int next = (int)index.size();
    index[r.id] = next;
    xyz << "X " << r.x[0] << " " << r.x[1] << " " << r.x[2] << "\n";
  }
  std::istringstream xyzIn(xyz.str());
  if (!frag.restoreXYZ(xyzIn, 1.0, false) || frag.numAtoms() != natoms) return false;
  // A bead is about half a bond long (sigma of the model); no bonds, half a unit.
  double sum = 0;
  int counted = 0;
  for (const auto& b : bonds) {
    if (!index.count(b.first) || !index.count(b.second)) continue;
    const double* p = frag.atomRef(index[b.first])->coordinates();
    const double* q = frag.atomRef(index[b.second])->coordinates();
    sum += std::sqrt((p[0]-q[0])*(p[0]-q[0]) + (p[1]-q[1])*(p[1]-q[1]) + (p[2]-q[2])*(p[2]-q[2]));
    counted++;
  }
  const double radius = counted ? std::round(500 * sum / counted) / 1000 : 0.5;
  static const char* const palette[] = {"#e04040", "#3050f8", "#2f9e77", "#ff8000", "#8a4fc7",
                                        "#8c8c4a", "#7fb2e5", "#b0b0a0"};
  std::map<int, int> made;
  for (const Row& r : rows) {
    if (!made.count(r.type)) {
      const auto m = masses.find(r.type);
      string name = m != masses.end() && m->second.second.find(' ') == string::npos
                      && !m->second.second.empty() ? m->second.second : "type" + std::to_string(r.type);
      BeadType t;
      t.name = name;
      t.radius = radius > 0 ? radius : 0.5;
      t.color = palette[(r.type - 1 + 8) % 8];
      t.mass = m != masses.end() ? m->second.first : 1.0;
      made[r.type] = BeadTypes::add(t);
    }
    TAtm* a = frag.atomRef(index[r.id]);
    a->bead(made[r.type]);
    a->atomName(BeadTypes::get(made[r.type]).name.substr(0, 4).c_str());
  }
  for (const auto& b : bonds)
    if (index.count(b.first) && index.count(b.second) && b.first != b.second)
      frag.addBond(index[b.first], index[b.second], 1.0);
  s_message = "LAMMPS data file: every atom type is shown as a bead of its own size and colour (no elements in the file); "
              + std::to_string(bonds.size()) + " bonds from the file. Lengths are shown as they are in the file.";
  return true;
}

}  // namespace BeadFile
