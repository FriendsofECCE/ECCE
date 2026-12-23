#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <random>

#include "tdat/IonStarts.H"
#include "tdat/WaterShell.H"

using std::string;
using std::vector;

namespace ionstarts {

namespace {

Vec add(const Vec& a, const Vec& b, double f = 1)
{ return {{a[0] + f * b[0], a[1] + f * b[1], a[2] + f * b[2]}}; }
double dot(const Vec& a, const Vec& b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }
double norm(const Vec& a) { return sqrt(dot(a, a)); }
double dist(const Vec& a, const Vec& b) { return norm(add(a, b, -1)); }
Vec unit(const Vec& a)
{
  const double n = norm(a);
  return n < 1.e-9 ? Vec{{0, 0, 1}} : Vec{{a[0] / n, a[1] / n, a[2] / n}};
}
Vec cross(const Vec& a, const Vec& b)
{ return {{a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]}}; }

/// The distributions of <random> differ between systems; this does not.
class Dice
{
  public:
    explicit Dice(unsigned seed) : p_engine(seed) {}
    double uniform() { return (p_engine() >> 11) * (1.0 / 9007199254740992.0); }
    Vec direction()
    {
      const double z = 2 * uniform() - 1, phi = 2 * M_PI * uniform();
      const double r = sqrt(std::max(0.0, 1 - z * z));
      return {{r * cos(phi), r * sin(phi), z}};
    }
  private:
    std::mt19937_64 p_engine;
};

/// Van der Waals radius; 0 for a metal.
double radius(const string& s)
{
  static const std::map<string,double> r = {
    {"H",1.10},{"B",1.92},{"C",1.70},{"N",1.55},{"O",1.52},{"F",1.47},
    {"Si",2.10},{"P",1.80},{"S",1.80},{"Cl",1.75},{"As",1.85},{"Se",1.90},
    {"Br",1.85},{"I",1.98}};
  auto it = r.find(s);
  return it == r.end() ? 0.0 : it->second;
}

/// Turns v as the rotation that takes unit vector a to unit vector b.
Vec turned(const Vec& v, const Vec& a, const Vec& b)
{
  const double c = dot(a, b);
  if (c < -0.999999) {               // half a turn about any normal of a
    const Vec n = unit(cross(a, fabs(a[0]) < 0.8 ? Vec{{1, 0, 0}} : Vec{{0, 1, 0}}));
    const double d = 2 * dot(n, v);
    return {{d * n[0] - v[0], d * n[1] - v[1], d * n[2] - v[2]}};
  }
  const Vec k = cross(a, b), kv = cross(k, v);
  return add(add(v, kv), cross(k, kv), 1 / (1 + c));
}

Vec spun(const Vec& v, const Vec& axis, double angle)
{
  const double c = cos(angle), s = sin(angle), d = dot(axis, v) * (1 - c);
  const Vec x = cross(axis, v);
  return {{c * v[0] + s * x[0] + d * axis[0], c * v[1] + s * x[1] + d * axis[1],
           c * v[2] + s * x[2] + d * axis[2]}};
}

/// Random directions, pushed apart only until neighbours are `least` apart
/// (radians); six at random hardly ever leave room for each other.
vector<Vec> directions(int n, double least, Dice& dice)
{
  vector<Vec> u;
  for (int i = 0; i < n; i++) u.push_back(dice.direction());
  for (int step = 0; step < 200; step++) {
    double top = -1;
    for (int i = 0; i < n; i++)
      for (int j = 0; j < i; j++) top = std::max(top, dot(u[i], u[j]));
    if (n < 2 || acos(std::min(1.0, top)) >= least) break;
    vector<Vec> moved = u;
    for (int i = 0; i < n; i++)
      for (int j = 0; j < n; j++) {
        if (i == j) continue;
        const Vec d = add(u[i], u[j], -1);
        const double r = std::max(0.2, norm(d));
        moved[i] = add(moved[i], d, 0.05 / (r * r * r));
      }
    for (int i = 0; i < n; i++) u[i] = unit(moved[i]);
  }
  return u;
}

} // namespace

