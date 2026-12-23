#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "tdat/WaterShell.H"

using std::string;
using std::vector;

namespace watershell {

namespace {

const std::map<string,double>& nonmetalRadii()
{
  static const std::map<string,double> r = {
    {"H",1.10},{"B",1.92},{"C",1.70},{"N",1.55},{"O",1.52},{"F",1.47},
    {"Si",2.10},{"P",1.80},{"S",1.80},{"Cl",1.75},{"As",1.85},{"Se",1.90},
    {"Br",1.85},{"Te",2.06},{"I",1.98},{"He",1.40},{"Ne",1.54},{"Ar",1.88},
    {"Kr",2.02},{"Xe",2.16}};
  return r;
}

double contact(const string& s)
{
  auto it = nonmetalRadii().find(s);
  return it == nonmetalRadii().end() ? 2.0 : it->second;
}

Vec minus(const Vec& a, const Vec& b) { return {{a[0]-b[0], a[1]-b[1], a[2]-b[2]}}; }
Vec along(const Vec& p, const Vec& u, double t)
{
  return {{p[0]+t*u[0], p[1]+t*u[1], p[2]+t*u[2]}};
}
double dot(const Vec& a, const Vec& b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }
double norm(const Vec& a) { return sqrt(dot(a, a)); }
Vec unit(const Vec& a)
{
  const double n = norm(a);
  return n > 1.e-9 ? Vec{{a[0]/n, a[1]/n, a[2]/n}} : Vec{{0, 0, 1}};
}
Vec cross(const Vec& a, const Vec& b)
{
  return {{a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]}};
}

struct Obstacle { Vec at; double reach; };

/// Repulsion of site k; its share of the gradient goes to g.
double repel(const vector<Vec>& sites, size_t k, const vector<Vec>& bound,
             const vector<Obstacle>& others, const Vec& ion, double distance, Vec& g)
{
  double e = 0;
  g = Vec{{0, 0, 0}};
  auto from = [&](const Vec& v) {
    const Vec d = minus(sites[k], v);
    const double r2 = std::max(1.e-4, dot(d, d));
    const double f = 1 / (r2 * r2 * r2);
    e += f;
    g = along(g, d, -6 * f / r2);
  };
  for (const Vec& v : bound) from(v);
  for (size_t j = 0; j < sites.size(); j++) if (j != k) from(sites[j]);
  const Vec o = along(ion, sites[k], distance);
  for (const Obstacle& x : others) {
    const Vec d = minus(o, x.at);
    const double r = std::max(1.e-3, norm(d));
    if (r >= x.reach) continue;
    const double in = 1 - r / x.reach;
    e += 20 * in * in;
    g = along(g, d, -40 * in / (x.reach * r) * distance);
  }
  return e;
}

} // namespace

bool isMetal(const string& s)
{
  return s != "Nub" && !s.empty() && !nonmetalRadii().count(s);
}

double usualDistance(const string& s)
{
  static const std::map<string,double> d = {
    {"Li",1.95},{"Na",2.40},{"K",2.80},{"Rb",2.95},{"Cs",3.10},{"Be",1.62},
    {"Mg",2.08},{"Ca",2.42},{"Sr",2.62},{"Ba",2.80},{"Al",1.88},{"Ga",1.96},
    {"In",2.15},{"Sc",2.15},{"Y",2.36},{"Ti",2.03},{"V",2.05},{"Cr",2.00},
    {"Mn",2.18},{"Fe",2.10},{"Co",2.08},{"Ni",2.06},{"Cu",2.00},{"Zn",2.09},
    {"Cd",2.28},{"Hg",2.34},{"Ag",2.35},{"Pb",2.55},{"La",2.56},{"Ce",2.54},
    {"Pr",2.52},{"Nd",2.50},{"Sm",2.46},{"Eu",2.44},{"Gd",2.42},{"Tb",2.40},
    {"Dy",2.38},{"Ho",2.37},{"Er",2.36},{"Tm",2.34},{"Yb",2.33},{"Lu",2.32},
    {"Th",2.45},{"U",2.42}};
  auto it = d.find(s);
  return it == d.end() ? 2.10 : it->second;
}

vector<int> donors(const vector<string>& symbols, const vector<Vec>& xyz,
                   const vector<std::pair<int,int> >& bonds, int ion)
{
  static const std::set<string> kinds = {"N","O","F","P","S","Cl","Se","Br","I"};
  std::set<int> found;
  for (const auto& b : bonds) {
    const int other = b.first == ion ? b.second : b.second == ion ? b.first : -1;
    if (other >= 0 && symbols[other] != "Nub") found.insert(other);
  }
  //  An ion set down next to a molecule often has no bonds drawn.
  for (size_t i = 0; i < symbols.size(); i++)
    if ((int)i != ion && kinds.count(symbols[i]) &&
        norm(minus(xyz[i], xyz[ion])) <
            usualDistance(symbols[ion]) + 0.35 + contact(symbols[i]) - contact("O"))
      found.insert((int)i);
  return vector<int>(found.begin(), found.end());
}

