// Atom mapping and alignment (#419).  The oracles are known by construction
// or independent of the code: a random permutation, rotation and translation
// applied to real library structures; brute-force assignment for the
// Hungarian routine; the real HCN/HNC geometries of the IRC log.
//
//   atommap_test <source dir>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <map>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "tdat/AtomMap.H"
#include "xyzio.H"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; \
   printf("FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void fail(const std::string& what) { CHECK(false, "%s", what.c_str()); }

static std::mt19937 rng(20261021);

// Random proper rotation from a normalised random quaternion (own formula,
// not the library's).
static void randomRotation(double R[9])
{
   std::normal_distribution<double> g(0.0, 1.0);
   double q[4], n = 0;
   for (int i = 0; i < 4; i++) { q[i] = g(rng); n += q[i]*q[i]; }
   n = sqrt(n);
   for (int i = 0; i < 4; i++) q[i] /= n;
   const double a = q[0], b = q[1], c = q[2], d = q[3];
   const double M[9] = {
      1-2*(c*c+d*d), 2*(b*c-a*d),   2*(b*d+a*c),
      2*(b*c+a*d),   1-2*(b*b+d*d), 2*(c*d-a*b),
      2*(b*d-a*c),   2*(c*d+a*b),   1-2*(b*b+c*c) };
   for (int i = 0; i < 9; i++) R[i] = M[i];
}

// Moving copy of s: atom i of s becomes atom perm-position; out[k] = s[order[k]].
static Xyz scramble(const Xyz& s, const std::vector<int>& order, bool rotate)
{
   double R[9] = {1,0,0,0,1,0,0,0,1};
   double t[3] = {0,0,0};
   if (rotate) {
      randomRotation(R);
      std::uniform_real_distribution<double> u(-10, 10);
      for (int k = 0; k < 3; k++) t[k] = u(rng);
   }
   Xyz o;
   for (size_t k = 0; k < order.size(); k++) {
      const int i = order[k];
      o.el.push_back(s.el[i]);
      for (int a = 0; a < 3; a++)
         o.c.push_back(R[3*a]*s.c[3*i] + R[3*a+1]*s.c[3*i+1] +
                       R[3*a+2]*s.c[3*i+2] + t[a]);
   }
   return o;
}

static double dist(const std::vector<double>& a, int i, const std::vector<double>& b, int j)
{
   double s = 0;
   for (int k = 0; k < 3; k++) { const double d = a[3*i+k]-b[3*j+k]; s += d*d; }
   return sqrt(s);
}

static void testHungarian()
{
   for (int trial = 0; trial < 50; trial++) {
      const int n = 2 + trial % 6;
      std::uniform_real_distribution<double> u(0, 10);
      std::vector<double> c(n*n);
      for (size_t i = 0; i < c.size(); i++) c[i] = u(rng);
      const std::vector<int> sol = AtomMap::assign(c, n);
      double got = 0;
      for (int i = 0; i < n; i++) got += c[i*n+sol[i]];
      std::vector<int> p(n);
      for (int i = 0; i < n; i++) p[i] = i;
      double best = 1e300;
      do {
         double s = 0;
         for (int i = 0; i < n; i++) s += c[i*n+p[i]];
         best = std::min(best, s);
      } while (std::next_permutation(p.begin(), p.end()));
      CHECK(fabs(got - best) < 1e-9, "Hungarian n=%d: %g vs brute force %g", n, got, best);
   }
}

// Scrambled copies of real molecules: elements and aligned positions must
// agree with the reference atom the mapping names (index may differ inside a
// symmetric group).
static void testPermutations(const std::string& root)
{
   const char* files[] = {
      "Small_organic_molecules/Hydrocarbons/Propane.mvm",
      "Small_organic_molecules/Hydrocarbons/Isobutane.mvm",
      "Small_organic_molecules/Alcohols_ethers_carbonyls_and_acids/Ethanol.mvm",
      "Small_organic_molecules/Arenes/Toluene.mvm",
      "Small_organic_molecules/Alicycles/Cyclobutane.mvm",
      "Biomolecules/Amino_acids/Interior/Alanine.mvm",
      "Biomolecules/Amino_acids/Interior/Phenylalanine.mvm",
      "Inorganic/Ligands/Bipyridine.mvm" };
   for (size_t f = 0; f < sizeof(files)/sizeof(files[0]); f++) {
      Xyz s;
      if (!readMvm(root + "/data/client/StructureLibrary/" + files[f], s)) {
         failures++; printf("FAIL cannot read %s\n", files[f]); continue;
      }
      const int n = (int)s.el.size();
      for (int trial = 0; trial < 20; trial++) {
         std::vector<int> order(n);
         for (int i = 0; i < n; i++) order[i] = i;
         std::shuffle(order.begin(), order.end(), rng);
         const Xyz m = scramble(s, order, true);
         const AtomMapResult r = AtomMap::map(s.el, s.c, m.el, m.c);
         CHECK(r.ok, "%s: %s", files[f], r.error.c_str());
         if (!r.ok) continue;
         std::vector<double> moved = m.c;
         AtomMap::apply(r.alignment, moved);
         double worst = 0;
         bool elems = true, used[512] = {false};
         for (int i = 0; i < n; i++) {
            elems = elems && (m.el[i] == s.el[r.map[i]]);
            worst = std::max(worst, dist(moved, i, s.c, r.map[i]));
            used[r.map[i]] = true;
         }
         int count = 0;
         for (int i = 0; i < n; i++) count += used[i];
         CHECK(count == n, "%s: mapping is not a permutation", files[f]);
         CHECK(elems, "%s: element changed by the mapping", files[f]);
         CHECK(worst < 1e-3, "%s trial %d: worst displacement %g", files[f], trial, worst);
         CHECK(r.alignment.rmsdAfter < 1e-4, "%s: RMSD %g", files[f], r.alignment.rmsdAfter);
         CHECK(r.far.empty(), "%s: pairs flagged far", files[f]);
         // renumbered and aligned, the structure is the reference
         const std::vector<double> back = AtomMap::renumber(moved, r.map);
         double w2 = 0;
         for (int i = 0; i < n; i++) w2 = std::max(w2, dist(back, i, s.c, i));
         CHECK(w2 < 1e-3, "%s: renumbered structure differs by %g", files[f], w2);
      }
   }
}

// Same order, only rotated and a little noisy: the order is kept.
static void testIdentity(const std::string& root)
{
   Xyz s;
   readMvm(root + "/data/client/StructureLibrary/Small_organic_molecules/Hydrocarbons/Isobutane.mvm", s);
   const int n = (int)s.el.size();
   std::vector<int> order(n);
   for (int i = 0; i < n; i++) order[i] = i;
   Xyz m = scramble(s, order, true);
   std::normal_distribution<double> g(0, 0.03);
   for (size_t i = 0; i < m.c.size(); i++) m.c[i] += g(rng);
   const AtomMapResult r = AtomMap::map(s.el, s.c, m.el, m.c);
   CHECK(r.ok && r.identity && r.nChanged == 0, "isobutane: order not kept");
   CHECK(r.ok && r.alignment.rmsdAfter < 0.1, "isobutane: RMSD %g", r.alignment.rmsdAfter);
   CHECK(r.ok && r.alignment.rmsdBefore > 1.0, "isobutane: test rotation too small");
}

// Real geometries from the IRC log (the end points it reaches: C-H 1.12 A, N-H 1.15 A): the heavy atoms and H are all different
// elements, so the right answer is unique; bonds change (H moves from C to N).
static bool irc(const std::string& root, Xyz& hcn, Xyz& hnc)
{
   std::ifstream in(root + "/tests/parsers/fixtures/gaussian-16/hcn_irc.log");
   if (!in) return false;
   std::string line;
   double bestCH = 1e9, bestNH = 1e9;
   while (std::getline(in, line)) {
      if (line.find("Input orientation") == std::string::npos) continue;
      for (int i = 0; i < 4; i++) std::getline(in, line);
      Xyz s;
      while (std::getline(in, line) && line.find("-----") == std::string::npos) {
         int idx, z, t; double x, y, w;
         if (sscanf(line.c_str(), "%d %d %d %lf %lf %lf", &idx, &z, &t, &x, &y, &w) != 6) break;
         s.el.push_back(z == 6 ? "C" : z == 7 ? "N" : "H");
         s.c.push_back(x); s.c.push_back(y); s.c.push_back(w);
      }
      if (s.el.size() != 3 || s.el[0] != "C" || s.el[1] != "N") continue;
      const double ch = dist(s.c, 0, s.c, 2), nh = dist(s.c, 1, s.c, 2);
      if (ch < bestCH) { bestCH = ch; hcn = s; }
      if (nh < bestNH) { bestNH = nh; hnc = s; }
   }
   return bestCH < 1.2 && bestNH < 1.2;
}

static void testReaction(const std::string& root)
{
   // The H moves less than the default 1 A flag in these two cases.
   AtomMapOptions loose;
   loose.farThreshold = 0.6;
   Xyz hcn, hnc;
   if (!irc(root, hcn, hnc)) { failures++; printf("FAIL cannot read HCN/HNC from the IRC log\n"); return; }
   // product written in another order: H, N, C
   const int ord[3] = {2, 1, 0};
   std::vector<int> order(ord, ord+3);
   const Xyz prod = scramble(hnc, order, true);
   const AtomMapResult r = AtomMap::map(hcn.el, hcn.c, prod.el, prod.c, loose);
   CHECK(r.ok, "%s", r.error.c_str());
   if (r.ok) {
      // product atom 0 is H -> reactant atom 2 (H), 1 is N -> 1, 2 is C -> 0
      CHECK(r.map[0] == 2 && r.map[1] == 1 && r.map[2] == 0, "HCN/HNC mapping %d %d %d",
            r.map[0], r.map[1], r.map[2]);
      CHECK(r.nChanged == 2, "nChanged %d", r.nChanged);
   }
   // Textbook geometries (HCN r(CH)=1.065, r(CN)=1.153; HNC r(NH)=0.994,
   // r(NC)=1.169 A, both linear): here the H really changes place.
   Xyz a, b;
   a.el = hcn.el; a.c = {0,0,0, 1.153,0,0, -1.065,0,0};
   b.el = hcn.el; b.c = {0,0,0, 1.169,0,0, 2.163,0,0};
   const Xyz bs = scramble(b, order, true);
   const AtomMapResult t = AtomMap::map(a.el, a.c, bs.el, bs.c);
   CHECK(t.ok && t.map[0] == 2 && t.map[1] == 1 && t.map[2] == 0, "linear HCN/HNC mapping");
   // the H really moved: the fit stays poor and something is flagged far
   CHECK(t.ok && t.alignment.rmsdAfter > 0.5 && !t.far.empty(),
         "bond change not visible: RMSD %g, %d flagged", t.alignment.rmsdAfter,
         t.ok ? (int)t.far.size() : -1);
   // same order: stays identity although H moved
   const AtomMapResult same = AtomMap::map(hcn.el, hcn.c, hnc.el, hnc.c);
   CHECK(same.ok && same.identity, "HCN/HNC in the same order must stay identity");
   // The projects of calced_qst_test.py and calced_neb_test.py: product as
   // H, N, C, bent from the log and on one axis.  One match only: no warning.
   Xyz l, e;
   l.el = e.el = hcn.el;
   l.c = {0,0,0, 0,0,1.153, 0,0,-1.065};
   e.c = {0,0,0, 0,0,1.170, 0,0,2.180};
   const Xyz* ends[2][2] = {{&hcn, &hnc}, {&l, &e}};
   for (const auto& x : ends) {
      const Xyz back = scramble(*x[1], order, false);
      const AtomMapResult n = AtomMap::map(x[0]->el, x[0]->c, back.el, back.c);
      const AtomMapResult k = AtomMap::map(x[0]->el, x[0]->c, x[1]->el, x[1]->c);
      CHECK(n.map == order && n.warning.empty(), "HCN to HNC as H, N, C: %s", n.warning.c_str());
      CHECK(k.identity && k.warning.empty(), "HCN to HNC as C, N, H: %s", k.warning.c_str());
   }

   // Bond change with equivalent atoms: propane with one H of a CH2 pulled
   // half way to the neighbouring carbon, atoms shuffled.  Every atom but
   // that H must sit on its own counterpart.
   Xyz p;
   readMvm(root + "/data/client/StructureLibrary/Small_organic_molecules/Hydrocarbons/Propane.mvm", p);
   Xyz q = p;
   const int moved = 3, from = 1, to = 0;   // H3 sits on C1; C0 is the central carbon
   for (int k = 0; k < 3; k++) q.c[3*moved+k] += 0.5*(p.c[3*to+k] - p.c[3*moved+k]);
   (void)from;
   for (int trial = 0; trial < 20; trial++) {
      std::vector<int> o(p.el.size());
      for (size_t i = 0; i < o.size(); i++) o[i] = (int)i;
      std::shuffle(o.begin(), o.end(), rng);
      const Xyz m = scramble(q, o, true);
      const AtomMapResult pr = AtomMap::map(p.el, p.c, m.el, m.c, loose);
      CHECK(pr.ok, "%s", pr.error.c_str());
      if (!pr.ok) continue;
      int bad = 0, far = 0;
      for (size_t i = 0; i < o.size(); i++) {
         if (m.el[i] != p.el[pr.map[i]]) bad++;
         if (o[i] == moved) {
            far += (pr.displacement[i] > 0.8);
         } else if (pr.displacement[i] > 0.3) bad++;
      }
      CHECK(bad == 0 && far == 1, "propane H shift: %d atoms off, %d far", bad, far);
      CHECK(pr.far.size() == 1, "propane H shift: %d flagged", (int)pr.far.size());
   }
}

// Alignment rule (#419): with >= 3 heavy atoms the fit uses them alone, so a
// moved H cannot drag the skeleton; with fewer (HCN/HNC above) the fit is
// mass-weighted over all atoms and the H shows up as the misfit.
static void testHeavyAlignment(const std::string& root)
{
   Xyz p;
   readMvm(root + "/data/client/StructureLibrary/Small_organic_molecules/Hydrocarbons/Propane.mvm", p);
   Xyz q = p;
   int h = -1;
   for (size_t i = 0; i < p.el.size(); i++) if (p.el[i] == "H") { h = (int)i; break; }
   for (int k = 0; k < 3; k++) q.c[3*h+k] += 2.0;
   std::vector<int> order(p.el.size());
   for (size_t i = 0; i < order.size(); i++) order[i] = (int)i;
   const Xyz m = scramble(q, order, true);
   const AtomMapResult r = AtomMap::map(p.el, p.c, m.el, m.c);
   CHECK(r.ok && r.identity, "propane with one displaced H keeps its order");
   if (!r.ok) return;
   double heavyMax = 0;
   for (size_t i = 0; i < p.el.size(); i++)
      if (p.el[i] != "H") heavyMax = std::max(heavyMax, r.displacement[i]);
   CHECK(heavyMax < 1e-3, "heavy atoms must superpose exactly, worst %g", heavyMax);
   CHECK(r.far.size() == 1 && r.far[0] == h, "only the displaced H is flagged (%d)", (int)r.far.size());
}

static void testErrors(const std::string& root)
{
   Xyz p, e;
   readMvm(root + "/data/client/StructureLibrary/Small_organic_molecules/Hydrocarbons/Propane.mvm", p);
   readMvm(root + "/data/client/StructureLibrary/Small_organic_molecules/Alcohols_ethers_carbonyls_and_acids/Ethanol.mvm", e);
   AtomMapResult r = AtomMap::map(p.el, p.c, e.el, e.c);
   CHECK(!r.ok && !r.error.empty(), "count mismatch must be an error");
   printf("count mismatch: %s\n", r.error.c_str());
   Xyz q = p;
   q.el[0] = "N";
   r = AtomMap::map(p.el, p.c, q.el, q.c);
   CHECK(!r.ok && r.error.find("different elements") != std::string::npos, "element mismatch must be an error");
   printf("element mismatch: %s\n", r.error.c_str());
   Xyz empty;
   r = AtomMap::map(empty.el, empty.c, empty.el, empty.c);
   CHECK(r.ok && r.map.empty(), "empty structures");
}

// One atom hops 1.5 A in a 10 A cell: every other atom keeps its site.
static void testCrystal()
{
   const double cell[9] = {10,0,0, 0,10,0, 0,0,10};
   std::vector<std::string> el;
   std::vector<double> ref;
   for (int i = 0; i < 8; i++) {
      el.push_back("O");
      ref.push_back(1 + 5*(i & 1));
      ref.push_back(1 + 5*((i >> 1) & 1));
      ref.push_back(1 + 5*((i >> 2) & 1));
   }
   el.push_back("Li");
   ref.push_back(9.2); ref.push_back(3.5); ref.push_back(1.0);
   std::vector<double> want(ref), mov;
   want[24] += 1.5;
   mov = want;
   mov[24] -= 10.0;            // stored inside the cell
   mov[0] += 10.0; want[0] = ref[0];

   const AtomMapResult fit = AtomMap::map(el, ref, el, want);
   std::vector<double> corner(9, 0.0);
   for (int k = 0; k < 3; k++) corner[3*k+k] = 10.0;
   corner.insert(corner.end(), 3, 10.0);
   const std::vector<double> before(corner);
   AtomMap::apply(fit.alignment, corner);
   double far = 0;
   for (size_t i = 0; i < corner.size(); i += 3) {
      double s = 0;
      for (int k = 0; k < 3; k++) s += pow(corner[i+k] - before[i+k], 2);
      far = std::max(far, sqrt(s));
   }
   const double* R = fit.alignment.R;
   const double angle = acos(std::min(1.0, (R[0]+R[4]+R[8]-1)/2))*180/M_PI;
   printf("crystal: a rigid fit turns the cell by %.2f degrees, a corner by %.2f A\n",
          angle, far);

   AtomMapResult r = AtomMap::mapPeriodic(el, ref, el, mov, cell);
   CHECK(r.ok && r.identity && r.crossed.size() == 2 && r.far.size() == 1,
         "crystal: order kept, two images, one hop (%s)", r.error.c_str());
   double worst = 0;
   for (size_t i = 0; i < want.size(); i++) worst = std::max(worst, fabs(mov[i] - want[i]));
   CHECK(worst < 1e-9, "crystal: only the hop is left, off by %g A", worst);
   CHECK(fabs(r.shift[0]) < 1e-9, "crystal: no common shift");

   // Another order within the element, and in a skew cell.
   std::vector<double> mixed(want);
   for (int k = 0; k < 3; k++) std::swap(mixed[3+k], mixed[15+k]);
   r = AtomMap::mapPeriodic(el, ref, el, mixed, cell);
   CHECK(r.ok && r.nChanged == 2 && r.map[1] == 5 && r.map[5] == 1, "crystal: renumbered");

   const double skew[9] = {4,0,0, 3.6,2,0, 0,0,9};
   const std::vector<std::string> one(1, "Li");
   const std::vector<double> origin(3, 0.0);
   std::vector<double> p = {4.1, 1.0, 0.0};
   r = AtomMap::mapPeriodic(one, origin, one, p, skew);
   CHECK(r.ok && fabs(p[0]-0.1) < 1e-9 && fabs(p[1]-1.0) < 1e-9, "skew cell: %g %g", p[0], p[1]);

   // A chain of short moves must not replace the hop of one atom.
   const std::vector<std::string> li(2, "Li");
   const std::vector<double> row = {0,0,0, 3,0,0};
   std::vector<double> hop = {6,0,0, 3,0,0};
   const double wide[9] = {20,0,0, 0,20,0, 0,0,20};
   r = AtomMap::mapPeriodic(li, row, li, hop, wide);
   CHECK(r.identity, "the hop of one atom keeps the given order");

   std::vector<double> moved(ref);
   for (size_t i = 0; i < moved.size(); i += 3) moved[i] += 0.8;
   r = AtomMap::mapPeriodic(el, ref, el, moved, cell);
   CHECK(r.ok && fabs(r.shift[0]-0.8) < 1e-9 && fabs(moved[0]-ref[0]-0.8) < 1e-9,
         "a common shift is reported and kept");
   const double flat[9] = {10,0,0, 0,10,0, 10,10,0};
   CHECK(!AtomMap::mapPeriodic(el, ref, el, moved, flat).ok, "a flat cell is refused");
}

// Real reactions, both ends with the same numbering in the file (#1541).  The
// product shuffled at random must come back to it; only the hydrogens of one
// sp3 carbon may turn (never two of them exchanged on a centre that stays).
struct Groups {
   std::vector<int> of, nb;         // atom an H sits on; number of neighbours
   explicit Groups(const Xyz& s) : of(s.el.size(), -1), nb(s.el.size(), 0)
   {
      const int n = (int)s.el.size();
      for (int i = 0; i < n; i++)
         for (int j = 0; j < n; j++) {
            const bool h = s.el[i] == "H" || s.el[j] == "H";
            if (i == j || dist(s.c, i, s.c, j) > (h ? 1.25 : 1.9)) continue;
            nb[i]++;
            if (s.el[i] == "H") of[i] = j;
         }
   }
   bool same(int i, int j) const { return of[i] >= 0 && of[i] == of[j] && nb[of[i]] == 4; }
};

static void equalPlaces(const char* name, const Xyz& r, const Xyz& p, int bonds);

static bool backInPlace(const Xyz& ref, const Xyz& prod, const std::vector<int>& order,
                        const AtomMapResult& r, std::string& what)
{
   const int n = (int)order.size();
   std::vector<int> to(n);          // file number of the product -> reactant
   for (int i = 0; i < n; i++) to[order[i]] = r.map[i];
   const Groups gr(ref), gp(prod);
   std::map<int,int> moved;
   for (int i = 0; i < n; i++) {
      if (to[i] == i) continue;
      if (!gr.same(i, to[i]) && !gp.same(i, to[i])) {
         what = ref.el[i] + std::to_string(i+1) + " taken for " + std::to_string(to[i]+1);
         return false;
      }
      if (gr.same(i, to[i]) && gp.same(i, to[i])) moved[gr.of[i]]++;
   }
   for (const std::pair<const int,int>& m : moved) {
      bool leaving = false;
      for (const std::pair<int,int>& b : r.broken) leaving |= b.first == m.first || b.second == m.first;
      for (const std::pair<int,int>& b : r.formed) leaving |= b.first == m.first || b.second == m.first;
      if (m.second == 2 && !leaving) { what = "two H exchanged"; return false; }
   }
   return true;
}

static void testReactions(const std::string& root)
{
   struct { const char* r; const char* p; int broken, formed; } set[] = {
      {"diels-alder-r", "diels-alder-p", 0, 2}, {"diels-alder-p", "diels-alder-r", 2, 0},
      {"sn2-r", "sn2-p", 1, 1}, {"sn2-p", "sn2-r", 1, 1}, {"e2-r", "e2-p", 2, 1},
      {"keto-enol-r", "keto-enol-p", 1, 1}, {"keto-enol-p", "keto-enol-r", 1, 1},
      {"h-shift-r", "h-shift-p", 1, 1}, {"h-shift-p", "h-shift-r", 1, 1},
      {"aspirin-a", "aspirin-b", 0, 0}, {"aspirin-a", "aspirin-c", 0, 0},
      {"aspirin-b", "aspirin-c", 0, 0}};
   const std::string dir = root + "/tests/atommap/reactions/";
   for (const auto& t : set) {
      Xyz a, b;
      if (!readXyz(dir + t.r + ".xyz", a) || !readXyz(dir + t.p + ".xyz", b)) {
         fail(std::string("cannot read ") + t.r);
         continue;
      }
      const std::string name = std::string(t.r) + " -> " + t.p;
      const AtomMapResult id = AtomMap::map(a.el, a.c, b.el, b.c);
      if (!id.ok || !id.identity) fail(name + ": the given order was changed");
      if (!id.warning.empty()) fail(name + ": " + id.warning);
      std::vector<int> order(a.el.size());
      for (size_t i = 0; i < order.size(); i++) order[i] = (int)i;
      int wrong = 0;
      std::string first;
      for (int trial = 0; trial < 50; trial++) {
         std::shuffle(order.begin(), order.end(), rng);
         const Xyz m = scramble(b, order, true);
         const AtomMapResult r = AtomMap::map(a.el, a.c, m.el, m.c);
         std::string what;
         bool good = r.ok && backInPlace(a, b, order, r, what);
         if ((int)r.broken.size() != t.broken || (int)r.formed.size() != t.formed) {
            good = false;
            what += " number of changed bonds";
         }
         if (!good && !wrong++) first = what;
      }
      if (wrong) fail(name + ": " + std::to_string(wrong) + " of 50 wrong, " + first);
   }

   // Equal places: another order changes no bond, but then nothing reacts.
   Xyz a, b;
   if (readXyz(dir + "h-shift-degenerate-r.xyz", a) && readXyz(dir + "h-shift-degenerate-p.xyz", b)) {
      const AtomMapResult r = AtomMap::map(a.el, a.c, b.el, b.c);
      if (!r.identity) fail("the shift between equal places was renumbered");
      if (r.warning.find("broken C5-H6, formed C1-H6") == std::string::npos)
         fail("the shift between equal places is not named: " + r.warning);
   }
   else fail("cannot read the 1,5-hydrogen shift");
   equalPlaces("1,5-hydrogen shift", a, b, 2);

   // Two hydrogens on the wrong carbons in the given order are put right.
   if (readXyz(dir + "diels-alder-r.xyz", a) && readXyz(dir + "diels-alder-p.xyz", b)) {
      std::vector<int> order(a.el.size());
      for (size_t i = 0; i < order.size(); i++) order[i] = (int)i;
      std::swap(order[6], order[15]);
      std::string what;
      const Xyz m = scramble(b, order, false);
      const AtomMapResult r = AtomMap::map(a.el, a.c, m.el, m.c);
      if (!backInPlace(a, b, order, r, what)) fail("exchanged hydrogens stay: " + what);
   }
}

// 260 atoms in a chain of rings: right, and within the limit of work.
static void testLarge(const std::string& root)
{
   Xyz a, b;
   const std::string dir = root + "/tests/atommap/reactions/";
   if (!readXyz(dir + "diels-alder-r.xyz", a) || !readXyz(dir + "diels-alder-p.xyz", b)) {
      fail("cannot read the Diels-Alder pair");
      return;
   }
   Xyz s, u, big[2];
   if (!readXyz(dir + "aspirin-a.xyz", s) || !readXyz(dir + "aspirin-c.xyz", u)) {
      fail("cannot read aspirin");
      return;
   }
   for (int k = 0; k < 2; k++) {
      big[k] = k ? b : a;
      const Xyz& more = k ? u : s;
      for (int c = 1; c <= 12; c++)
         for (size_t i = 0; i < more.el.size(); i++) {
            big[k].el.push_back(more.el[i]);
            big[k].c.push_back(more.c[3*i] + 14.0*(c % 4));
            big[k].c.push_back(more.c[3*i+1] + 14.0*(c / 4));
            big[k].c.push_back(more.c[3*i+2]);
         }
   }
   std::vector<int> order(big[0].el.size());
   for (size_t i = 0; i < order.size(); i++) order[i] = (int)i;
   std::shuffle(order.begin(), order.end(), rng);
   const Xyz m = scramble(big[1], order, true);
   const std::clock_t t0 = std::clock();
   const AtomMapResult r = AtomMap::map(big[0].el, big[0].c, m.el, m.c);
   const double sec = double(std::clock() - t0)/CLOCKS_PER_SEC;
   printf("%d atoms: %.1f s, %d broken, %d formed\n", (int)order.size(), sec,
          (int)r.broken.size(), (int)r.formed.size());
   if (r.broken.size() != 0 || r.formed.size() != 2) fail("large case: wrong bonds");
   std::string what;
   if (!backInPlace(big[0], big[1], order, r, what)) fail("large case: " + what);
   if (sec > 60) fail("large case: too slow");
}

static void add(Xyz& s, const char* el, double x, double y, double z)
{
   s.el.push_back(el);
   s.c.push_back(x); s.c.push_back(y); s.c.push_back(z);
}

static void append(Xyz& s, const Xyz& t, double x, double y, double z)
{
   for (size_t i = 0; i < t.el.size(); i++)
      add(s, t.el[i].c_str(), t.c[3*i] + x, t.c[3*i+1] + y, t.c[3*i+2] + z);
}

static std::vector<int> shuffled(size_t n)
{
   std::vector<int> o(n);
   for (size_t i = 0; i < n; i++) o[i] = (int)i;
   std::shuffle(o.begin(), o.end(), rng);
   return o;
}

static void exchange(Xyz& s, int i, int j)
{
   for (int k = 0; k < 3; k++) std::swap(s.c[3*i+k], s.c[3*j+k]);
}

// C6H5-X in the plane, X on the x axis: C1..C6, X, H on C2..C6.
static Xyz ring(const char* x, double d)
{
   Xyz s;
   for (int i = 0; i < 6; i++) add(s, "C", 1.39*cos(i*M_PI/3), 1.39*sin(i*M_PI/3), 0);
   add(s, x, 1.39 + d, 0, 0);
   for (int i = 1; i < 6; i++) add(s, "H", 2.47*cos(i*M_PI/3), 2.47*sin(i*M_PI/3), 0);
   return s;
}

static bool says(const AtomMapResult& r, const char* what)
{
   return r.warning.find(what) != std::string::npos;
}

static size_t changes(const AtomMapResult& r) { return r.broken.size() + r.formed.size(); }

// H, D and T are never taken for each other, wherever they sit.
// Only the search is tested: no exchanged pair is taken for a reaction.
static AtomMapOptions copyOfOneEnd()
{
   AtomMapOptions o;
   o.reaction = false;
   return o;
}

static void testIsotopes()
{
   Xyz a;
   add(a, "C", 0, 0, 0.76); add(a, "C", 0, 0, -0.76);
   for (int i = 0; i < 6; i++)
      add(a, i < 3 ? "H" : "D", 1.02*cos(i*M_PI/3), 1.02*sin(i*M_PI/3), i % 2 ? 1.15 : -1.15);
   for (int kind = 0; kind < 2; kind++) {
      Xyz b = a;               // H2DC-CHD2 as built, CH3-CD3 the second time
      if (kind) for (int i = 0; i < 6; i++) b.el[2+i] = i % 2 ? "H" : "D";
      for (int trial = 0; trial < 20; trial++) {
         const std::vector<int> o = shuffled(8);
         const Xyz m = scramble(b, o, true);
         const AtomMapResult same = AtomMap::map(b.el, b.c, m.el, m.c, copyOfOneEnd());
         const AtomMapResult other = AtomMap::map(a.el, a.c, m.el, m.c, copyOfOneEnd());
         bool good = same.ok && other.ok;
         for (int i = 0; good && i < 8; i++)
            good = m.el[i] == b.el[same.map[i]] && m.el[i] == a.el[other.map[i]];
         CHECK(good, "an isotope was taken for another one");
         CHECK(changes(same) == 0, "ethane with deuterium: %d bonds", (int)changes(same));
         CHECK(changes(other) == (kind ? 4u : 0u), "H/D exchange: %d bonds", (int)changes(other));
      }
   }
}

// More equal matches than are tried: the answer says that it is not certain.
static void testCutShort()
{
   Xyz rings, water, one = ring("F", 1.35), w;
   add(w, "O", 0, 0, 0); add(w, "H", 0.76, 0.59, 0); add(w, "H", -0.76, 0.59, 0);
   for (int i = 0; i < 12; i++) append(rings, one, 9.0*(i % 4), 9.0*(i / 4), 0.7*i);
   for (int i = 0; i < 7; i++) append(water, w, 4.0*(i % 3), 4.0*(i / 3), 0.7*i);
   const Xyz* set[2] = {&rings, &water};
   for (const Xyz* s : set) {
      const Xyz m = scramble(*s, shuffled(s->el.size()), true);
      const AtomMapResult r = AtomMap::map(s->el, s->c, m.el, m.c);
      CHECK(r.ok && changes(r) == 0, "equal molecules: %d bonds", (int)changes(r));
      CHECK(says(r, "not certain"), "equal molecules: %s", r.warning.c_str());
      CHECK(AtomMap::map(s->el, s->c, s->el, s->c).warning.empty(), "unchanged, yet a warning");
   }
   // Many loose hydrogens: the time limit holds here as well.
   for (int i = 0; i < 400; i++) add(water, "H", 3.0*(i % 20), 3.0*(i / 20), 12 + 0.01*i);
   const Xyz m = scramble(water, shuffled(water.el.size()), true);
   const std::clock_t t0 = std::clock();
   const AtomMapResult r = AtomMap::map(water.el, water.c, m.el, m.c);
   const double sec = double(std::clock() - t0)/CLOCKS_PER_SEC;
   printf("400 loose hydrogens: %.1f s\n", sec);
   CHECK(r.ok && sec < 60 && says(r, "not certain"), "loose hydrogens: %g s, %s", sec,
         r.warning.c_str());
}

// The given order is kept and says so; shuffled atoms are renumbered, which
// leaves no reaction, and the user is told how to keep one.
static void equalPlaces(const char* name, const Xyz& r, const Xyz& p, int bonds)
{
   const AtomMapResult k = AtomMap::map(r.el, r.c, p.el, p.c);
   CHECK(k.ok && k.identity && (int)changes(k) == bonds && says(k, "numbering was kept") &&
         says(k, "the same molecule"), "%s: %d changes, %s", name, (int)changes(k),
         k.warning.c_str());
   for (int t = 0; t < 10; t++) {
      std::vector<int> o = shuffled(p.el.size());
      const Xyz m = scramble(p, o, true);
      if (m.el == r.el) continue;
      const AtomMapResult s = AtomMap::map(r.el, r.c, m.el, m.c);
      CHECK(s.ok && changes(s) == 0 && says(s, "between equal places needs your own") &&
            says(s, "Keep my numbering"), "%s, shuffled: %d changes, %s", name,
            (int)changes(s), s.warning.c_str());
   }
}

// The order of the file stays when no other one changes fewer bonds.
static void testOwnOrder()
{
   // Styrene: the ring turned by half a turn, then the two H of =CH2.
   Xyz a = ring("C", 1.47);
   add(a, "H", 3.4, -0.94, 0); add(a, "C", 3.53, 1.16, 0);
   add(a, "H", 2.98, 2.1, 0); add(a, "H", 4.61, 1.18, 0);
   Xyz turned = a, twisted = a;
   exchange(turned, 1, 5); exchange(turned, 2, 4); exchange(turned, 7, 11); exchange(turned, 8, 10);
   exchange(twisted, 14, 15);
   const AtomMapResult t = AtomMap::map(a.el, a.c, turned.el, turned.c);
   CHECK(t.identity && says(t, "much less") && says(t, "C2, C3, C5, C6"), "turned ring: %s",
         t.warning.c_str());
   const AtomMapResult h = AtomMap::map(a.el, a.c, twisted.el, twisted.c);
   CHECK(h.identity && says(h, "H15, H16."), "turned =CH2: %s", h.warning.c_str());

   // Reactions between equal places: another order changes no bond.
   Xyz r, p;
   for (int s = 1; s >= -1; s -= 2) {
      add(r, "C", 1.9*s, 0.1*s, 0); add(r, "H", 3.0*s, 0.12*s, 0);
      add(r, "O", 1.25*s, 1.13*s, 0); add(r, "O", 1.32*s, -1.08*s, 0);
      add(r, "H", 0.33*s, -1.1*s, 0);
      add(p, "C", 1.9*s, -0.1*s, 0); add(p, "H", 3.0*s, -0.12*s, 0);
      add(p, "O", 1.32*s, 1.08*s, 0); add(p, "O", 1.25*s, -1.13*s, 0);
      add(p, "H", -0.33*s, -1.1*s, 0);
   }
   equalPlaces("formic acid dimer", r, p, 4);

   Xyz cope[2];
   for (int k = 0; k < 2; k++)
      for (int s = 0; s < 2; s++)
         for (int i = -1; i <= 1; i++) {
            const double z = s*(2.05 + (k ? 0.45 : -0.45)*i), x = 1.22*i;
            add(cope[k], "C", x, i ? 0 : 0.7, z);
            add(cope[k], "H", x, i ? -1.08 : 1.78, z);
            if (i) add(cope[k], "H", x + 0.94*i, 0.54, z);
         }
   equalPlaces("Cope rearrangement", cope[0], cope[1], 2);

   Xyz sn[2];
   for (int k = 0; k < 2; k++) {
      const double s = k ? -1 : 1;
      add(sn[k], "F", k ? -1.40 : -2.6, 0, 0);
      add(sn[k], "C", 0, 0, 0);
      for (int h = 0; h < 3; h++)
         add(sn[k], "H", -0.36*s, 1.03*cos(2.0944*h), 1.03*sin(2.0944*h));
      add(sn[k], "F", k ? 2.6 : 1.40, 0, 0);
   }
   equalPlaces("F- + CH3F", sn[0], sn[1], 2);

   // The other copy of one end is no reaction: it is put right.
   const AtomMapResult c = AtomMap::map(sn[0].el, sn[0].c, sn[1].el, sn[1].c, copyOfOneEnd());
   CHECK(!c.identity && changes(c) == 0, "copy of one end: %d changes", (int)changes(c));
}

// The box: the order stays whatever it changes, and only elements are compared.
static void testKeepOrder(const std::string& root)
{
   AtomMapOptions keep;
   keep.keepOrder = true;
   Xyz a, b;
   const std::string dir = root + "/tests/atommap/reactions/";
   if (!readXyz(dir + "diels-alder-r.xyz", a) || !readXyz(dir + "diels-alder-p.xyz", b)) {
      fail("cannot read the Diels-Alder reaction");
      return;
   }
   int c = -1, h = -1;
   for (size_t i = 0; i < b.el.size(); i++) {
      if (b.el[i] == "C" && c < 0) c = (int)i;
      if (b.el[i] == "H") h = (int)i;
   }
   std::vector<int> far;
   for (size_t i = 0; i < b.el.size(); i++) if (b.el[i] == "H") far.push_back((int)i);
   exchange(b, far.front(), far.back());
   const AtomMapResult r = AtomMap::map(a.el, a.c, b.el, b.c, keep);
   CHECK(r.ok && r.identity && r.warning.empty() && r.nChanged == 0,
         "kept order: %s%s", r.error.c_str(), r.warning.c_str());
   CHECK(r.alignment.rmsdAfter <= r.alignment.rmsdBefore + 1e-9, "kept order is still aligned");

   exchange(b, c, h);
   std::swap(b.el[c], b.el[h]);
   const AtomMapResult e = AtomMap::map(a.el, a.c, b.el, b.c, keep);
   const std::string first = "Atom " + std::to_string(std::min(c, h) + 1) + " is ";
   CHECK(!e.ok && e.error.compare(0, first.size(), first) == 0, "first atom that differs: %s",
         e.error.c_str());

   // In a crystal: two atoms exchanged, which the matching would undo.
   const double cell[9] = {10,0,0, 0,10,0, 0,0,10};
   const std::vector<std::string> el{"Na", "Na", "Cl"};
   const std::vector<double> ref{0,0,0, 4,0,0, 0,4,0};
   std::vector<double> m1{4,0,0, 0,0,0, 0,4,0}, m2(m1);
   CHECK(!AtomMap::mapPeriodic(el, ref, el, m1, cell).identity, "crystal: exchange undone");
   CHECK(AtomMap::mapPeriodic(el, ref, el, m2, cell, keep).identity, "crystal: order kept");
   CHECK(!AtomMap::mapPeriodic(el, ref, {"Na", "Cl", "Na"}, m2, cell, keep).ok,
         "crystal: elements in another order");
}

// The reacting molecule among twelve that stay: 3-fluoro-1,5-hexadiene (Cope)
// and the 1,5-hydrogen shift, where the counts of bonds do not change.
static void testSpectators(const std::string& root)
{
   const std::string dir = root + "/tests/atommap/reactions/";
   Xyz cope[2], shift[2], stay;
   for (int k = 0; k < 2; k++)
      for (int s = 0; s < 2; s++)
         for (int i = -1; i <= 1; i++) {
            const double z = s*(2.05 + (k ? 0.45 : -0.45)*i), x = 1.22*i;
            add(cope[k], "C", x, i ? 0 : 0.7, z);
            if (!i) { add(cope[k], "H", x, 1.78, z); continue; }
            add(cope[k], "H", x, -1.08, z);
            if (i > 0 && !s) add(cope[k], "F", x + 1.17, 0.67, z);
            else add(cope[k], "H", x + 0.94*i, 0.54, z);
         }
   if (!readXyz(dir + "h-shift-r.xyz", shift[0]) || !readXyz(dir + "h-shift-p.xyz", shift[1]) ||
       !readXyz(dir + "aspirin-a.xyz", stay)) { fail("cannot read the spectator case"); return; }
   for (int t = 0; t < 2; t++) {
      Xyz* s = t ? shift : cope;
      const size_t own = s[0].el.size();
      for (int k = 0; k < 2; k++)
         for (int c = 1; c <= 12; c++) append(s[k], stay, 14.0*(c % 4), 14.0*(c / 4), 0);
      const std::vector<int> o = shuffled(s[0].el.size());
      const Xyz m = scramble(s[1], o, true);
      const std::clock_t t0 = std::clock();
      const AtomMapResult r = AtomMap::map(s[0].el, s[0].c, m.el, m.c);
      const double sec = double(std::clock() - t0)/CLOCKS_PER_SEC;
      int wrong = 0;
      for (size_t i = 0; i < o.size(); i++)
         if (m.el[i] != "H") wrong += r.map[i] != o[i];
      printf("%d atoms, %d react: %.1f s\n", (int)o.size(), (int)own, sec);
      CHECK(r.broken.size() == 1 && r.formed.size() == 1 && !wrong && sec < 60,
            "%s among twelve: %d broken, %d formed, %d heavy atoms wrong, %g s",
            t ? "hydrogen shift" : "Cope", (int)r.broken.size(), (int)r.formed.size(), wrong, sec);
   }
}

// H2 stays whole, and one that is used up leaves the others whole.
static void testHydrogenMolecules()
{
   std::uniform_real_distribution<double> u(-0.6, 0.6);
   for (int trial = 0; trial < 100; trial++) {
      Xyz s[2];
      for (int k = 0; k < 2; k++)
         for (int i = 0; i < 3; i++) {
            const double an = 5*u(rng), x = u(rng), y = 2.0*i + u(rng)/2;
            for (int e = -1; e <= 1; e += 2)
               add(s[k], i == 2 && e > 0 ? "D" : "H", x + e*0.37*cos(an), y, 2*e*0.185*sin(an));
         }
      const Xyz m = scramble(s[1], shuffled(6), true);
      const AtomMapResult r = AtomMap::map(s[0].el, s[0].c, m.el, m.c, copyOfOneEnd());
      CHECK(r.ok && changes(r) == 0, "H2: %d bonds changed", (int)changes(r));
   }
   // Two of them turned beside a molecule: single atoms would fit nearer.
   Xyz a = ring("F", 1.35), b = a;
   for (int i = 0; i < 4; i++) {
      const double x = i % 2 ? 0.37 : -0.37, y = i / 2 ? 0.7 : -0.7;
      add(a, "H", x, y, 4);
      add(b, "H", y, x, 4);
   }
   const Xyz m = scramble(b, shuffled(b.el.size()), true);
   const AtomMapResult r = AtomMap::map(a.el, a.c, m.el, m.c);
   CHECK(r.ok && changes(r) == 0, "turned H2: %d bonds changed", (int)changes(r));
}

// R-CH2-Cl -> R-CH2 + Cl with the chlorine drawn on the other side: the two
// hydrogens are not exchanged.
static void testLeavingGroup()
{
   Xyz a;
   add(a, "C", 0, 0, 0); add(a, "H", -0.5, 0.9, -0.3); add(a, "H", -0.5, -0.9, -0.3);
   add(a, "C", 1.45, 0, -0.3); add(a, "O", 2.1, 1.05, -0.3);
   add(a, "C", 2.2, -1.3, -0.3); add(a, "Br", 4.1, -1.1, -0.3); add(a, "S", 1.6, -2.95, -0.3);
   add(a, "H", 2.5, -3.95, -0.3);
   Xyz b = a;
   add(a, "Cl", -0.3, 0, 1.75); add(b, "Cl", -0.3, 0, -3.3);
   b.c[2] = -0.3;
   for (int trial = 0; trial < 20; trial++) {
      const std::vector<int> o = shuffled(a.el.size());
      const Xyz m = scramble(b, o, true);
      const AtomMapResult r = AtomMap::map(a.el, a.c, m.el, m.c);
      CHECK(r.ok && r.map == o, "leaving group: %s", r.warning.c_str());
   }
}

int main(int argc, char** argv)
{
   const std::string root = argc > 1 ? argv[1] : ".";
   testHungarian();
   testPermutations(root);
   testIdentity(root);
   testReaction(root);
   testHeavyAlignment(root);
   testErrors(root);
   testCrystal();
   testReactions(root);
   testLarge(root);
   testIsotopes();
   testCutShort();
   testOwnOrder();
   testKeepOrder(root);
   testSpectators(root);
   testHydrogenMolecules();
   testLeavingGroup();
   printf(failures ? "%d FAILURES\n" : "all atommap tests passed\n", failures);
   return failures ? 1 : 0;
}
