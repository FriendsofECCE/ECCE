#include "tdat/CifWater.H"

#include <algorithm>
#include <cmath>
#include <map>
#include <unordered_map>

using std::map;
using std::string;
using std::vector;

namespace {

const double PI = 3.14159265358979323846;
const double OH = 0.96, HOH = 104.5 * PI / 180, CLASH = 1.5;
const double ACC_MIN = 2.5, ACC_MAX = 3.2;

struct V {
  double x, y, z;
  V(double a = 0, double b = 0, double c = 0) : x(a), y(b), z(c) {}
  V operator+(const V& o) const { return V(x + o.x, y + o.y, z + o.z); }
  V operator-(const V& o) const { return V(x - o.x, y - o.y, z - o.z); }
  V operator*(double s) const { return V(x * s, y * s, z * s); }
};
double dot(const V& a, const V& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double len(const V& a) { return sqrt(dot(a, a)); }
V cross(const V& a, const V& b)
{
  return V(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
V unit(const V& a) { return a * (1 / len(a)); }

// Covalent radii (A) of the non-metals, 0 for a metal.
double nonMetal(const string& s)
{
  static const map<string, double> r = {
    {"H", 0.31}, {"B", 0.84}, {"C", 0.76}, {"N", 0.71}, {"O", 0.66}, {"F", 0.57},
    {"Si", 1.11}, {"P", 1.07}, {"S", 1.05}, {"Cl", 1.02}, {"Ge", 1.20}, {"As", 1.19},
    {"Se", 1.20}, {"Br", 1.20}, {"Te", 1.38}, {"I", 1.39}, {"At", 1.50},
    {"He", 0.28}, {"Ne", 0.58}, {"Ar", 1.06}, {"Kr", 1.16}, {"Xe", 1.40}};
  map<string, double>::const_iterator it = r.find(s);
  return it == r.end() ? 0 : it->second;
}

bool bonded(const string& a, const string& b, double d)
{
  return d < nonMetal(a) + nonMetal(b) + 0.25;
}

// Brese & O'Keeffe (1991) Acta Cryst. B47, 192: R0 (A) of the bond to O2-, for
// the usual charge of the metal; b = 0.37 A.  0 when the metal is not listed.
double r0(const string& s)
{
  static const map<string, double> r = {
    {"Li", 1.466}, {"Na", 1.80}, {"K", 2.13}, {"Rb", 2.26}, {"Cs", 2.42},
    {"Be", 1.381}, {"Mg", 1.693}, {"Ca", 1.967}, {"Sr", 2.118}, {"Ba", 2.29},
    {"Al", 1.651}, {"Sc", 1.849}, {"Ti", 1.815}, {"V", 1.803}, {"Cr", 1.724},
    {"Mn", 1.790}, {"Fe", 1.759}, {"Co", 1.692}, {"Ni", 1.654}, {"Cu", 1.679},
    {"Zn", 1.704}, {"Ga", 1.730}, {"Y", 2.014}, {"Zr", 1.937}, {"Nb", 1.911},
    {"Mo", 1.907}, {"Ag", 1.805}, {"Cd", 1.904}, {"In", 1.902}, {"Sn", 1.905},
    {"La", 2.172}, {"Ce", 2.151}, {"Gd", 2.065}, {"Hf", 1.923}, {"Ta", 1.920},
    {"W", 1.921}, {"Hg", 1.93}, {"Tl", 2.172}, {"Pb", 2.112}, {"Bi", 2.09},
    {"Th", 2.167}, {"U", 2.075}, {"Sb", 1.973}, {"Ru", 1.834}, {"Rh", 1.793},
    {"Pd", 1.792}, {"Os", 1.811}, {"Ir", 1.916}, {"Pt", 1.879}, {"Re", 1.97},
    {"Tc", 1.909}, {"Pr", 2.138}, {"Nd", 2.105}, {"Sm", 2.088}, {"Eu", 2.074},
    {"Tb", 2.032}, {"Dy", 2.001}, {"Ho", 2.025}, {"Er", 1.988}, {"Tm", 2.000},
    {"Yb", 1.965}, {"Lu", 1.971}};
  map<string, double>::const_iterator it = r.find(s);
  return it == r.end() ? 0 : it->second;
}

// The same for the highest common oxidation state, where that differs:
// Cr(VI), Mn(VII), Ru(VI), Os(VIII), Sb(V) (IUCr table bvparm2020).
double r0Highest(const string& s)
{
  static const map<string, double> r = {
    {"Cr", 1.794}, {"Mn", 1.79}, {"Ru", 1.87}, {"Os", 1.92}, {"Sb", 1.912}};
  map<string, double>::const_iterator it = r.find(s);
  return std::max(r0(s), it == r.end() ? 0 : it->second);
}

// An O-H bond takes at least 0.8 of the two valence units of the oxygen, which
// leaves at most 1.2 for M-OH and 0.4 for M-OH2.  M-OH is near 1; a terminal
// oxygen of an orthovanadate goes down to 1.16.  Between them: no offer.
const double OXO = 1.1;

bool acceptor(const string& s)
{
  return s == "O" || s == "N" || s == "F" || s == "Cl" || s == "Br" || s == "S";
}

struct Near {
  size_t atom;
  V d;                                   // from the centre to this image
};

// Atoms round an atom, images included, through bins of one cutoff.
class Images
{
public:
  Images(const double c[3][3], const vector<CifWater::Atom>& atoms, double cut)
    : p_cut(cut)
  {
    for (int i = 0; i < 3; i++) p_v[i] = V(c[i][0], c[i][1], c[i][2]);
    const double vol = dot(p_v[0], cross(p_v[1], p_v[2]));
    double pad[3];
    for (int i = 0; i < 3; i++) {
      p_rec[i] = cross(p_v[(i + 1) % 3], p_v[(i + 2) % 3]) * (1 / vol);
      pad[i] = cut * len(p_rec[i]) + 1e-6;
    }
    for (size_t a = 0; a < atoms.size(); a++) {
      const V in = wrap(V(atoms[a].x[0], atoms[a].x[1], atoms[a].x[2]));
      p_home.push_back(in);
      double f[3];
      int lo[3], hi[3];
      for (int i = 0; i < 3; i++) {
        f[i] = dot(in, p_rec[i]);
        lo[i] = int(ceil(-pad[i] - f[i]));
        hi[i] = int(floor(1 + pad[i] - f[i]));
      }
      for (int i = lo[0]; i <= hi[0]; i++) for (int j = lo[1]; j <= hi[1]; j++)
        for (int k = lo[2]; k <= hi[2]; k++) {
          const V p = in + p_v[0] * i + p_v[1] * j + p_v[2] * k;
          p_bins[key(bin(p.x), bin(p.y), bin(p.z))].push_back(Near{a, p});
        }
    }
  }

  // The atom itself is left out, its images are not.
  vector<Near> around(size_t a) const
  {
    vector<Near> out;
    const V& p = p_home[a];
    for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) for (int k = -1; k <= 1; k++) {
      std::unordered_map<long long, vector<Near> >::const_iterator b =
          p_bins.find(key(bin(p.x) + i, bin(p.y) + j, bin(p.z) + k));
      if (b == p_bins.end()) continue;
      for (const Near& n : b->second) {
        const V d = n.d - p;
        const double r = len(d);
        if (r < p_cut && !(n.atom == a && r < 1e-3)) out.push_back(Near{n.atom, d});
      }
    }
    std::sort(out.begin(), out.end(), [](const Near& l, const Near& r) {
      const double a2 = dot(l.d, l.d), b2 = dot(r.d, r.d);
      return fabs(a2 - b2) > 1e-9 ? a2 < b2 : l.atom < r.atom;
    });
    return out;
  }

private:
  V wrap(const V& p) const
  {
    V q = p;
    for (int i = 0; i < 3; i++) q = q - p_v[i] * floor(dot(p, p_rec[i]) + 1e-9);
    return q;
  }
  long long bin(double x) const { return (long long)floor(x / p_cut); }
  static long long key(long long i, long long j, long long k)
  {
    return ((i + 100000) * 400009 + j + 100000) * 400009 + k + 100000;
  }

  double p_cut;
  V p_v[3], p_rec[3];
  vector<V> p_home;
  std::unordered_map<long long, vector<Near> > p_bins;
};

// Any unit vector at right angles to u.
V normal(const V& u)
{
  return unit(cross(u, fabs(u.x) < 0.8 ? V(1, 0, 0) : V(0, 1, 0)));
}

struct Site {
  size_t atom;
  int n;                                 // hydrogens wanted
  vector<Near> fixed;                    // atoms of the file
  vector<Near> mates;                    // other sites, Near::atom = site index
  vector<vector<V> > trial;              // directions of its hydrogens
  vector<double> alone;                  // score of a trial without the mates
  int now = -1;
};

// More than all the soft terms of a site together, so that only an atom within
// CLASH takes away the place.
const double WALL = 1e4;

// Lower is better; from WALL upwards there is a clash.
double scoreFixed(const vector<V>& us, const Site& s, const vector<CifWater::Atom>& atoms)
{
  double e = 0;
  for (const V& u : us) {
    double best = 0;
    for (const Near& n : s.fixed) {
      const string& el = atoms[n.atom].sym;
      const double d = len(n.d), r = len(n.d - u * OH);
      if (r < CLASH) { e += WALL * (1 + CLASH - r); continue; }
      if (acceptor(el)) {
        const double c = dot(u, n.d) / d;
        if (d >= ACC_MIN && d <= ACC_MAX && c > 0)
          best = std::max(best, pow(c, 6) * (1 + 0.5 * (ACC_MAX - d) / (ACC_MAX - ACC_MIN)));
      } else if (el == "H") {
        e += 3 * std::max(0.0, 2.1 - r);
      } else {
        e += 1.5 * std::max(0.0, 2.7 - r);     // metals, and the centre of an anion
      }
    }
    e -= best;
  }
  return e;
}

double scoreMates(const vector<V>& us, const Site& s, const vector<Site>& sites)
{
  double e = 0;
  for (const Near& m : s.mates) {
    const Site& o = sites[m.atom];
    if (o.now < 0) continue;
    // An image of the site itself turns with it.
    const vector<V>& other = &o == &s ? us : o.trial[o.now];
    for (const V& w : other)
      for (const V& u : us) {
        const double r = len(m.d + w * OH - u * OH);
        if (r < CLASH) e += WALL * (1 + CLASH - r);
        else e += 3 * std::max(0.0, 2.1 - r);
      }
  }
  return e;
}

void makeTrials(Site& s, const vector<CifWater::Atom>& atoms)
{
  vector<V> first, acc;
  for (const Near& n : s.fixed)
    if (acceptor(atoms[n.atom].sym) && len(n.d) >= ACC_MIN && len(n.d) <= ACC_MAX)
      acc.push_back(unit(n.d));
  first = acc;
  const int N = 80;
  for (int i = 0; i < N; i++) {
    const double z = 1 - (2 * i + 1.0) / N, r = sqrt(1 - z * z), a = i * PI * (3 - sqrt(5.0));
    first.push_back(V(r * cos(a), r * sin(a), z));
  }
  if (s.n == 1) {
    V away;
    for (const Near& n : s.fixed)
      if (nonMetal(atoms[n.atom].sym) == 0 && len(n.d) < 3) away = away - unit(n.d);
    if (len(away) > 0.1) first.push_back(unit(away));
    for (const V& u : first) s.trial.push_back(vector<V>(1, u));
  } else {
    // Between two acceptors the difference to 104.5 degrees is shared.
    for (size_t i = 0; i < acc.size(); i++)
      for (size_t j = i + 1; j < acc.size(); j++) {
        const V sum = acc[i] + acc[j], dif = acc[i] - acc[j];
        if (len(sum) < 0.1 || len(dif) < 0.1) continue;
        const V b = unit(sum) * cos(HOH / 2), p = unit(dif) * sin(HOH / 2);
        s.trial.push_back({b + p, b - p});
      }
    for (const V& u : first) {
      const V p = normal(u), q = cross(u, p);
      for (int k = 0; k < 24; k++) {
        const double t = k * PI / 12;
        s.trial.push_back({u, u * cos(HOH) + (p * cos(t) + q * sin(t)) * sin(HOH)});
      }
    }
  }
  for (const vector<V>& t : s.trial) s.alone.push_back(scoreFixed(t, s, atoms));
}

string sentence(const string& what, const vector<string>& labels, const string& why)
{
  vector<string> seen;
  for (const string& l : labels)
    if (std::find(seen.begin(), seen.end(), l) == seen.end()) seen.push_back(l);
  string list;
  for (size_t i = 0; i < seen.size() && i < 6; i++) list += (i ? ", " : "") + seen[i];
  if (seen.size() > 6) list += " and " + std::to_string(seen.size() - 6) + " more";
  return std::to_string(labels.size()) + " " + what + " (" + list + "), counting the bonds "
         "to atoms in neighbouring cells. " + why;
}

} // namespace

vector<CifWater::Oxygen> CifWater::bare(const double cell[3][3], const vector<Atom>& atoms,
                                        vector<Doubt>* doubt)
{
  vector<Oxygen> out;
  if (doubt) doubt->clear();
  const Images im(cell, atoms, 3.2);
  for (size_t a = 0; a < atoms.size(); a++) {
    if (atoms[a].sym != "O") continue;
    Oxygen o;
    o.atom = a;
    double metals = 0;
    bool complete = false, partial = atoms[a].unsure, close = false, unknown = false;
    for (const Near& n : im.around(a)) {
      const Atom& b = atoms[n.atom];
      const double d = len(n.d);
      if (nonMetal(b.sym) > 0) {
        const bool bond = bonded("O", b.sym, d);
        // Two positions of one split oxygen are no peroxide.
        if (b.sym == "O" && (bond || d < 2.2) && (atoms[a].unsure || b.unsure)) partial = true;
        else if (bond) { complete = true; break; }
        else if (b.sym == "O" && d < 2.2) close = true;
        continue;
      }
      // Without a parameter a bond counts one half, as in a hydrate or an
      // oxide of six-coordinate M(3+): enough to tell an oxide, no more.
      const double r = r0(b.sym), s = r > 0 ? exp((r - d) / 0.37) : (d < 2.6 ? 0.5 : 0);
      if (r > 0 && exp((r0Highest(b.sym) - d) / 0.37) >= OXO) { complete = true; break; }
      if (r <= 0 && d < 2.9) unknown = true;
      if (s <= 0.08) continue;
      o.valence += s * b.occ;
      metals += b.occ;
      if (b.unsure) partial = true;
    }
    o.metals = (int)lround(metals);
    if (complete || o.valence >= 1.3 || o.metals > 4) continue;
    if (!partial && !close && !unknown) { out.push_back(o); continue; }
    if (!doubt) continue;
    Doubt u;
    u.atom = a;
    u.why = partial ? PARTIAL : close ? CLOSE : UNKNOWN;
    doubt->push_back(u);
  }
  return out;
}

vector<CifWater::Hydrogen> CifWater::place(const double cell[3][3], const vector<Atom>& atoms,
                                           const vector<int>& count, vector<size_t>& unplaced)
{
  unplaced.clear();
  const Images im(cell, atoms, 4.3);
  vector<Site> sites;
  vector<int> siteOf(atoms.size(), -1);
  for (size_t a = 0; a < atoms.size() && a < count.size(); a++) {
    if (count[a] < 1) continue;
    siteOf[a] = (int)sites.size();
    Site s;
    s.atom = a;
    s.n = std::min(count[a], 2);
    s.fixed = im.around(a);
    sites.push_back(s);
  }
  for (Site& s : sites) {
    for (const Near& n : s.fixed)
      if (siteOf[n.atom] >= 0) s.mates.push_back(Near{(size_t)siteOf[n.atom], n.d});
    makeTrials(s, atoms);
  }
  // One after the other until none turns any more.
  for (int sweep = 0; sweep < 12; sweep++) {
    bool turned = false;
    for (Site& s : sites) {
      const int before = s.now;
      double low = before < 0 ? 1e30
          : s.alone[before] + scoreMates(s.trial[before], s, sites) - 1e-6;
      if (before < 0) s.now = 0;             // so that its own images count
      int pick = s.now;
      for (size_t t = 0; t < s.trial.size(); t++) {
        if (s.alone[t] >= low) continue;
        const double e = s.alone[t] + scoreMates(s.trial[t], s, sites);
        if (e < low) { low = e; pick = (int)t; }
      }
      s.now = pick;
      if (pick != before) turned = true;
    }
    if (!turned) break;
  }
  vector<Hydrogen> out;
  for (Site& s : sites) {
    if (s.alone[s.now] + scoreMates(s.trial[s.now], s, sites) >= WALL / 2) {
      s.now = -1;                            // the later ones have its room
      unplaced.push_back(s.atom);
      continue;
    }
    for (const V& u : s.trial[s.now]) {
      Hydrogen h;
      h.oxygen = s.atom;
      h.x[0] = atoms[s.atom].x[0] + OH * u.x;
      h.x[1] = atoms[s.atom].x[1] + OH * u.y;
      h.x[2] = atoms[s.atom].x[2] + OH * u.z;
      out.push_back(h);
    }
  }
  return out;
}

vector<string> CifWater::checkBonds(const double cell[3][3], const vector<Atom>& atoms)
{
  const Images im(cell, atoms, 3.1);
  vector<string> shortC, loneH, many;
  for (size_t a = 0; a < atoms.size(); a++) {
    const string& el = atoms[a].sym;
    const size_t most = el == "C" || el == "N" ? 4 : el == "O" ? 3 : el == "H" || el == "F" ? 1 : 0;
    if (most == 0) continue;
    vector<V> to;
    bool metal = false, boron = false, close = false;
    for (const Near& n : im.around(a)) {
      const string& e2 = atoms[n.atom].sym;
      const double d = len(n.d);
      if (d < 1.9) close = true;
      if (nonMetal(e2) == 0) { if (d < 2.7) metal = true; continue; }
      if (!bonded(el, e2, d)) continue;
      if (e2 == "B") boron = true;
      to.push_back(n.d);
    }
    const string name = atoms[a].label.empty() ? el : atoms[a].label;
    if (el == "H") {
      if (!close) loneH.push_back(name);
      // A hydrogen midway between two atoms of a strong hydrogen bond is right.
      if (to.size() > 2) many.push_back(name);
      continue;
    }
    if (boron) continue;                     // clusters have their own rules
    if (to.size() > most) many.push_back(name);
    if (el != "C" || metal) continue;
    // The geometry shows what is missing: a bent C with two neighbours, a
    // pyramidal one with three, a single bond at a C with one.
    bool lacks = to.empty();
    if (to.size() == 1) lacks = len(to[0]) > 1.28;
    double sum = 0;
    for (size_t i = 0; i < to.size(); i++)
      for (size_t j = i + 1; j < to.size(); j++)
        sum += acos(std::max(-1.0, std::min(1.0, dot(unit(to[i]), unit(to[j]))))) * 180 / PI;
    if (to.size() == 2) lacks = sum < 150;
    if (to.size() == 3) lacks = sum < 340;
    if (lacks) shortC.push_back(name);
  }
  vector<string> out;
  if (!shortC.empty())
    out.push_back(sentence("C atoms have fewer bonds than their geometry needs", shortC,
                           "Hydrogens are probably missing from the file."));
  if (!loneH.empty())
    out.push_back(sentence("H atoms have no neighbour within 1.9 \xC3\x85", loneH,
                           "The atom each belongs to may be missing from the file."));
  if (!many.empty())
    out.push_back(sentence("atoms have more bonds than the element can form", many,
                           "Alternative positions may overlap: look at them before a calculation."));
  return out;
}