vector<Water> complete(const vector<string>& symbols, const vector<Vec>& xyz,
                       int ion, const vector<int>& bound, int n,
                       double distance, bool& tight)
{
  const Vec centre = xyz[ion];
  vector<Vec> fixed;
  vector<Obstacle> others;
  for (int i : bound) fixed.push_back(unit(minus(xyz[i], centre)));
  for (size_t i = 0; i < xyz.size(); i++)
    if ((int)i != ion && symbols[i] != "Nub" &&
        std::find(bound.begin(), bound.end(), (int)i) == bound.end())
      others.push_back({xyz[i], 0.85 * (contact(symbols[i]) + contact("O"))});

  //  Several starts from a fixed sequence: one can stop at a poorer shell.
  unsigned int seed = 12345;
  auto random = [&seed]() {
    seed = seed * 1103515245u + 12345u;
    return ((seed >> 16) & 0x7fff) / 16383.5 - 1.0;
  };
  vector<Vec> best;
  double lowest = 1.e300;
  for (int start = 0; start < 24 && n > 0; start++) {
    vector<Vec> sites(n);
    for (Vec& s : sites) { const double x = random(), y = random(); s = unit({{x, y, random()}}); }
    auto total = [&](const vector<Vec>& at) {
      //  Each pair of new sites once, as the forces have it.
      double e = 0;
      Vec g;
      for (size_t k = 0; k < at.size(); k++)
        e += repel(vector<Vec>(at.begin(), at.begin() + k + 1), k, fixed, others,
                   centre, distance, g);
      return e;
    };
    double step = 0.1, e = total(sites);
    for (int it = 0; it < 2000 && step > 1.e-7; it++) {
      vector<Vec> pull(n);
      double most = 0;
      for (int k = 0; k < n; k++) {
        Vec g;
        repel(sites, k, fixed, others, centre, distance, g);
        pull[k] = along(g, sites[k], -dot(g, sites[k]));
        most = std::max(most, norm(pull[k]));
      }
      if (most < 1.e-7) break;
      vector<Vec> next(n);
      for (int k = 0; k < n; k++) next[k] = unit(along(sites[k], pull[k], -step / most));
      const double f = total(next);
      if (f < e) { sites = next; e = f; step = std::min(0.2, step * 1.3); }
      else step *= 0.4;
    }
    if (e < lowest - 1.e-9) { lowest = e; best = sites; }
  }

  vector<Water> out;
  const double half = 104.5 / 2 * M_PI / 180, oh = 0.96;
  auto place = [&](const Vec& u, double turned) {
    const Vec p = unit(cross(u, fabs(u[0]) < 0.7 ? Vec{{1, 0, 0}} : Vec{{0, 1, 0}}));
    const Vec q = cross(u, p);
    const Vec w = along(Vec{{0, 0, 0}}, p, cos(turned));
    const Vec side = along(w, q, sin(turned));
    Water x;
    x.o = along(centre, u, distance);
    const Vec middle = along(x.o, u, oh * cos(half));
    x.h1 = along(middle, side, oh * sin(half));
    x.h2 = along(middle, side, -oh * sin(half));
    return x;
  };
  for (const Vec& u : best) out.push_back(place(u, 0));
  //  Each water turned about M-O to where its H are furthest from the rest.
  for (int pass = 0; pass < 3; pass++)
    for (size_t k = 0; k < out.size(); k++) {
      Water chosen = out[k];
      double widest = -1.e300;
      for (int a = 0; a < 24; a++) {
        const Water w = place(best[k], a * M_PI / 24);
        double crowd = 0;
        auto see = [&](const Vec& at) {
          crowd += pow(norm(minus(w.h1, at)), -6) + pow(norm(minus(w.h2, at)), -6);
        };
        for (size_t i = 0; i < xyz.size(); i++)
          if ((int)i != ion && symbols[i] != "Nub") see(xyz[i]);
        for (size_t j = 0; j < out.size(); j++)
          if (j != k) { see(out[j].o); see(out[j].h1); see(out[j].h2); }
        if (-crowd > widest + 1.e-9) { widest = -crowd; chosen = w; }
      }
      out[k] = chosen;
    }

  tight = false;
  for (size_t k = 0; k < out.size(); k++) {
    for (const Obstacle& x : others)
      if (norm(minus(out[k].o, x.at)) < 0.75 / 0.85 * x.reach) tight = true;
    for (int i : bound)
      if (norm(minus(out[k].o, xyz[i])) < 2.2) tight = true;
    for (size_t j = 0; j < k; j++)
      if (norm(minus(out[k].o, out[j].o)) < 2.2) tight = true;
  }
  return out;
}

} // namespace watershell
