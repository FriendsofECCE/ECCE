#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <random>
#include <sstream>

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

vector<int> touching(const Molecule& mol, const Coords& xyz, int ion, double reach)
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
    if (g.first < reach && g.first <= gaps[0].first + 0.5) near.push_back(g.second);
  return near;
}

string contacts(const Molecule& mol, const Coords& xyz, int ion, double reach)
{
  std::map<string, vector<double> > by;
  for (int i : touching(mol, xyz, ion, reach))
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

//  ---------------------------------------------------- one ion on a cluster
namespace {

const double BOHR = 0.529177210903, HARTREE = 2625.4996;

/// How far outside the surface of the nearest atom.
double gapTo(const Molecule& cluster, const Vec& at, int *nearest = 0)
{
  double least = 1.e9;
  for (size_t i = 0; i < cluster.xyz.size(); i++) {
    const double r = radius(cluster.symbols[i]);
    const double gap = dist(cluster.xyz[i], at) - (r > 0 ? r : 1.5);
    if (gap < least) { least = gap; if (nearest) *nearest = (int)i; }
  }
  return least;
}

/// Much nearer to an atom than a bond: the point charges have collapsed.
bool isFused(const Molecule& cluster, const string& ion, const Vec& at)
{
  for (size_t i = 0; i < cluster.xyz.size(); i++) {
    const string& s = cluster.symbols[i];
    const double d = dist(cluster.xyz[i], at);
    if (d < (s == "H" || radius(s) <= 0 ? 1.3 : 0.87 * usualDistance(ion, s))) return true;
  }
  return false;
}

enum Outcome { SETTLED, AWAY, FUSED, FAILED };

/// Quasi-Newton in the three coordinates of the ion.  xtb's own optimiser
/// can't do it: with the cluster fixed it stops without moving the ion.
Outcome settle(const Molecule& cluster, const string& ion, const Force& force, Vec& at, double& energy)
{
  const double LONGEST = 0.5;                            // bohr
  Vec g;
  if (!force(at, energy, g)) return FAILED;
  double h[3][3];
  auto reset = [&]() {
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) h[i][j] = i == j ? 20 : 0;
  };
  reset();
  double longest = LONGEST;
  int back = 0;
  for (int step = 0; step < 200; step++) {
    if (gapTo(cluster, at) > 5) return AWAY;
    if (isFused(cluster, ion, at)) return FUSED;
    if (norm(g) < 1.e-5) return SETTLED;
    Vec p;
    for (int i = 0; i < 3; i++) p[i] = -(h[i][0]*g[0] + h[i][1]*g[1] + h[i][2]*g[2]);
    if (dot(p, g) >= 0) { reset(); p = Vec{{-20*g[0], -20*g[1], -20*g[2]}}; }
    const double length = norm(p);
    if (length > longest) for (double& v : p) v *= longest / length;
    const Vec to = add(at, p, BOHR);
    double e;
    Vec gNew;
    if (!force(to, e, gNew)) return FAILED;
    const Vec y = add(gNew, g, -1);
    const double sy = dot(p, y);
    if (sy > 1.e-12) {
      Vec hy;
      for (int i = 0; i < 3; i++) hy[i] = h[i][0]*y[0] + h[i][1]*y[1] + h[i][2]*y[2];
      const double f = (1 + dot(y, hy) / sy) / sy;
      for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) h[i][j] += f * p[i]*p[j] - (hy[i]*p[j] + p[i]*hy[j]) / sy;
    }
    if (e > energy + 1.e-9) {                            // too far: shorter from here
      longest = 0.3 * norm(p);
      if (++back % 3 == 0) reset();
      if (longest < 1.e-5) return norm(g) < 1.e-4 ? SETTLED : FAILED;
      continue;
    }
    longest = std::min(LONGEST, 2 * longest);
    back = 0;
    at = to; energy = e; g = gNew;
  }
  return FAILED;
}

