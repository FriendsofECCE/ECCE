//  #1616: Clean on inorganic complexes read from an MVM file that has atoms
//  but no bond records, as the refine table harness writes them. The file goes
//  through FragUtil::load as the Builder's File > Import does, then Clean's
//  own calls (bond orders, ForceField) follow. Every metal-ligand bond must
//  exist, end within 0.2 A of the literature length and never move far out.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

#include "tdat/BondOrderRule.H"
#include "tdat/ForceField.H"
#include "tdat/FragUtil.H"
#include "tdat/Fragment.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "tdat/UFFDesc.H"

using std::string;
using std::vector;

static int failures = 0;

static bool check(bool ok, const string& what)
{
  printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) failures++;
  return ok;
}

struct V { double x, y, z; };
static V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static V operator*(double s, V a) { return {s * a.x, s * a.y, s * a.z}; }
static double dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V cross(V a, V b)
{
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static V unit(V a) { return (1 / sqrt(dot(a, a))) * a; }

typedef vector<std::pair<string, V> > Atoms;

static void perps(V u, V& p1, V& p2)
{
  V a = fabs(u.x) < 0.9 ? V{1, 0, 0} : V{0, 1, 0};
  p1 = unit(cross(u, a));
  p2 = cross(u, p1);
}

//  The same start structures as tests/apps/refine_table_test.py.
static void ammine(Atoms& at, V u, double r)
{
  V n = r * u, p1, p2;
  perps(u, p1, p2);
  at.push_back({"N", n});
  for (int k = 0; k < 3; k++) {
    double a = 2 * M_PI * k / 3;
    at.push_back({"H", n + 0.37 * u + (0.95 * cos(a)) * p1 + (0.95 * sin(a)) * p2});
  }
}

static void aqua(Atoms& at, V u, double r)
{
  V o = r * u, p1, p2;
  perps(u, p1, p2);
  at.push_back({"O", o});
  at.push_back({"H", o + 0.59 * u + 0.76 * p1});
  at.push_back({"H", o + 0.59 * u + (-0.76) * p1});
}

static const vector<V> AXES = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0},
                               {0, 0, 1}, {0, 0, -1}};

static vector<V> antiprism()
{
  double th = 59.3 * M_PI / 180;
  vector<V> out;
  for (int k = 0; k < 4; k++)
    for (int z = 1; z >= -1; z -= 2) {
      double ph = (90.0 * k + (z < 0 ? 45.0 : 0.0)) * M_PI / 180;
      out.push_back({sin(th) * cos(ph), sin(th) * sin(ph), z * cos(th)});
    }
  return out;
}

static string mvm(const string& name, const Atoms& at)
{
  std::ostringstream os;
  os << "title:          " << name << "\ntype:           molecule\n"
     << "cell_units:     angstroms\nnum_atoms:      " << at.size()
     << "\natom_info:      symbol cart\natom_list:\n";
  char buf[120];
  for (auto& a : at) {
    snprintf(buf, sizeof buf, "  %-3s %10.5f %10.5f %10.5f\n", a.first.c_str(),
             a.second.x, a.second.y, a.second.z);
    os << buf;
  }
  return os.str();
}

//  What CleanCmd does before and with the ForceField.
static void clean(Fragment& f)
{
  vector<string> el;
  for (size_t i = 0; i < f.numAtoms(); i++) el.push_back(f.atomRef(i)->atomicSymbol());
  vector<TBond*>* all = f.bonds();
  vector<std::pair<int, int> > pairs;
  vector<TBond*> used;
  for (TBond* b : *all) {
    if (b->order() < 1.0) continue;
    pairs.push_back({b->atom1()->index(), b->atom2()->index()});
    used.push_back(b);
  }
  delete all;
  BondOrderRule::Result r = BondOrderRule::perceive(el, pairs);
  for (size_t i = 0; i < used.size(); i++) used[i]->order(r.orders[i]);
  UFFDesc desc;
  vector<int> none;
  ForceField ff(&f, &none, &desc, 0);
  ff.optimize(100, 0.0001, 5.0);
}

static double dist(const double* p, const double* q)
{
  return sqrt((p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) +
              (p[2] - q[2]) * (p[2] - q[2]));
}