int usualCharge(const string& s)
{
  static const std::map<string,int> q = {
    {"Li",1},{"Na",1},{"K",1},{"Rb",1},{"Cs",1},{"Ag",1},{"Tl",1},{"Au",1},
    {"Al",3},{"Ga",3},{"In",3},{"Sc",3},{"Y",3},{"Cr",3},{"Rh",3},{"Ir",3},
    {"Bi",3},{"La",3},{"Ce",3},{"Pr",3},{"Nd",3},{"Pm",3},{"Sm",3},{"Eu",3},
    {"Gd",3},{"Tb",3},{"Dy",3},{"Ho",3},{"Er",3},{"Tm",3},{"Yb",3},{"Lu",3},
    {"Ti",4},{"Zr",4},{"Hf",4},{"Th",4},{"U",4}};
  auto it = q.find(s);
  if (it != q.end()) return it->second;
  return watershell::isMetal(s) ? 2 : 0;
}

int guessDonor(const Molecule& m)
{
  vector<vector<int> > nb(m.symbols.size());
  for (const auto& b : m.bonds) {
    nb[b.first].push_back(b.second);
    nb[b.second].push_back(b.first);
  }
  int best = -1;
  double most = 0;
  for (size_t i = 0; i < m.symbols.size(); i++) {
    const string& s = m.symbols[i];
    const size_t n = nb[i].size();
    double score = 0;
    if (s == "O") score = n < 2 ? 8 : 5;                // C=O, O-, then OH, ether
    else if (s == "N") score = n < 3 ? 7 : n == 3 ? 4 : 0;
    else if (s == "S") score = n < 3 ? 3 : 0;
    else if (s == "P") score = n < 4 ? 2.5 : 0;
    else if (s == "F" || s == "Cl" || s == "Br" || s == "I") score = n ? 1 : 6;
    else if (s == "C") score = n < 2 ? 2 : 0;           // CO, cyanide
    //  An atom with two or three H (water, an amine) is freer than an ether's.
    for (int j : nb[i]) if (score > 1 && m.symbols[j] == "H") score += 0.1;
    if (score > most) { most = score; best = (int)i; }
  }
  return best;
}

double usualDistance(const string& ion, const string& donor)
{
  static const std::map<string,double> longer = {
    {"N",0.06},{"F",-0.08},{"C",0.05},{"P",0.30},{"S",0.40},{"Cl",0.35},
    {"Se",0.50},{"Br",0.50},{"I",0.75}};
  auto it = longer.find(donor);
  return watershell::usualDistance(ion) + (it == longer.end() ? 0 : it->second);
}