/// The direction in which a place where the ion rests goes downhill; false for
/// a true minimum.  A start in a mirror plane never leaves the plane.
bool downhill(const Force& force, const Vec& at, Vec& direction, bool& failed)
{
  const double d = 0.03;                                 // bohr
  double a[3][3], v[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, e;
  for (int i = 0; i < 3; i++) {
    Vec p = at, m = at, gp, gm;
    p[i] += d * BOHR;
    m[i] -= d * BOHR;
    if (!force(p, e, gp) || !force(m, e, gm)) { failed = true; return false; }
    for (int j = 0; j < 3; j++) a[i][j] = (gp[j] - gm[j]) / (2 * d);
  }
  for (int i = 0; i < 3; i++) for (int j = 0; j < i; j++) a[i][j] = a[j][i] = (a[i][j] + a[j][i]) / 2;
  for (int sweep = 0; sweep < 20; sweep++)               // Jacobi rotations
    for (int p = 0; p < 2; p++)
      for (int q = p + 1; q < 3; q++) {
        if (fabs(a[p][q]) < 1.e-14) continue;
        const double t = 0.5 * atan2(2 * a[p][q], a[q][q] - a[p][p]);
        const double c = cos(t), s = sin(t);
        for (int k = 0; k < 3; k++) {
          const double x = a[k][p], y = a[k][q];
          a[k][p] = c * x - s * y; a[k][q] = s * x + c * y;
        }
        for (int k = 0; k < 3; k++) {
          const double x = a[p][k], y = a[q][k];
          a[p][k] = c * x - s * y; a[q][k] = s * x + c * y;
          const double vx = v[k][p], vy = v[k][q];
          v[k][p] = c * vx - s * vy; v[k][q] = s * vx + c * vy;
        }
      }
  int low = 0;
  for (int i = 1; i < 3; i++) if (a[i][i] < a[low][low]) low = i;
  direction = Vec{{v[0][low], v[1][low], v[2][low]}};
  return a[low][low] < -1.e-4;
}

/// Equal by symmetry: the same distances to the atoms of each element.  Wide,
/// as an ion on one flat valley stops anywhere along it; the energies decide.
bool samePlace(const Molecule& cluster, const Vec& a, const Vec& b)
{
  std::map<string, std::pair<vector<double>, vector<double> > > by;
  for (size_t i = 0; i < cluster.xyz.size(); i++) {
    auto& d = by[cluster.symbols[i]];
    d.first.push_back(dist(cluster.xyz[i], a));
    d.second.push_back(dist(cluster.xyz[i], b));
  }
  for (auto& kv : by) {
    vector<double>& p = kv.second.first, & q = kv.second.second;
    std::sort(p.begin(), p.end());
    std::sort(q.begin(), q.end());
    for (size_t i = 0; i < p.size(); i++) if (fabs(p[i] - q[i]) > 0.3) return false;
  }
  return true;
}

} // namespace

Molecule withIon(const Molecule& cluster, const string& ion, const Vec& at)
{
  Molecule all = cluster;
  all.symbols.push_back(ion);
  all.xyz.push_back(at);
  return all;
}

Vec farAway(const Molecule& cluster)
{
  double x = -1.e9;
  Vec far = {{0, 0, 0}};
  for (const Vec& p : cluster.xyz) if (p[0] > x) { x = p[0]; far = p; }
  far[0] += 12;
  return far;
}

vector<int> pieceCharges(const Molecule& cluster, int charge)
{
  const int n = (int)cluster.symbols.size();
  vector<int> piece(n);
  for (int i = 0; i < n; i++) piece[i] = i;
  for (bool changed = true; changed; ) {
    changed = false;
    for (const auto& b : cluster.bonds) {
      const int low = std::min(piece[b.first], piece[b.second]);
      if (piece[b.first] == low && piece[b.second] == low) continue;
      piece[b.first] = piece[b.second] = low;
      changed = true;
    }
  }
  std::map<int, int> size;                               // by the first atom
  for (int p : piece) size[p]++;
  vector<int> charges;
  int largest = -1, most = 0, rest = charge;
  for (const auto& kv : size) {
    if (kv.second > most) { most = kv.second; largest = (int)charges.size(); }
    const string& s = cluster.symbols[kv.first];
    int q = 0;
    if (kv.second == 1)
      q = s == "F" || s == "Cl" || s == "Br" || s == "I" ? -1 : usualCharge(s);
    charges.push_back(q);
    rest -= q;
  }
  if (largest >= 0) charges[largest] += rest;
  return charges;
}