struct Pair { string metal, ligand; int n; double start, lit; };

static void run(const string& name, const Atoms& at, const vector<Pair>& pairs)
{
  Fragment f;
  FragUtil util(&f);
  std::istringstream in(mvm(name, at));
  if (!check(util.load(in, "MVM", 1.0, false) && f.numAtoms() == at.size(),
             name + ": the MVM file loads"))
    return;
  for (const Pair& p : pairs) {
    int bonded = 0;
    for (size_t i = 0; i < f.numAtoms(); i++) {
      TAtm* m = f.atomRef(i);
      if (m->atomicSymbol() != p.metal) continue;
      for (TBond* b : m->bondList()) {
        TAtm* o = b->atom1() == m ? b->atom2() : b->atom1();
        if (o->atomicSymbol() == p.ligand) bonded++;
      }
    }
    char buf[160];
    snprintf(buf, sizeof buf, "%s: %d %s-%s bonds made on import (%d)", name.c_str(),
             p.n, p.metal.c_str(), p.ligand.c_str(), bonded);
    check(bonded == p.n, buf);
  }
  clean(f);
  for (const Pair& p : pairs) {
    vector<double> ds;
    for (size_t i = 0; i < f.numAtoms(); i++) {
      if (f.atomRef(i)->atomicSymbol() != p.metal) continue;
      vector<double> near;
      for (size_t j = 0; j < f.numAtoms(); j++)
        if (f.atomRef(j)->atomicSymbol() == p.ligand)
          near.push_back(dist(f.atomRef(i)->coordinates(), f.atomRef(j)->coordinates()));
      std::sort(near.begin(), near.end());
      for (int k = 0; k < p.n && k < (int)near.size(); k++) ds.push_back(near[k]);
    }
    if (ds.empty()) { check(false, name + ": no " + p.ligand + " found"); continue; }
    double mean = 0, hi = 0;
    for (double d : ds) { mean += d; hi = std::max(hi, d); }
    mean /= ds.size();
    char buf[200];
    snprintf(buf, sizeof buf, "%s: %s-%s start %.3f, after Clean %.3f (max %.3f), "
             "literature %.3f", name.c_str(), p.metal.c_str(), p.ligand.c_str(),
             p.start, mean, hi, p.lit);
    check(fabs(mean - p.lit) <= 0.2 && hi <= p.start + 0.3, buf);
  }
}

int main()
{
  const V o = {0, 0, 0};
  {
    Atoms at = {{"Cr", o}};
    for (V u : AXES) { at.push_back({"C", 2.10 * u}); at.push_back({"O", 3.25 * u}); }
    run("Cr(CO)6", at, {{"Cr", "C", 6, 2.10, 1.918}});
  }
  {
    Atoms at = {{"Pt", o}};
    ammine(at, {1, 0, 0}, 2.10);
    ammine(at, {0, 1, 0}, 2.10);
    at.push_back({"Cl", {-2.40, 0, 0}});
    at.push_back({"Cl", {0, -2.40, 0}});
    run("cisplatin", at, {{"Pt", "N", 2, 2.10, 2.03}, {"Pt", "Cl", 2, 2.40, 2.33}});
  }
  {
    Atoms at = {{"Co", o}};
    for (V u : AXES) ammine(at, u, 2.10);
    run("[Co(NH3)6]3+", at, {{"Co", "N", 6, 2.10, 1.96}});
  }
  {
    Atoms at = {{"La", o}};
    for (V u : antiprism()) aqua(at, u, 2.50);
    run("[La(H2O)8]3+", at, {{"La", "O", 8, 2.50, 2.55}});
  }
  {
    Atoms at = {{"Xe", o}};
    for (int k = 0; k < 4; k++) at.push_back({"F", 2.10 * AXES[k]});
    run("XeF4", at, {{"Xe", "F", 4, 2.10, 1.95}});
  }
  {
    Atoms at = {{"Xe", o}, {"F", 2.10 * AXES[0]}, {"F", 2.10 * AXES[1]}};
    run("XeF2", at, {{"Xe", "F", 2, 2.10, 1.98}});
  }
  printf("\n%d check(s) FAILED\n", failures);
  return failures ? 1 : 0;
}
