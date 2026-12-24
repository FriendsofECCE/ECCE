//  #305: Clean on crowded metal complexes. Ligands of ideal geometry are put
//  on the metal's polyhedron all turned the same way, so that they run into
//  each other, and Clean's own calls (bond orders, then ForceField) follow.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "tdat/BondOrderRule.H"
#include "tdat/ForceField.H"
#include "tdat/Fragment.H"
#include "tdat/TBond.H"
#include "tdat/TPerTab.H"
#include "tdat/UFFDesc.H"

using std::string;
using std::vector;

static int failures = 0;

static void check(bool ok, const string& what)
{
  printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) failures++;
}

struct V { double x, y, z; };
static V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static V operator*(double s, V a) { return {s * a.x, s * a.y, s * a.z}; }
static double dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V cross(V a, V b)
{
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static V unit(V a) { return (1 / sqrt(dot(a, a))) * a; }
static double angle(V a, V b)
{
  return acos(std::max(-1.0, std::min(1.0, dot(unit(a), unit(b))))) * 180 / M_PI;
}

static V at(Fragment& f, int i)
{
  const double* c = f.atomRef(i)->coordinates();
  return {c[0], c[1], c[2]};
}

static int add(Fragment& f, const char* el, V p, int to, double order = 1.0)
{
  double c[3] = {p.x, p.y, p.z};
  f.addAtom(el, c);
  int i = f.numAtoms() - 1;
  if (to >= 0) f.addBond(to, i, order);
  return i;
}

//  Three directions at `tilt` degrees from u, the first at azimuth `phase`.
static vector<V> tripod(V u, double tilt, double phase)
{
  V w = unit(cross(u, fabs(u.z) < 0.9 ? V{0, 0, 1} : V{1, 0, 0}));
  V v = cross(u, w);
  vector<V> d;
  double t = tilt * M_PI / 180;
  for (int k = 0; k < 3; k++) {
    double a = phase + 2 * M_PI * k / 3;
    d.push_back(cos(t) * u + sin(t) * (cos(a) * w + sin(a) * v));
  }
  return d;
}

//  seed 0 turns every ligand and ring the same way; others turn each its own.
static double turn(int seed)
{
  static unsigned long state = 0;
  static int last = -1;
  if (seed != last) { state = 7919UL * seed + 1; last = seed; }
  if (!seed) return 0;
  state = (state * 1103515245UL + 12345UL) & 0x7fffffffUL;
  return 2 * M_PI * (state >> 8) / (double)(0x7fffffffUL >> 8);
}

static void ligand(Fragment& f, const string& kind, V u, double len, int seed)
{
  if (kind == "CO") {
    int c = add(f, "C", len * u, 0);
    add(f, "O", (len + 1.14) * u, c, 3.0);
  } else if (kind == "Cl") {
    add(f, "Cl", len * u, 0);
  } else {
    int p = add(f, "P", len * u, 0);
    for (V d : tripod(u, 65, turn(seed))) {
      V c0 = len * u + 1.84 * d;
      int c = add(f, "C", c0, p);
      if (kind == "PMe3") {
        for (V h : tripod(d, 70.5, turn(seed))) add(f, "H", c0 + 1.09 * h, c);
      } else {                                      // phenyl
        V up = unit(cross(d, u)), side = cross(d, up);
        double t = turn(seed);
        V in = cos(t) * up + sin(t) * side;
        int prev = c, first = c;
        for (int k = 1; k < 6; k++) {
          double a = M_PI + 2 * M_PI * k / 6;
          V r = cos(a) * d + sin(a) * in, cen = c0 + 1.39 * d;
          int n = add(f, "C", cen + 1.39 * r, prev, 1.5);
          add(f, "H", cen + 2.48 * r, n);
          prev = n;
        }
        f.addBond(prev, first, 1.5);
      }
    }
  }
}

static double vdw(const string& e)
{
  return e == "H" ? 1.10 : e == "C" ? 1.70 : e == "O" ? 1.52 : e == "P" ? 1.80 : 1.75;
}

//  Bonds that pass through the middle of a phenyl ring: a tangle that no
//  downhill step undoes.
static int threaded(Fragment& f, const vector<vector<int> >& nb)
{
  int hits = 0;
  for (size_t c = 1; c < nb.size(); c++) {
    if (nb[c].size() != 3 || f.atomRef(c)->atomicSymbol() != "C") continue;
    vector<int> ring(1, c);                        // from the carbon on P round
    int from = -1;
    for (int j : nb[c]) if (f.atomRef(j)->atomicSymbol() == "P") from = j;
    if (from < 0) continue;
    while (true) {
      int next = -1;
      for (int j : nb[ring.back()])
        if (j != from && f.atomRef(j)->atomicSymbol() == "C") next = j;
      from = ring.back();
      if (next < 0 || next == (int)c || ring.size() > 6) break;
      ring.push_back(next);
    }
    if (ring.size() != 6) continue;
    V mid = {0, 0, 0};
    for (int j : ring) mid = mid + (1 / 6.0) * at(f, j);
    V nrm = unit(cross(at(f, ring[0]) - mid, at(f, ring[1]) - mid));
    for (size_t i = 0; i < nb.size(); i++)
      for (int j : nb[i]) {
        if (j < (int)i || std::count(ring.begin(), ring.end(), (int)i) ||
            std::count(ring.begin(), ring.end(), j)) continue;
        V p = at(f, i) - mid, q = at(f, j) - mid;
        double a = dot(p, nrm), b = dot(q, nrm);
        if (a * b >= 0) continue;
        V x = p + (a / (a - b)) * (q - p);
        if (sqrt(dot(x, x)) < 1.25) hits++;
      }
  }
  return hits;
}

struct Worst {
  int threaded;
  double contact;            // smallest distance / sum of vdW radii
  string pair;
  double polyhedron;         // largest deviation of an L-M-L angle, degrees
  double mlMin, mlMax;       // M-L length / sum of covalent radii
  double bond, angle;        // largest change inside the ligands
};

struct Shape { vector<vector<double> > lml; vector<double> bonds, angles; };

static vector<vector<int> > neighbours(Fragment& f)
{
  vector<vector<int> > nb(f.numAtoms());
  vector<TBond*>* all = f.bonds();
  for (TBond* b : *all) {
    nb[b->atom1()->index()].push_back(b->atom2()->index());
    nb[b->atom2()->index()].push_back(b->atom1()->index());
  }
  delete all;
  return nb;
}

static Shape shape(Fragment& f)
{
  Shape s;
  vector<vector<int> > nb = neighbours(f);
  for (int i : nb[0]) {
    s.lml.push_back(vector<double>());
    for (int j : nb[0]) s.lml.back().push_back(i == j ? 0 : angle(at(f, i), at(f, j)));
  }
  for (size_t i = 1; i < nb.size(); i++)
    for (size_t a = 0; a < nb[i].size(); a++) {
      if (nb[i][a] > (int)i) {
        V d = at(f, nb[i][a]) - at(f, i);
        s.bonds.push_back(sqrt(dot(d, d)));
      }
      for (size_t b = 0; b < a; b++)
        if (nb[i][a] && nb[i][b])
          s.angles.push_back(angle(at(f, nb[i][a]) - at(f, i), at(f, nb[i][b]) - at(f, i)));
    }
  return s;
}

static double worst(const vector<double>& a, const vector<double>& b)
{
  double w = 0;
  for (size_t i = 0; i < a.size(); i++) w = std::max(w, fabs(a[i] - b[i]));
  return w;
}

static Worst measure(Fragment& f, const Shape& ideal)
{
  Worst w = {0, 9, "", 0, 9, 0, 0, 0};
  vector<vector<int> > nb = neighbours(f);
  w.threaded = threaded(f, nb);
  int n = f.numAtoms();
  for (int i = 1; i < n; i++) {
    std::set<int> near(nb[i].begin(), nb[i].end());
    near.insert(i);
    for (int pass = 0; pass < 2; pass++) {
      std::set<int> more = near;
      for (int k : near) if (k) more.insert(nb[k].begin(), nb[k].end());
      near = more;
    }
    std::set<int> donors(nb[0].begin(), nb[0].end());
    for (int j = i + 1; j < n; j++) {
      if (near.count(j) || (donors.count(i) && donors.count(j))) continue;
      string a = f.atomRef(i)->atomicSymbol(), b = f.atomRef(j)->atomicSymbol();
      V d = at(f, i) - at(f, j);
      double l = sqrt(dot(d, d)), r = l / (vdw(a) + vdw(b));
      if (r < w.contact) {
        char s[80];
        snprintf(s, sizeof s, "%s%d...%s%d %.2f A", a.c_str(), i + 1, b.c_str(), j + 1, l);
        w.contact = r;
        w.pair = s;
      }
    }
  }
  Shape s = shape(f);
  for (size_t i = 0; i < s.lml.size(); i++)
    w.polyhedron = std::max(w.polyhedron, worst(s.lml[i], ideal.lml[i]));
  w.bond = worst(s.bonds, ideal.bonds);
  w.angle = worst(s.angles, ideal.angles);
  TPerTab tab;
  double rm = tab.covalentRadius(f.atomRef(0)->atomicNumber());
  for (int i : nb[0]) {
    V d = at(f, i) - at(f, 0);
    double r = sqrt(dot(d, d)) / (rm + tab.covalentRadius(f.atomRef(i)->atomicNumber()));
    w.mlMin = std::min(w.mlMin, r);
    w.mlMax = std::max(w.mlMax, r);
  }
  return w;
}

static void show(const char* when, const Worst& w)
{
  printf("     %-6s contact %.2f (%s), M-L %.2f-%.2f of covalent, L-M-L off %.1f, "
         "ligand bonds %.3f A, angles %.1f deg, %d bonds through rings\n", when, w.contact, w.pair.c_str(),
         w.mlMin, w.mlMax, w.polyhedron, w.bond, w.angle, w.threaded);
}

//  What CleanCmd does before and with the ForceField.
static void clean(Fragment& f, string& note)
{
  vector<string> el;
  for (size_t i = 0; i < f.numAtoms(); i++) el.push_back(f.atomRef(i)->atomicSymbol());
  vector<TBond*>* all = f.bonds();
  vector<std::pair<int, int> > pairs;
  for (TBond* b : *all) pairs.push_back({b->atom1()->index(), b->atom2()->index()});
  BondOrderRule::Result r = BondOrderRule::perceive(el, pairs);
  for (size_t i = 0; i < all->size(); i++) (*all)[i]->order(r.orders[i]);
  delete all;
  UFFDesc desc;
  vector<int> none;
  ForceField ff(&f, &none, &desc, 0);
  ff.optimize(100, 0.0001, 5.0);
#ifndef BEFORE_305
  note = ff.crowdedNote();
#endif
}

static const double S = 1 / sqrt(3.0), H = sqrt(0.75);
static const vector<V> tetrahedron = {{S, S, S}, {S, -S, -S}, {-S, S, -S}, {-S, -S, S}};
static const vector<V> square = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
static const vector<V> bipyramid = {{0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-0.5, H, 0}, {-0.5, -H, 0}};
static const vector<V> octahedron = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};

