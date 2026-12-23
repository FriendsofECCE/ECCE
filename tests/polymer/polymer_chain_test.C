// Polymer crystals from backbone torsions (#694), without a window.
// The repeat units are made here from ideal bond lengths and angles, as a
// drawing would give them; the expected periods are the measured ones.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
  using namespace std;

#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/PolymerChain.H"
#include "tdat/PolymerCrystal.H"
#include "tdat/TAtm.H"

static int failed = 0;
static void check(bool ok, const string& what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) failed++;
}
#define CHECK(cond, what) do { const bool ok_ = (cond); check(ok_, what); } while (0)
static void within(double got, double lo, double hi, const string& what)
{
  char b[80];
  snprintf(b, sizeof b, ": %.3f (%.3f to %.3f)", got, lo, hi);
  check(got >= lo && got <= hi, what + b);
}

struct P { double v[3]; };
static P sub(P a, P b) { return P{{a.v[0]-b.v[0], a.v[1]-b.v[1], a.v[2]-b.v[2]}}; }
static P crossp(P a, P b)
{
  return P{{a.v[1]*b.v[2]-a.v[2]*b.v[1], a.v[2]*b.v[0]-a.v[0]*b.v[2],
            a.v[0]*b.v[1]-a.v[1]*b.v[0]}};
}
static P unitp(P a)
{
  const double l = sqrt(a.v[0]*a.v[0] + a.v[1]*a.v[1] + a.v[2]*a.v[2]);
  return P{{a.v[0]/l, a.v[1]/l, a.v[2]/l}};
}

// A molecule atom by atom: bonded to a, angle with b, torsion with c.
struct Mol {
  vector<string> el;
  vector<P> x;
  vector<pair<int, int> > bonds;
  int add(const string& e, int a = -1, int b = -1, int c = -1, double r = 0,
          double th = 0, double ph = 0)
  {
    P p{{0, 0, 0}};
    th *= M_PI / 180;
    ph *= M_PI / 180;
    if (a >= 0 && b < 0) p = P{{r, 0, 0}};
    if (b >= 0) {
      const P u = unitp(sub(x[a], x[b]));
      const P ref = c < 0 ? P{{0.1, 1, 0.3}} : sub(x[b], x[c]);
      const P n = unitp(crossp(ref, u)), m = crossp(n, u);
      for (int k = 0; k < 3; k++)
        p.v[k] = x[a].v[k] + r * (-cos(th)*u.v[k] + sin(th)*cos(ph)*m.v[k] +
                                  sin(th)*sin(ph)*n.v[k]);
    }
    el.push_back(e);
    x.push_back(p);
    if (a >= 0) bonds.push_back(make_pair(a, (int)x.size() - 1));
    return (int)x.size() - 1;
  }
  void fill(Fragment& f) const
  {
    f.clear();
    f.setLattice(0);
    for (size_t i = 0; i < x.size(); i++) f.addAtom(new TAtm(el[i].c_str(), x[i].v), 0);
    for (const auto& b : bonds) f.addBond(b.first, b.second, 1.0);
  }
};

// H-(X2)n-H with all backbone torsions trans; ends: atoms 0 and the last.
static Mol zigzag(int n, const string& side, double r)
{
  Mol m;
  int c = m.add("H"), b = m.add("C", c, -1, -1, 1.09), a = -1;
  for (int i = 0; i < n; i++) {
    const int next = m.add(i + 1 < n ? "C" : "H", b, c, a, i + 1 < n ? 1.53 : 1.09,
                           109.47, 180);
    m.add(side, b, c, next, r, 109.47, 120);
    m.add(side, b, c, next, r, 109.47, -120);
    a = c; c = b; b = next;
  }
  // The last backbone atom's end H is found by the caller.
  return m;
}

// H-NH-(CH2)n-[NH-CO-(CH2)m]-CO-H; m = 0: nylon n+1.
static Mol nylon(int n, int m, int& last)
{
  Mol u;
  int c = u.add("H"), b = u.add("N", c, -1, -1, 1.01), a = -1;
  vector<string> kind(1, "N");
  for (int i = 0; i < n; i++) kind.push_back("CH2");
  if (m) { kind.push_back("N"); kind.push_back("CO"); }
  for (int i = 0; i < m; i++) kind.push_back("CH2");
  kind.push_back("CO");
  kind.push_back("H");
  for (size_t i = 0; i + 1 < kind.size(); i++) {
    const string& k = kind[i];
    const string& t = kind[i + 1];
    const double r = t == "H" ? 1.10 : k == "N" ? (t == "CO" ? 1.33 : 1.46) :
                     t == "N" ? (k == "CO" ? 1.33 : 1.46) :
                     k == "CO" || t == "CO" ? 1.51 : 1.53;
    const double th = i == 0 ? 112 : k == "N" ? 122 : k == "CO" ? 116 : 111.5;
    const int next = u.add(t == "CO" || t == "CH2" ? "C" : t, b, c, a, r, th, 180);
    if (k == "CH2") {
      u.add("H", b, c, next, 1.09, 109, 121);
      u.add("H", b, c, next, 1.09, 109, -121);
    } else {
      u.add(k == "N" ? "H" : "O", b, c, next, k == "N" ? 1.01 : 1.23,
            i == 0 ? 109 : k == "N" ? 119 : 121, i == 0 ? 130 : 180);
    }
    if (t == "H") last = next;
    a = c; c = b; b = next;
  }
  return u;
}