bool readXtbGradient(const string& energyFile, const string& gradientFile,
                     double& energy, Vec& gradient)
{
  auto number = [](string s) {
    std::replace(s.begin(), s.end(), 'D', 'E');
    return atof(s.c_str());
  };
  string line, last, a, b, c;
  std::ifstream e(energyFile);
  bool have = false;
  while (std::getline(e, line)) {
    std::istringstream in(line);
    if (line.empty() || line[0] == '$' || !(in >> a >> b)) continue;
    energy = number(b);
    have = true;
  }
  std::ifstream g(gradientFile);
  while (std::getline(g, line) && line.compare(0, 4, "$end") != 0) last = line;
  std::istringstream in(last);
  if (!have || !(in >> a >> b >> c)) return false;
  gradient = Vec{{number(a), number(b), number(c)}};
  return std::isfinite(energy) && std::isfinite(norm(gradient));
}

vector<Vec> siteStarts(const Molecule& cluster, const string& ion, int starts,
                       unsigned seed)
{
  vector<Vec> places;
  const int n = (int)cluster.xyz.size();
  if (n < 1) return places;
  const double out = std::max(0.9, usualDistance(ion, "O") - radius("O") + 0.5);
  Dice dice(seed);
  for (int made = 0; made < starts; made++)
    for (int attempt = 0; attempt < 1000; attempt++) {
      const int i = std::min(n - 1, (int)(n * dice.uniform()));
      const double r = radius(cluster.symbols[i]);
      const Vec at = add(cluster.xyz[i], dice.direction(), (r > 0 ? r : 1.5) + out);
      if (gapTo(cluster, at) < out - 1.e-6) continue;    // inside another atom's reach
      places.push_back(at);
      break;
    }
  return places;
}

SiteScan scanSites(const Molecule& cluster, const string& ion, int starts,
                   unsigned seed, const Force& force,
                   const std::function<bool(int)>& next)
{
  SiteScan scan;
  vector<Site> all;                                      // energies in Hartree
  auto keep = [&](vector<Site>& in, const Vec& at, double energy, int found) {
    for (Site& s : in)
      if (fabs(s.energy - energy) * HARTREE < 0.3 && samePlace(cluster, s.at, at)) {
        s.found += found;
        if (energy < s.energy) { s.energy = energy; s.at = at; }
        return;
      }
    Site s;
    s.at = at;
    s.energy = energy;
    s.found = found;
    in.push_back(s);
  };
  const vector<Vec> places = siteStarts(cluster, ion, starts, seed);
  scan.starts = (int)places.size();
  for (size_t i = 0; i < places.size() && !scan.stopped; i++) {
    if (!next((int)i)) { scan.stopped = true; break; }
    Vec at = places[i];
    double energy = 0;
    const Outcome o = settle(cluster, ion, force, at, energy);
    if (o == SETTLED) { scan.settled++; keep(all, at, energy, 1); }
    else if (!next((int)i)) scan.stopped = true;         // cancelled within a run
    else if (o == AWAY) scan.away++;
    else if (o == FUSED) scan.fused++;
    else scan.failed++;
  }
  //  A place between two sites is no site: go down from it to both sides.
  for (int round = 0; round < 4 && !scan.stopped; round++) {
    vector<Site> checked;
    bool changed = false;
    for (const Site& s : all) {
      Vec way;
      bool failed = false;
      if (!next(std::max(0, scan.starts - 1))) { scan.stopped = true; break; }
      if (!downhill(force, s.at, way, failed)) { keep(checked, s.at, s.energy, s.found); continue; }
      changed = true;
      for (double side : {0.3, -0.3}) {
        Vec at = add(s.at, way, side * BOHR);
        double energy = 0;
        //  Counted once, on the first side.
        if (settle(cluster, ion, force, at, energy) == SETTLED)
          keep(checked, at, energy, side > 0 ? s.found : 0);
      }
    }
    if (scan.stopped) break;
    all = checked;
    if (!changed) break;
  }
  std::sort(all.begin(), all.end(),
            [](const Site& a, const Site& b) { return a.energy < b.energy; });
  std::map<string, bool> seen;
  const double lowest = all.empty() ? 0 : all[0].energy;
  for (Site& s : all) {
    const Molecule both = withIon(cluster, ion, s.at);
    s.energy = (s.energy - lowest) * HARTREE;
    s.touching = touching(both, both.xyz, (int)cluster.xyz.size(), SITE_REACH);
    const size_t n = s.touching.size();
    s.kind = n == 0 ? "loose" : n == 1 ? "terminal" : n == 2 ? "bridging" : "pocket";
    s.first = !seen[s.kind];
    seen[s.kind] = true;
  }
  scan.sites = all;
  return scan;
}

} // namespace ionstarts
