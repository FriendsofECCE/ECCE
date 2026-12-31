#include "util/Contacts.H"
#include "util/HBondRule.H"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <tuple>

using std::map;
using std::set;
using std::string;
using std::vector;

namespace Contacts {

// The same values stand in scripts/ecce_contacts.py, which ecce-ensemble and
// ecce-si-export use; tests/contacts compares the output of the two.

/// Cordero et al. 2008 covalent radii (Å).
static const map<string, double>& radii()
{
  static const map<string, double> r = {
    {"H", .31}, {"He", .28}, {"Li", 1.28}, {"Be", .96}, {"B", .84}, {"C", .76},
    {"N", .71}, {"O", .66}, {"F", .57}, {"Ne", .58}, {"Na", 1.66}, {"Mg", 1.41},
    {"Al", 1.21}, {"Si", 1.11}, {"P", 1.07}, {"S", 1.05}, {"Cl", 1.02},
    {"Ar", 1.06}, {"K", 2.03}, {"Ca", 1.76}, {"Sc", 1.70}, {"Ti", 1.60},
    {"V", 1.53}, {"Cr", 1.39}, {"Mn", 1.39}, {"Fe", 1.32}, {"Co", 1.26},
    {"Ni", 1.24}, {"Cu", 1.32}, {"Zn", 1.22}, {"Ga", 1.22}, {"Ge", 1.20},
    {"As", 1.19}, {"Se", 1.20}, {"Br", 1.20}, {"Kr", 1.16}, {"Rb", 2.20},
    {"Sr", 1.95}, {"Y", 1.90}, {"Zr", 1.75}, {"Mo", 1.54}, {"Ru", 1.46},
    {"Rh", 1.42}, {"Pd", 1.39}, {"Ag", 1.45}, {"Cd", 1.44}, {"In", 1.42},
    {"Sn", 1.39}, {"Sb", 1.39}, {"Te", 1.38}, {"I", 1.39}, {"Xe", 1.40},
    {"Cs", 2.44}, {"Ba", 2.15}, {"La", 2.07}, {"Pt", 1.36}, {"Au", 1.36},
    {"Hg", 1.32}, {"Pb", 1.46}, {"Bi", 1.48}};
  return r;
}

static double radius(const string& el)
{
  auto it = radii().find(el);
  return it == radii().end() ? 1.5 : it->second;
}

bool isMetal(const string& el)
{
  static const set<string> m = {
    "Li", "Be", "Na", "Mg", "Al", "K", "Ca", "Sc", "Ti", "V", "Cr", "Mn", "Fe",
    "Co", "Ni", "Cu", "Zn", "Ga", "Rb", "Sr", "Y", "Zr", "Mo", "Ru", "Rh", "Pd",
    "Ag", "Cd", "In", "Sn", "Cs", "Ba", "La", "Pt", "Au", "Hg", "Pb", "Bi"};
  return m.count(el) > 0;
}

static bool among(const string& el, std::initializer_list<const char *> list)
{
  for (const char *e : list) if (el == e) return true;
  return false;
}
static bool isDonor(const string& el)
{ return among(el, {"N", "O", "F", "P", "S", "Cl", "Se", "Br", "I"}); }

// The sum of the radii alone is 0.2-0.4 Å short of real ion-water distances;
// 0.5 keeps the first shell of Li to Cs and stays below the second (about 4 Å).
static const double kShellTol = 0.5;
static const double kBondTol = 0.4;

string element(const string& label)
{
  string s;
  for (unsigned char c : label)
    if (c < 128 && std::isalpha(c)) {
      s += (char)(s.empty() ? std::toupper(c) : std::tolower(c));
      if (s.size() == 2) break;
    }
  if (!radii().count(s) && radii().count(s.substr(0, 1))) s.resize(1);
  return s;
}

static double dist(const Atom& a, const Atom& b)
{
  const double x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
  return std::sqrt(x*x + y*y + z*z);
}

// Through the decimal text, as Python's round() does: x*1000 rounds twice.
static double rounded(double v, int digits)
{
  char b[64];
  snprintf(b, sizeof b, "%.*f", digits, v);
  return strtod(b, 0);
}

/// Atoms sorted into cubes, so that a solvated structure does not compare
/// every pair.
class Grid {
public:
  Grid(const vector<Atom>& atoms, double reach) : p_atoms(atoms), p_size(reach)
  {
    for (size_t i = 0; i < atoms.size(); i++) p_cells[cell(atoms[i])].push_back((int)i);
  }
  /// Every atom within `reach` of atom i (and some beyond), in index order.
  vector<int> near(int i) const
  {
    const Key c = cell(p_atoms[i]);
    vector<int> out;
    for (long x = -1; x <= 1; x++)
      for (long y = -1; y <= 1; y++)
        for (long z = -1; z <= 1; z++) {
          auto it = p_cells.find(Key(std::get<0>(c) + x, std::get<1>(c) + y,
                                     std::get<2>(c) + z));
          if (it != p_cells.end())
            out.insert(out.end(), it->second.begin(), it->second.end());
        }
    std::sort(out.begin(), out.end());
    return out;
  }
private:
  typedef std::tuple<long, long, long> Key;
  Key cell(const Atom& a) const
  {
    return Key((long)std::floor(a.x / p_size), (long)std::floor(a.y / p_size),
               (long)std::floor(a.z / p_size));
  }
  const vector<Atom>& p_atoms;
  double p_size;
  map<Key, vector<int>> p_cells;
};

static double largestRadius(const vector<Atom>& atoms)
{
  double r = 0.1;
  for (const Atom& a : atoms) r = std::max(r, radius(a.el));
  return r;
}

static bool bonded(const Atom& a, const Atom& b)
{
  return dist(a, b) <= radius(a.el) + radius(b.el) + kBondTol;
}

vector<vector<int>> molecules(const vector<Atom>& atoms)
{
  // Metals take no part, so the reach is that of the other atoms.
  double r = 0.1;
  for (const Atom& a : atoms) if (!isMetal(a.el)) r = std::max(r, radius(a.el));
  const Grid grid(atoms, 2*r + kBondTol + 1e-6);
  vector<char> seen(atoms.size(), 0);
  vector<vector<int>> out;
  for (size_t s = 0; s < atoms.size(); s++) {
    if (seen[s] || isMetal(atoms[s].el)) continue;
    vector<int> comp, stack(1, (int)s);
    seen[s] = 1;
    while (!stack.empty()) {
      const int i = stack.back();
      stack.pop_back();
      comp.push_back(i);
      for (int j : grid.near(i))
        if (!seen[j] && !isMetal(atoms[j].el) && bonded(atoms[i], atoms[j])) {
          seen[j] = 1;
          stack.push_back(j);
        }
    }
    std::sort(comp.begin(), comp.end());
    out.push_back(comp);
  }
  return out;
}

static vector<int> moleculeOf(const vector<Atom>& atoms,
                              const vector<vector<int>>& mols)
{
  vector<int> of(atoms.size(), -1);
  for (size_t k = 0; k < mols.size(); k++) for (int i : mols[k]) of[i] = (int)k;
  return of;
}

string formula(const vector<Atom>& atoms, const vector<int>& members)
{
  map<string, int> n;
  for (int i : members) n[atoms[i].el]++;
  string out;
  auto put = [&](const string& el) {
    auto it = n.find(el);
    if (it == n.end()) return;
    out += el;
    if (it->second > 1) out += std::to_string(it->second);
    n.erase(it);
  };
  if (n.count("C")) { put("C"); put("H"); }
  while (!n.empty()) put(string(n.begin()->first));
  return out;
}

int Shell::coordination() const
{
  int n = 0;
  for (const Ligand& l : ligands) n += (int)l.donors.size();
  return n;
}

static vector<Shell> shellsOf(const vector<Atom>& atoms,
                              const vector<vector<int>>& mols, double extra)
{
  vector<Shell> out;
  const vector<int> of = moleculeOf(atoms, mols);
  const double reach = 2*largestRadius(atoms) + kShellTol + extra;
  const Grid grid(atoms, std::max(reach, 0.1) + 1e-6);
  for (size_t m = 0; m < atoms.size(); m++) {
    if (!isMetal(atoms[m].el)) continue;
    map<int, vector<Donor>> per;
    for (int j : grid.near((int)m)) {
      if (!isDonor(atoms[j].el)) continue;
      const double d = dist(atoms[m], atoms[j]);
      if (d <= radius(atoms[m].el) + radius(atoms[j].el) + kShellTol + extra)
        per[of[j]].push_back(Donor{j, rounded(d, 3)});
    }
    Shell sh;
    sh.ion = (int)m;
    for (auto& p : per) {
      std::stable_sort(p.second.begin(), p.second.end(),
                       [](const Donor& a, const Donor& b)
                       { return a.distance < b.distance; });
      sh.ligands.push_back(Ligand{formula(atoms, mols[p.first]), p.second});
    }
    out.push_back(sh);
  }
  return out;
}

vector<Shell> shells(const vector<Atom>& atoms, double extra)
{
  return shellsOf(atoms, molecules(atoms), extra);
}

HBondOptions::HBondOptions()
  : maxDistance(HBondRule::kMaxDistance), maxAngle(HBondRule::kMaxAngle) {}

static int atomicNumber(const string& el)
{
  static const map<string, int> z = {{"H", 1}, {"N", 7}, {"O", 8}, {"F", 9},
                                     {"S", 16}, {"Cl", 17}, {"Br", 35}};
  auto it = z.find(el);
  return it == z.end() ? 0 : it->second;
}

static double length(const double v[3])
{
  return std::sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
}

vector<HBond> hbonds(const vector<Atom>& atoms, const HBondOptions& opt)
{
  vector<HBond> out;
  const int n = (int)atoms.size();
  const bool drawn = !opt.bonds.empty();
  if (n < 2 || (drawn && opt.bonds.size() != atoms.size())) return out;
  HBondRule::Cell cell;
  if (opt.lattice.size() == 9) cell = HBondRule::Cell(&opt.lattice[0]);
  auto hidden = [&](int i) { return i < (int)opt.hidden.size() && opt.hidden[i]; };
  auto vec = [&](int from, int to, double v[3]) {
    v[0] = atoms[to].x - atoms[from].x;
    v[1] = atoms[to].y - atoms[from].y;
    v[2] = atoms[to].z - atoms[from].z;
    cell.reduce(v);
  };
  auto covalent = [&](int i, int j) {
    if (drawn) {
      const vector<int>& b = opt.bonds[i];
      return std::find(b.begin(), b.end(), j) != b.end();
    }
    if (!cell.periodic) return bonded(atoms[i], atoms[j]);
    double v[3];
    vec(i, j, v);
    return length(v) <= radius(atoms[i].el) + radius(atoms[j].el) + kBondTol;
  };

  vector<double> xyz(3 * n);
  vector<int> z(n), donorOf(n, -1);
  vector<char> acceptor(n, 0);
  for (int i = 0; i < n; i++) {
    xyz[3*i] = atoms[i].x;
    xyz[3*i + 1] = atoms[i].y;
    xyz[3*i + 2] = atoms[i].z;
    z[i] = atomicNumber(atoms[i].el);
  }

  // The donor of each hydrogen: its first N, O, F or S as drawn, or else
  // the nearest heavy atom in covalent range, which has to be one of those.
  static const vector<Atom> none;   // with drawn bonds the grid is not asked
  const Grid grid(drawn ? none : atoms, radius("H") + largestRadius(atoms) + kBondTol + 1e-6);
  vector<int> lone;   // non-metal atoms without a covalent neighbour
  if (!drawn) {
    vector<vector<int>> mols = molecules(atoms);
    for (const vector<int>& m : mols) if (m.size() == 1) lone.push_back(m[0]);
  }
  for (int h = 0; h < n; h++) {
    if (z[h] != 1 || hidden(h)) continue;
    int dn = -1;
    if (drawn) {
      for (int j : opt.bonds[h])
        if (j >= 0 && j < n && HBondRule::donorElement(z[j])) { dn = j; break; }
    } else {
      double best = 0.;
      auto consider = [&](int i) {
        if (i == h || atoms[i].el == "H" || isMetal(atoms[i].el)) return;
        double v[3];
        vec(h, i, v);
        const double d = length(v);
        if (d <= radius("H") + radius(atoms[i].el) + kBondTol && (dn < 0 || d < best)) {
          dn = i;
          best = d;
        }
      };
      for (int i : grid.near(h)) consider(i);
      // A hydrogen wrapped to the other face of the cell from its donor.
      if (dn < 0 && cell.periodic) for (int i = 0; i < n; i++) consider(i);
      if (dn >= 0 && (best <= 0. || !HBondRule::donorElement(z[dn]))) dn = -1;
    }
    donorOf[h] = dn;
  }
  for (int i = 0; i < n; i++) {
    if (hidden(i)) continue;
    if (HBondRule::acceptorElement(z[i])) acceptor[i] = 1;
    else if (opt.halides && HBondRule::halideElement(z[i]))
      acceptor[i] = drawn ? opt.bonds[i].empty()
                          : std::binary_search(lone.begin(), lone.end(), i);
  }

  for (const HBondRule::Found& f :
       HBondRule::search(xyz, donorOf, acceptor, cell, opt.maxDistance, opt.maxAngle,
                         [&](int d, int a) { return covalent(d, a); })) {
    double dh[3], ha[3];
    vec(f.donor, f.h, dh);
    for (int k = 0; k < 3; k++) ha[k] = f.da[k] - dh[k];
    const double dhLen = length(dh), daLen = length(f.da);
    const double cs = (dh[0]*f.da[0] + dh[1]*f.da[1] + dh[2]*f.da[2]) / (dhLen * daLen);
    const double ang = std::acos(std::max(-1., std::min(1., cs))) *
                       (180. / 3.14159265358979323846);
    // Without a cell straight from the coordinates, as scripts/ecce_contacts.py has it.
    const double distHA = cell.periodic ? length(ha) : dist(atoms[f.h], atoms[f.acceptor]);
    const double distDA = cell.periodic ? daLen : dist(atoms[f.donor], atoms[f.acceptor]);
    out.push_back(HBond{f.donor, f.h, f.acceptor, rounded(distHA, 3), rounded(distDA, 3),
                        rounded(ang, 1), {f.da[0], f.da[1], f.da[2]}});
  }
  return out;
}

string shellKey(const vector<Atom>& atoms, const Shell& shell)
{
  map<std::tuple<string, string, int>, int> n;
  for (const Ligand& l : shell.ligands) {
    map<string, int> els;
    for (const Donor& d : l.donors) els[atoms[d.index].el]++;
    string don;
    for (const auto& e : els) {
      if (!don.empty()) don += ',';
      don += e.first;
      if (e.second > 1) don += std::to_string(e.second);
    }
    n[std::make_tuple(don, l.formula, (int)l.donors.size())]++;
  }
  string out;
  for (const auto& t : n) {
    const int dent = std::get<2>(t.first);
    if (!out.empty()) out += ", ";
    out += std::to_string(t.second) + "\xc3\x97" + std::get<0>(t.first) + "(" +
           std::get<1>(t.first);
    if (dent == 2) out += ", bidentate";
    else if (dent == 3) out += ", tridentate";
    else if (dent == 4) out += ", tetradentate";
    else if (dent > 4) out += ", " + std::to_string(dent) + "-dentate";
    out += ")";
  }
  return atoms[shell.ion].el + ": " + (out.empty() ? "no contacts" : out);
}

static string hbondKeyOf(const vector<Atom>& atoms, const vector<HBond>& bonds,
                         const vector<vector<int>>& mols)
{
  const vector<int> of = moleculeOf(atoms, mols);
  map<std::tuple<string, string, string, string>, int> n;
  for (const HBond& b : bonds) {
    const int kd = of[b.donor], ka = of[b.acceptor];
    if (kd == ka) continue;   // within a molecule: not a pattern of ligands
    n[std::make_tuple(formula(atoms, mols[kd]), atoms[b.donor].el,
                      formula(atoms, mols[ka]), atoms[b.acceptor].el)]++;
  }
  string out;
  for (const auto& t : n) {
    if (!out.empty()) out += ", ";
    out += std::to_string(t.second) + "\xc3\x97" + std::get<1>(t.first) + "(" +
           std::get<0>(t.first) + ")>" + std::get<3>(t.first) + "(" +
           std::get<2>(t.first) + ")";
  }
  return out;
}

string hbondKey(const vector<Atom>& atoms, const vector<HBond>& bonds)
{
  return hbondKeyOf(atoms, bonds, molecules(atoms));
}

string patternKey(const vector<Atom>& atoms, bool withHBonds, const HBondOptions& opt)
{
  const vector<vector<int>> mols = molecules(atoms);
  vector<string> keys;
  for (const Shell& s : shellsOf(atoms, mols, 0.)) keys.push_back(shellKey(atoms, s));
  std::sort(keys.begin(), keys.end());
  string out;
  for (const string& k : keys) out += (out.empty() ? "" : "; ") + k;
  if (out.empty()) out = "no metal";
  if (withHBonds) {
    const string hk = hbondKeyOf(atoms, hbonds(atoms, opt), mols);
    out += " | HB " + (hk.empty() ? "none" : hk);
  }
  return out;
}

vector<Group> group(const vector<string>& patterns, const vector<double>& energy,
                    const vector<bool>& has)
{
  auto lower = [&](int a, int b) {
    if (has[a] != has[b]) return (bool)has[a];
    return has[a] && energy[a] < energy[b];
  };
  vector<Group> out;
  map<string, size_t> at;
  for (int i = 0; i < (int)patterns.size(); i++) {
    auto it = at.find(patterns[i]);
    if (it == at.end()) {
      at[patterns[i]] = out.size();
      out.push_back(Group{patterns[i], vector<int>(1, i), i});
      continue;
    }
    Group& g = out[it->second];
    g.members.push_back(i);
    if (lower(i, g.lowest)) g.lowest = i;
  }
  std::stable_sort(out.begin(), out.end(), [&](const Group& a, const Group& b)
                   { return lower(a.lowest, b.lowest); });
  return out;
}

vector<Row> table(const vector<Atom>& atoms, const HBondOptions& opt)
{
  const vector<vector<int>> mols = molecules(atoms);
  const vector<int> of = moleculeOf(atoms, mols);
  vector<Row> out;
  for (const Shell& s : shellsOf(atoms, mols, 0.))
    for (const Ligand& l : s.ligands)
      for (const Donor& d : l.donors)
        out.push_back(Row{Row::COORDINATION, s.ion, d.index, -1, d.distance, 0.,
                          0., l.formula, (int)l.donors.size()});
  for (const HBond& b : hbonds(atoms, opt))
    out.push_back(Row{Row::HBOND, b.donor, b.acceptor, b.h, b.distDA, b.distHA,
                      b.angle, formula(atoms, mols[of[b.acceptor]]), 0});
  std::stable_sort(out.begin(), out.end(), [](const Row& a, const Row& b) {
    return std::make_tuple((int)a.kind, a.centre, a.distance) <
           std::make_tuple((int)b.kind, b.centre, b.distance);
  });
  return out;
}

vector<Row> around(const vector<Atom>& atoms, int atom, const HBondOptions& opt)
{
  vector<Row> out;
  if (atom < 0 || atom >= (int)atoms.size()) return out;
  for (const Row& r : table(atoms, opt))
    if (r.centre == atom || r.partner == atom || r.h == atom) out.push_back(r);
  if (!isMetal(atoms[atom].el)) {
    const vector<vector<int>> mols = molecules(atoms);
    const vector<int> of = moleculeOf(atoms, mols);
    for (int j : mols[of[atom]])
      if (j != atom && bonded(atoms[atom], atoms[j]))
        out.push_back(Row{Row::COVALENT, atom, j, -1,
                          rounded(dist(atoms[atom], atoms[j]), 3), 0., 0.,
                          formula(atoms, mols[of[j]]), 0});
  }
  std::stable_sort(out.begin(), out.end(), [](const Row& a, const Row& b)
                   { return a.distance < b.distance; });
  return out;
}

string label(const vector<Atom>& atoms, int atom)
{
  if (atom < 0 || atom >= (int)atoms.size()) return "";
  return atoms[atom].el + std::to_string(atom + 1);
}

const char *kindName(Row::Kind kind)
{
  return kind == Row::COORDINATION ? "coordination"
       : kind == Row::HBOND ? "hydrogen bond" : "covalent bond";
}

string csvField(const string& s)
{
  if (s.find_first_of(",\"\r\n") == string::npos) return s;
  string out = "\"";
  for (char c : s) { if (c == '"') out += '"'; out += c; }
  return out + "\"";
}

string text(const vector<Atom>& atoms, const vector<Row>& rows, char sep)
{
  const vector<string> head = {"Centre", "Partner",
      "Distance (\xc3\x85; D...A of a hydrogen bond)", "Kind",
      "Angle H-D...A (degrees)", "Hydrogen", "Distance H...A (\xc3\x85)",
      "Molecule of partner", "Denticity"};
  string out;
  auto line = [&](const vector<string>& f) {
    for (size_t i = 0; i < f.size(); i++) {
      if (i) out += sep;
      out += sep == ',' ? csvField(f[i]) : f[i];
    }
    out += '\n';
  };
  auto num = [](double v, int digits) {
    char b[64];
    snprintf(b, sizeof b, "%.*f", digits, v);
    return string(b);
  };
  line(head);
  for (const Row& r : rows) {
    const bool hb = r.kind == Row::HBOND;
    line({label(atoms, r.centre), label(atoms, r.partner), num(r.distance, 3),
          kindName(r.kind), hb ? num(r.angle, 1) : "", label(atoms, r.h),
          hb ? num(r.distHA, 3) : "", r.molecule,
          r.denticity ? std::to_string(r.denticity) : ""});
  }
  return out;
}

}