LigandStarts ligandStarts(const string& ion, const Molecule& ligand, int donor,
                          int n, double distance, int starts, unsigned seed)
{
  LigandStarts out;
  const int size = (int)ligand.symbols.size();
  if (n < 1 || donor < 0 || donor >= size || distance <= 0) return out;
  out.mol.symbols.push_back(ion);
  for (int k = 0; k < n; k++) {
    out.mol.symbols.insert(out.mol.symbols.end(), ligand.symbols.begin(),
                           ligand.symbols.end());
    for (const auto& b : ligand.bonds)
      out.mol.bonds.push_back(std::make_pair(1 + k * size + b.first,
                                             1 + k * size + b.second));
  }

  //  Where the donor's lone pairs point: away from what it is bonded to.
  Vec middle = {{0, 0, 0}};
  int bonded = 0;
  for (const auto& b : ligand.bonds) {
    const int other = b.first == donor ? b.second : b.second == donor ? b.first : -1;
    if (other < 0) continue;
    middle = add(middle, unit(add(ligand.xyz[other], ligand.xyz[donor], -1)));
    bonded++;
  }
  //  Flat or tetrahedral donors: the sum of the bonds may vanish.
  const bool aimed = bonded > 0 && norm(middle) > 0.2;
  const Vec away = aimed ? unit(Vec{{-middle[0], -middle[1], -middle[2]}})
                         : Vec{{0, 0, 1}};
  const double tilt = bonded == 1 ? 60 : bonded == 2 ? 35 : 10;    // degrees

  //  0.8 of the van der Waals contact between donors, no more than fits.
  const double donors = 1.6 * std::max(1.4, radius(ligand.symbols[donor]));
  const double least = std::min(2 * asin(std::min(1.0, donors / (2 * distance))),
                                0.75 * sqrt(4 * M_PI / n));
  auto bad = [&](const Coords& xyz, const Coords& next) {
    for (size_t i = 0; i < xyz.size(); i++)
      for (size_t j = 0; j < next.size(); j++) {
        const double r = radius(out.mol.symbols[i]), s = radius(ligand.symbols[j]);
        const double d = dist(xyz[i], next[j]);
        if (i == 0 && r <= 0) {                        // nothing nearer than the donor
          if ((int)j != donor && d < 0.9 * distance) return true;
        } else if (d < 0.68 * (r + (s > 0 ? s : 1.5))) return true;
      }
    return false;
  };

  Dice dice(seed);
  for (int made = 0; made < starts; made++) {
    bool placed = false;
    for (int whole = 0; whole < 20 && !placed; whole++) {
      Coords xyz(1, Vec{{0, 0, 0}});
      placed = true;
      for (const Vec& u : directions(n, least, dice)) {
        bool fits = false;
        for (int attempt = 0; attempt < 100 && !fits; attempt++) {
          //  The donor's outward direction towards the ion, tilted at random.
          Vec to = {{-u[0], -u[1], -u[2]}};
          if (aimed) {
            const Vec side = unit(cross(to, dice.direction()));
            to = spun(to, side, tilt * M_PI / 180 * sqrt(dice.uniform()));
          } else {
            to = dice.direction();
          }
          const double angle = 2 * M_PI * dice.uniform();
          Coords next;
          for (const Vec& p : ligand.xyz) {
            const Vec q = spun(turned(add(p, ligand.xyz[donor], -1), away, to), to, angle);
            next.push_back(add(q, u, distance));
          }
          if (bad(xyz, next)) continue;
          xyz.insert(xyz.end(), next.begin(), next.end());
          fits = true;
        }
        if (!fits) { placed = false; break; }
      }
      if (placed) out.xyz.push_back(xyz);
    }
    if (!placed) out.failed++;
  }
  if (!out.xyz.empty()) out.mol.xyz = out.xyz[0];
  return out;
}

vector<int> touching(const Molecule& mol, const Coords& xyz, int ion)
{
  vector<std::pair<double,int> > gaps;
  for (size_t i = 0; i < xyz.size(); i++) {
    const double r = radius(mol.symbols[i]);
    if ((int)i == ion || mol.symbols[i] == "H" || r <= 0) continue;
    gaps.push_back(std::make_pair(dist(xyz[i], xyz[ion]) - r, (int)i));
  }
  std::sort(gaps.begin(), gaps.end());
  vector<int> near;
  for (const auto& g : gaps)
    if (g.first < 2.5 && g.first <= gaps[0].first + 0.5) near.push_back(g.second);
  return near;
}

string contacts(const Molecule& mol, const Coords& xyz, int ion)
{
  std::map<string, vector<double> > by;
  for (int i : touching(mol, xyz, ion))
    by[mol.symbols[i]].push_back(dist(xyz[i], xyz[ion]));
  string s;
  for (auto& kv : by) {
    std::sort(kv.second.begin(), kv.second.end());
    char text[80];
    const double a = kv.second.front(), b = kv.second.back();
    if (b - a < 0.005) snprintf(text, sizeof text, "%d %s at %.2f \xC3\x85",
                                (int)kv.second.size(), kv.first.c_str(), a);
    else snprintf(text, sizeof text, "%d %s at %.2f to %.2f \xC3\x85",
                  (int)kv.second.size(), kv.first.c_str(), a, b);
    s += (s.empty() ? "" : ", ") + string(text);
  }
  return s.empty() ? "touches nothing" : s;
}

} // namespace ionstarts