//  UFF's own idea of a phosphine differs from the ideal one put in; what it
//  does to one with room to spare is the measure for the crowded ones.
static Worst roomy = {0, 0, "", 0, 0, 0, 0, 0};

static void run(const char* name, const char* metal, const vector<V>& poly,
                const vector<string>& ligands, double pLen, bool fits, int seed)
{
  Fragment f;
  add(f, metal, {0, 0, 0}, -1);
  for (size_t i = 0; i < poly.size(); i++)
    ligand(f, ligands[i], poly[i], ligands[i] == "CO" ? 1.80 : pLen, seed);
  Shape ideal = shape(f);
  Worst before = measure(f, ideal);
  string note;
  auto t0 = std::chrono::steady_clock::now();
  clean(f, note);
  double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  Worst w = measure(f, ideal);
  printf("%s, start %d, %d atoms, %.2f s\n", name, seed, (int)f.numAtoms(), sec);
  show("before", before);
  show("after", w);
  string n = name + string(" ") + std::to_string(seed);
  check(seed || before.contact < 0.5, n + ": the start really overlaps");
  if (fits) {
    check(w.mlMin > 0.85 && w.mlMax < 1.20, n + ": metal-ligand distances near the covalent radii");
    check(w.contact > 0.72 && !w.threaded, n + ": no atoms on top of each other");
    check(w.polyhedron < 15, n + ": the coordination polyhedron is kept");
    check(w.bond < roomy.bond + 0.03 && w.angle < roomy.angle + 5, n + ": the ligands keep their shape");
    check(note.empty(), n + ": not called overcrowded");
  } else {
    check(!w.threaded && w.mlMax < 1.4 && w.bond < 0.2 && w.angle < 25,
          n + ": the best structure is still a whole one");
    check(note.find("overcrowded") != string::npos, n + ": called overcrowded: " + note);
  }
  check(sec < 10, n + ": quick enough");
}