static double away(const Fragment& f, int i, const string& el, double lo)
{
  // Shortest distance above lo to an atom el, over the periodic images.
  double best = 99;
  unique_ptr<vector<MPoint> > a(f.getLattice()->toVectors());
  const double *x = f.atomRef(i)->coordinates();
  for (size_t j = 0; j < f.numAtoms(); j++) {
    if (f.atomRef(j)->atomicSymbol() != el) continue;
    const double *y = f.atomRef(j)->coordinates();
    for (int k = 0; k < 125; k++) {
      const int u = k % 5 - 2, v = k / 5 % 5 - 2, w = k / 25 - 2;
      const double r = hypot(hypot(
        y[0]-x[0] + u*(*a)[0].x() + v*(*a)[1].x() + w*(*a)[2].x(),
        y[1]-x[1] + u*(*a)[0].y() + v*(*a)[1].y() + w*(*a)[2].y()),
        y[2]-x[2] + u*(*a)[0].z() + v*(*a)[1].z() + w*(*a)[2].z());
      if (r > lo && r < best) best = r;
    }
  }
  return best;
}

static bool make(const string& name, const Mol& m, const polymer::ChainSpec& s,
                 Fragment& f, polymer::ChainResult& c, polymer::Report& r)
{
  string err;
  m.fill(f);
  bool ok = polymer::buildFromTorsions(f, s, c, err);
  if (ok) printf("%s\n%s", name.c_str(), c.text().c_str());
  ok = ok && polymer::buildCrystal(f, 1, 1, 1, r, err);
  if (ok) printf("%s", r.text().c_str());
  check(ok, name + " is built " + err);
  if (!ok) return false;
  CHECK(r.chains == s.chains && r.along[2] == 1 && !r.along[0] && !r.along[1],
        name + ": chains endless along c only");
  CHECK(r.warnings.empty() && c.warnings.empty(), name + ": no warning");
  CHECK(fabs(r.density - s.density) < 1e-3, name + ": the chosen density");
  return true;
}