int main(int argc, char** argv)
{
  const string PPh3 = "PPh3", CO = "CO", PMe3 = "PMe3";
  {
    Fragment f;
    add(f, "Ni", {0, 0, 0}, -1);
    ligand(f, PPh3, tetrahedron[0], 2.25, 0);
    for (int i = 1; i < 4; i++) ligand(f, CO, tetrahedron[i], 1.80, 0);
    Shape ideal = shape(f);
    string note;
    clean(f, note);
    roomy = measure(f, ideal);
    show("Ni(CO)3(PPh3)", roomy);
    // 11.0 with the C-O typed sp, as in a structure read from a file; the
    // three CO lean a little towards each other, away from the phosphine.
    check(note.empty() && roomy.polyhedron < 12, "one PPh3 has room and Ni stays tetrahedral");
  }
  int seeds = argc > 1 ? atoi(argv[1]) : 4;
  for (int seed = 0; seed < seeds; seed++) {
    run("Fe(CO)3(PPh3)2", "Fe", bipyramid, {PPh3, PPh3, CO, CO, CO}, 2.25, true, seed);
    run("RhCl(PPh3)3", "Rh", square, {PPh3, PPh3, PPh3, "Cl"}, 2.30, true, seed);
    run("Pd(PPh3)4", "Pd", tetrahedron, vector<string>(4, PPh3), 2.40, true, seed);
    run("Mo(PMe3)6", "Mo", octahedron, vector<string>(6, PMe3), 2.45, true, seed);
    run("Fe(PPh3)6", "Fe", octahedron, vector<string>(6, PPh3), 2.30, false, seed);
  }
  printf("\n%d check(s) FAILED\n", failures);
  return failures ? 1 : 0;
}