int main()
{
  Fragment f;
  polymer::ChainResult c;
  polymer::Report r;
  string err;

  polymer::ChainSpec pe;
  pe.torsions = {180};
  pe.density = 1.0;
  pe.chains = 2;
  Mol m = zigzag(2, "H", 1.09);
  pe.ends = {0, 5};
  CHECK(m.el[5] == "H", "end of ethane");
  if (make("polyethylene from ethane", m, pe, f, c, r)) {
    within(c.repeat, 2.53, 2.55, "c");
    CHECK(c.units == 1 && f.numAtoms() == 12, "one C2H4 along c, two chains");
    within(r.crossMin, 1.52, 1.54, "C-C through the cell face");
    within(max(c.cell[0], c.cell[1]), 6.8, 8.0, "a (measured 7.40)");
    within(min(c.cell[0], c.cell[1]), 4.5, 5.4, "b (measured 4.93)");
  }
  m = zigzag(1, "H", 1.09);
  pe.ends = {0, 2};
  if (make("polyethylene from methane", m, pe, f, c, r)) {
    within(c.repeat, 2.53, 2.55, "c");
    CHECK(c.units == 2 && c.turns == 1, "2/1 along c");
  }
  pe.torsions = {180, 180, 180, 180};
  if (make("polyethylene, four CH2 in the list", m, pe, f, c, r))
    within(c.repeat, 5.06, 5.10, "c");

  // Isotactic polypropylene, 3/1 helix, c = 6.50 A, 0.936 g/cm3.
  m = zigzag(2, "H", 1.09);
  Mol pp;
  for (int sign = 1; sign >= -1; sign -= 2) {
    pp = m;
    const int h = sign > 0 ? 6 : 7;             // on the second C
    pp.el[h] = "C";
    const P d = unitp(sub(pp.x[h], pp.x[2]));
    for (int k = 0; k < 3; k++) pp.x[h].v[k] = pp.x[2].v[k] + 1.53 * d.v[k];
    for (int k = -1; k <= 1; k++) pp.add("H", h, 2, 1, 1.09, 110, 180 + 120 * k);
    polymer::ChainSpec s;
    s.ends = {0, 5};
    s.density = 0.90;
    bool found = false;
    for (int g = 60; g >= -60; g -= 120) {
      s.torsions = {180, (double)g};
      Fragment t;
      pp.fill(t);
      if (!polymer::buildFromTorsions(t, s, c, err)) { printf("%s\n", err.c_str()); continue; }
      printf("(180, %d): c %.2f, %s\n", g, c.repeat,
             c.warnings.empty() ? "no warning" : c.warnings[0].c_str());
      if (!c.warnings.empty()) continue;
      found = true;
      if (make("isotactic polypropylene", pp, s, f, c, r)) {
        CHECK(c.units == 3 && c.turns == 1, "3/1 helix");
        within(c.repeat, 6.3, 6.7, "c (measured 6.50)");
      }
    }
    CHECK(found, "one sign of the gauche torsion fits this hand of the unit");
  }

  // PTFE: 13/6 below 19 C (c = 16.9 A), 15/7 above (19.5 A).
  m = zigzag(1, "F", 1.34);
  polymer::ChainSpec tf;
  tf.ends = {0, 2};
  tf.density = 2.3;
  tf.torsions = {163.5};
  if (make("PTFE", m, tf, f, c, r)) {
    CHECK((c.units == 13 && c.turns == 6) || (c.units == 15 && c.turns == 7),
          "13/6 or 15/7");
    within(c.rise, 1.28, 1.32, "rise of a CF2 (measured 1.30)");
  }
  tf.units = 15;
  if (make("PTFE, 15 units asked for", m, tf, f, c, r))
    CHECK(c.units == 15 && c.turns == 7, "15/7");

  // A ring in the backbone stays as drawn: only the bond between rings turns.
  m = Mol();
  for (int i = 0; i < 12; i++) {
    const double a = M_PI / 3 * (i % 6), d = i < 6 ? 1.39 : 2.48;
    m.el.push_back(i < 6 ? "C" : "H");
    m.x.push_back(P{{d * cos(a), d * sin(a), 0}});
    m.bonds.push_back(make_pair(i % 6, i < 6 ? (i + 1) % 6 : i));
  }
  polymer::ChainSpec ring;
  ring.ends = {6, 9};
  ring.torsions = {180};
  ring.density = 1.3;
  if (make("poly(p-phenylene)", m, ring, f, c, r))
    within(c.rise, 4.2, 4.3, "length of one ring in the chain");

  // Extended nylons: c = 17.2 A (6,6), 17.2 A (6, two units).
  for (int kind = 0; kind < 2; kind++) {
    int last = 0;
    m = kind ? nylon(5, 0, last) : nylon(6, 4, last);
    polymer::ChainSpec s;
    s.ends = {0, last};
    s.torsions = {180};
    s.density = 1.2;
    s.chains = 1 + kind;
    s.antiparallel = kind == 1;
    const string name = kind ? "nylon 6" : "nylon 6,6";
    if (!make(name, m, s, f, c, r)) continue;
    within(c.repeat, 16.8, 17.7, "c (measured 17.2)");
    within(c.angleChange, 0, 2, "largest change of an angle");
    for (size_t i = 0; i < f.numAtoms(); i++)
      if (f.atomRef(i)->atomicSymbol() == "O") {
        within(away(f, (int)i, "C", 0.5), 1.22, 1.24, "C=O");
        within(away(f, (int)i, "N", 0.5), 2.2, 2.35, "O to N in the amide");
      } else if (f.atomRef(i)->atomicSymbol() == "N") {
        within(away(f, (int)i, "C", 0.5), 1.32, 1.34, "C-N");
        within(away(f, (int)i, "O", 2.5), 2.6, 3.2, "N...O to the next chain");
      }
    CHECK(!r.hbonds.empty() && r.text().find("N-H...O") != string::npos,
          "the hydrogen bonds are listed");
    bool faces = false;
    for (const string& h : r.hbonds) faces = faces || h.find("next cell") != string::npos;
    CHECK(faces, "one of them goes through a cell face");
  }

  // Not possible, or not enough to go on.
  polymer::ChainSpec bad;
  bad.torsions = {0};
  zigzag(1, "H", 1.09).fill(f);
  bad.ends = {0, 2};
  CHECK(!polymer::buildFromTorsions(f, bad, c, err) &&
        err.find("does not close") != string::npos, "all cis makes rings: " + err);
  CHECK(f.numAtoms() == 5, "the drawing is left alone");
  bad.ends.clear();
  CHECK(!polymer::buildFromTorsions(f, bad, c, err) && err.find("Select") == 0, err);
  bad.ends = {0, 5};
  bad.torsions = {180, 60, 60};
  zigzag(2, "H", 1.09).fill(f);
  CHECK(!polymer::buildFromTorsions(f, bad, c, err) &&
        err.find("2 backbone bonds") != string::npos, err);

  printf("%d failed\n", failed);
  return failed ? 1 : 0;
}
