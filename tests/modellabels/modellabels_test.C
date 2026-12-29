// Construction labels of the model MO diagram (#458).  The oracles are the
// textbook orders of the N2/O2/CO valence levels and the symmetry facts that
// make water's b1 and BF3's a2' and e'' non-bonding.
//
//   modellabels_test <source dir>     (reads data/client/config/EHTParameters)
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "tdat/FragmentOrbitals.H"
#include "tdat/ModelDiagram.H"
#include "tdat/MoAxis.H"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; \
   printf("FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef std::vector<ModelDiagram::ConstructLabel> Labels;

static Labels run(const std::vector<std::string>& sym, std::vector<double> xyz,
                  const std::vector<int>& left, const std::vector<int>& right, bool rotate)
{
   if (rotate)   // an arbitrary proper rotation: the labels must not depend on the frame
      for (size_t i = 0; i < xyz.size(); i += 3) {
         const double x = xyz[i], y = xyz[i+1], z = xyz[i+2];
         xyz[i]   = 0.36*x + 0.48*y - 0.8*z;
         xyz[i+1] = -0.8*x + 0.60*y;
         xyz[i+2] = 0.48*x + 0.64*y + 0.6*z;
      }
   ModelDiagram::Input in;
   in.symbols = sym; in.coordsAng = xyz; in.leftAtoms = left; in.rightAtoms = right;
   Labels out;
   std::string why;
   if (!ModelDiagram::constructLabels(in, out, why)) { printf("constructLabels: %s\n", why.c_str()); failures++; }
   return out;
}

static std::string join(const Labels& l, size_t from, size_t n, bool full)
{
   std::string s;
   for (size_t i = from; i < from + n && i < l.size(); i++) s += (i > from ? " " : "") + (full ? l[i].full : l[i].plain);
   return s;
}

//  A bonding level and its antibonding partner are of one sigma/pi type: each
//  type has at least as many bonding as antibonding levels, and none is
//  antibonding alone.
static void partners(const Labels& l, const char* name)
{
   int bond[2] = {0, 0}, anti[2] = {0, 0};
   for (size_t i = 0; i < l.size(); i++) {
      if (l[i].nonbonding || l[i].plain.empty()) continue;
      const int t = l[i].plain.compare(0, 2, "\xCF\x83") == 0 ? 0 : 1;
      (l[i].antibonding ? anti : bond)[t]++;
   }
   for (int t = 0; t < 2; t++)
      CHECK(anti[t] <= bond[t], "%s: %d antibonding vs %d bonding of type %d", name, anti[t], bond[t], t);
}

//  The model levels with their labels and dE/dR (eV/A), one line each.
static std::vector<double> slopeTable(const char* name, const std::vector<std::string>& sym, const std::vector<double>& xyz,
                                      const std::vector<int>& left, const std::vector<int>& right)
{
   ModelDiagram::Input in;
   in.symbols = sym; in.coordsAng = xyz; in.leftAtoms = left; in.rightAtoms = right;
   Labels lab;
   std::vector<ModelDiagram::BondSlope> sl;
   std::string why;
   std::vector<double> out;
   if (!ModelDiagram::constructLabels(in, lab, why) || !ModelDiagram::bondSlopes(in, sl, why)) {
      printf("%s: %s\n", name, why.c_str()); failures++; return out;
   }
   CHECK(lab.size() == sl.size(), "%s: %zu labels, %zu slopes", name, lab.size(), sl.size());
   for (size_t i = 0; i < sl.size() && i < lab.size(); i++) {
      printf("SLOPE %-8s %-22s E %7.2f eV  deg %zu  dE/dR %+7.2f eV/A%s\n", name, lab[i].full.c_str(), lab[i].energy*27.2114,
             sl[i].orbitals.size(), sl[i].slope, sl[i].ok ? "" : "  (unmatched)");
      out.push_back(sl[i].ok ? sl[i].slope : 0.0);
   }
   return out;
}

static std::vector<double> vec(const double* p, size_t n) { return std::vector<double>(p, p + n); }

// Textbook bond orders of homonuclear diatomics; none for unequal atoms.
static void bondOrders()
{
   struct Case { const char* symbol; double length; int charge; double order; };
   const Case cases[] = {{"H", 0.74, 0, 1}, {"H", 1.06, 1, 0.5}, {"He", 1.08, 1, 0.5}, {"He", 3.0, 0, 0},
                         {"C", 1.24, 0, 2}, {"N", 1.10, 0, 3}, {"N", 1.12, 1, 2.5}, {"O", 1.21, 0, 2},
                         {"O", 1.12, 1, 2.5}, {"O", 1.33, -1, 1.5}, {"F", 1.42, 0, 1}, {"Ne", 2.0, 0, 0}, {"Cl", 1.99, 0, 1}};
   for (const Case& c : cases) {
      ModelDiagram::Input in;
      in.symbols = {c.symbol, c.symbol};
      in.coordsAng = {0, 0, 0, 0, 0, c.length};
      in.leftAtoms = {0}; in.rightAtoms = {1};
      in.charge = c.charge;
      Labels labels;
      std::string why;
      int up = 0, down = 0;
      CHECK(ModelDiagram::constructLabels(in, labels, why), "%s2: no levels: %s", c.symbol, why.c_str());
      const bool ok = ModelDiagram::bondOrder(in, labels, up, down);
      CHECK(ok && 0.5*(up - down) == c.order, "%s2 charge %d: bond order (%d - %d)/2, expected %g",
            c.symbol, c.charge, up, down, c.order);
      in.symbols[1] = "H";
      CHECK(!ModelDiagram::bondOrder(in, labels, up, down) || std::string(c.symbol) == "H", "%sH has a count", c.symbol);
   }
}

int main(int argc, char** argv)
{
   const std::string home = argc > 1 ? argv[1] : ".";
   setenv("ECCE_HOME", "/nonexistent", 1);
   std::string missing;
   CHECK(!ModelDiagram::applicable({"N", "N"}, missing) && missing.find("could not be read") != std::string::npos,
         "without its parameter file the model says: %s", missing.c_str());
   setenv("ECCE_HOME", home.c_str(), 1);   // FragmentOrbitals reloads from $ECCE_HOME
   if (!FragmentOrbitals::loadParameters(home + "/data/client/config/EHTParameters")) {
      printf("no EHT parameters under %s\n", home.c_str());
      return 1;
   }
   bondOrders();
   const std::vector<int> a(1, 0), b(1, 1);
   const std::string N2 = "\xCF\x83" "2s \xCF\x83*2s \xCF\x80" "2p \xCF\x83" "2p \xCF\x80*2p \xCF\x83*2p";
   for (int rot = 0; rot < 2; rot++) {
      const double nn[6] = {0, 0, 0, 0, 0, 1.098};
      Labels n2 = run({"N", "N"}, vec(nn, 6), a, b, rot);
      CHECK(n2.size() >= 6, "N2 has %zu levels", n2.size());
      CHECK(join(n2, 0, 6, true) == N2, "N2 (rot %d): %s", rot, join(n2, 0, 6, true).c_str());
      CHECK(join(n2, 0, 6, false) == "\xCF\x83 \xCF\x83* \xCF\x80 \xCF\x83 \xCF\x80* \xCF\x83*",
            "N2 plain: %s", join(n2, 0, 6, false).c_str());
      const double cc[6] = {0, 0, 0, 0, 0, 1.243};
      Labels c2 = run({"C", "C"}, vec(cc, 6), a, b, rot);
      CHECK(join(c2, 0, 6, true) == N2, "C2: %s", join(c2, 0, 6, true).c_str());
      const double oo[6] = {0, 0, 0, 0, 0, 1.208};
      Labels o2 = run({"O", "O"}, vec(oo, 6), a, b, rot);
      CHECK(join(o2, 0, 6, true) == N2, "O2: %s", join(o2, 0, 6, true).c_str());
      const double co[6] = {0, 0, 0, 0, 0, 1.128};
      Labels c = run({"C", "O"}, vec(co, 6), a, b, rot);
      //  4 and 5 sigma: opposing contributions cancel, so neither has a sign.
      CHECK(join(c, 0, 6, true) == "\xCF\x83(C 2s/O 2s) nb (C 2s/O 2p) \xCF\x80(C 2p/O 2p) nb (C 2s+2p/O 2p) "
                                   "\xCF\x80*(C 2p/O 2p) \xCF\x83*(C 2s+2p/O 2s)", "CO: %s", join(c, 0, 6, true).c_str());
      CHECK(c.size() > 1 && c[1].split == "C 2s/O 2s antibonding and C 2s/O 2p bonding nearly cancel.",
            "CO 4 sigma: %s", c.size() > 1 ? c[1].split.c_str() : "");
      printf("N2 rot %d: %s\nC2 rot %d: %s\nCO rot %d: %s\n", rot, join(n2, 0, 6, true).c_str(),
             rot, join(c2, 0, 6, true).c_str(), rot, join(c, 0, 6, true).c_str());
   }

   {
      const double nn[6] = {0, 0, 0, 0, 0, 1.098};
      std::vector<double> s = slopeTable("N2", {"N", "N"}, vec(nn, 6), a, b);
      //  Model order 2sg 2su 1pu 3sg 1pg 4su (the N2+ spectroscopic signs: removing 3sg lengthens
      //  by 0.017 A, 2su (B state) shortens, 1pu (A state) lengthens by 0.077 A).
      CHECK(s.size() >= 6, "N2 slopes");
      if (s.size() >= 6) {
         //  The model gives 3sg a NEGATIVE slope although removing it lengthens N2+ (X state):
         //  open, reported not tuned, so not asserted.
         CHECK(s[2] > 1.0, "N2 1pu strongly bonding: %+.2f", s[2]);
         CHECK(s[1] < 0.0, "N2 2su weakens: %+.2f", s[1]);
      }
      const double co[6] = {0, 0, 0, 0, 0, 1.128};
      slopeTable("CO", {"C", "O"}, vec(co, 6), a, b);
      std::vector<double> x(12, 0.0);
      for (int k = 0; k < 3; k++) { x[3*(k+1)] = 1.31*cos(2.0944*k); x[3*(k+1)+1] = 1.31*sin(2.0944*k); }
      slopeTable("BF3", {"B", "F", "F", "F"}, x, a, std::vector<int>{1, 2, 3});
      std::vector<double> y(39, 0.0);
      std::vector<std::string> sym(1, "Cr");
      const double dir[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
      for (int k = 0; k < 6; k++) {
         sym.push_back("C"); sym.push_back("O");
         for (int q = 0; q < 3; q++) { y[3*(1+2*k)+q] = 1.92*dir[k][q]; y[3*(2+2*k)+q] = 3.07*dir[k][q]; }
      }
      std::vector<int> lig;
      for (int k = 1; k < 13; k++) lig.push_back(k);
      slopeTable("CrCO6", sym, y, a, lig);
   }
   //  Water in the xz plane: the b1 (O 2py) lone pair has no hydrogen partner.
   {
      const double w[9] = {0, 0, 0,  0.757, 0, 0.587,  -0.757, 0, 0.587};
      Labels l = run({"O", "H", "H"}, vec(w, 9), a, std::vector<int>{1, 2}, true);
      printf("H2O: %s\n", join(l, 0, l.size(), true).c_str());
      int nb = 0;
      for (size_t i = 0; i < l.size(); i++) if (l[i].nonbonding) { nb++; CHECK(l[i].orbitals.size() == 1 && l[i].full == "nb (O 2p)", "water nb: %s", l[i].full.c_str()); }
      CHECK(nb == 1, "water has %d non-bonding levels", nb);
   }
   //  BF3, D3h in the xy plane: a2' and e'' are F p-pi only, nothing of B's.
   {
      std::vector<double> x(12, 0.0);
      for (int k = 0; k < 3; k++) { x[3*(k+1)] = 1.31*cos(2.0944*k); x[3*(k+1)+1] = 1.31*sin(2.0944*k); }
      Labels l = run({"B", "F", "F", "F"}, x, a, std::vector<int>{1, 2, 3}, true);
      printf("BF3: %s\n", join(l, 0, l.size(), true).c_str());
      for (size_t i = 0; i < l.size(); i++) printf("  %zu deg %zu E %.2f eV other %.3f %s\n", i, l[i].orbitals.size(), l[i].energy*27.2114, l[i].otherShare, l[i].full.c_str());
      int nb = 0, degenerate = 0;
      for (size_t i = 0; i < l.size(); i++)
         if (l[i].nonbonding && l[i].otherShare < 1e-6) { nb++; if (l[i].orbitals.size() == 2) degenerate++; }
      CHECK(nb >= 2 && degenerate >= 1, "BF3: %d non-bonding levels, %d of them degenerate", nb, degenerate);
      std::string valence;
      for (size_t i = 0; i < l.size(); i++)
         if (l[i].energy*27.2114 > -30.0 && !l[i].nonbonding) valence += (valence.empty() ? "" : " ") + l[i].full;
      //  4a1', 1a2'', 3e', 2a2''*, 5a1'*, 6e'*.  3e' is pi: its ligand orbitals (e', 82 %
      //  tangential) bond to B 2p only weakly; the sigma e' bond is the F 2s level at -40 eV.
      CHECK(valence == "\xCF\x83(B 2s) \xCF\x80(B 2p) \xCF\x80(B 2p) \xCF\x80*(B 2p) \xCF\x83*(B 2s) \xCF\x83*(B 2p)",
            "BF3 valence: %s", valence.c_str());
      partners(l, "BF3");
      //  3e': a degenerate set that is mostly tangential (a nodal plane through each B-F bond): pi, about 18 % sigma.
      bool found = false;
      for (size_t i = 0; i < l.size(); i++)
         if (l[i].orbitals.size() == 2 && l[i].plain == "\xCF\x80" && l[i].energy*27.2114 > -19.0 && l[i].energy*27.2114 < -18.0) {
            found = true;
            CHECK(l[i].sigmaShare > 0.10 && l[i].sigmaShare < 0.25, "BF3 3e' sigma share %.2f", l[i].sigmaShare);
            CHECK(l[i].split.find("with a nodal plane containing the B\xE2\x80\x93" "F bond") != std::string::npos, "split: %s", l[i].split.c_str());
         }
      CHECK(found, "BF3 3e' not found");
   }
   {
      const double h = 1.012, c = 0.38, r = sqrt(h*h - c*c);
      std::vector<double> x(12, 0.0);
      for (int k = 0; k < 3; k++) { x[3*(k+1)] = r*cos(2.0944*k); x[3*(k+1)+1] = r*sin(2.0944*k); x[3*(k+1)+2] = -c; }
      Labels l = run({"N", "H", "H", "H"}, x, a, std::vector<int>{1, 2, 3}, true);
      printf("NH3: %s\n", join(l, 0, l.size(), true).c_str());
      partners(l, "NH3");
   }
   {
      std::vector<double> x(39, 0.0);
      std::vector<std::string> sym(1, "Cr");
      const double dir[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
      for (int k = 0; k < 6; k++) {
         sym.push_back("C"); sym.push_back("O");
         for (int q = 0; q < 3; q++) { x[3*(1+2*k)+q] = 1.92*dir[k][q]; x[3*(2+2*k)+q] = 3.07*dir[k][q]; }
      }
      std::vector<int> lig;
      for (int k = 1; k < 13; k++) lig.push_back(k);
      Labels l = run(sym, x, a, lig, true);
      printf("Cr(CO)6: %s\n", join(l, 0, l.size(), true).c_str());
      partners(l, "Cr(CO)6");
      //  t2g (3 orbitals) is pi, eg (2) sigma
      int t2g = 0, eg = 0;
      for (size_t i = 0; i < l.size(); i++) {
         if (l[i].full == "\xCF\x80(Cr 3d)" && l[i].orbitals.size() == 3) t2g++;
         if (l[i].full == "\xCF\x83(Cr 3d)" && l[i].orbitals.size() == 2) eg++;
      }
      CHECK(t2g == 1 && eg >= 1, "Cr(CO)6: %d pi t2g, %d sigma eg", t2g, eg);
   }
   //  SF6 at the optimised S-F of tests/ecceqm/fixtures/sf6 (#1593).  Both bonding
   //  t1u levels are sigma(S 3p): the S-F overlap population of 4t1u is twice as
   //  large from F 2p along the bonds as across them.  The isolated F6 cluster mixes
   //  its sigma and pi t1u sets about 50/50, so the label must come from the level's
   //  own orbitals, not from the F6 orbitals it is made of.
   {
      const double r = 1.5933083963;
      std::vector<double> x(21, 0.0);
      const double dir[6][3] = {{0,-1,0},{0,1,0},{1,0,0},{0,0,-1},{-1,0,0},{0,0,1}};
      std::vector<std::string> sym = {"S"};
      for (int k = 0; k < 6; k++) {
         sym.push_back("F");
         for (int q = 0; q < 3; q++) x[3*(1+k)+q] = r*dir[k][q];
      }
      Labels l = run(sym, x, a, std::vector<int>{1, 2, 3, 4, 5, 6}, true);
      printf("SF6: %s\n", join(l, 0, l.size(), true).c_str());
      int t1u = 0;
      for (size_t i = 0; i < l.size(); i++) {
         if (l[i].nonbonding || l[i].antibonding || l[i].orbitals.size() != 3) continue;
         t1u++;
         CHECK(l[i].full == "\xCF\x83(S 3p)", "SF6: bonding t1u level %zu at %.2f eV is %s (%s)",
               i, l[i].energy*27.2114, l[i].full.c_str(), l[i].split.c_str());
      }
      CHECK(t1u == 2, "SF6: %d bonding t1u levels, expected 2 (3t1u, 4t1u)", t1u);
   }
   //  Two d-metal atoms at a multiple-bond distance: a doubly degenerate delta pair with two
   //  nodal planes containing the axis, named by the d shell.
   for (int mo = 0; mo < 2; mo++) {
      const double dist = mo ? 1.94 : 1.68;
      const double xx[6] = {0, 0, 0, 0.3*dist, 0.4*dist, 0.866*dist};
      Labels l = run({mo ? "Mo" : "Cr", mo ? "Mo" : "Cr"}, vec(xx, 6), a, b, false);
      printf("%s2: %s\n", mo ? "Mo" : "Cr", join(l, 0, l.size(), true).c_str());
      int delta = 0, deltaStar = 0;
      const std::string d3 = std::string("\xCE\xB4") + (mo ? "4d" : "3d"), d3s = std::string("\xCE\xB4*") + (mo ? "4d" : "3d");
      for (size_t i = 0; i < l.size(); i++) {
         if (l[i].full == d3) { delta++; CHECK(l[i].orbitals.size() == 2 && l[i].nodal == 2, "delta set: %zu orbitals, %d nodal planes", l[i].orbitals.size(), l[i].nodal); }
         if (l[i].full == d3s) { deltaStar++; CHECK(l[i].orbitals.size() == 2 && l[i].nodal == 2, "delta* set"); }
      }
      CHECK(delta == 1 && deltaStar == 1, "%s2: %d delta, %d delta* levels", mo ? "Mo" : "Cr", delta, deltaStar);
   }
   //  Heteronuclear levels are named from their own overlap populations (#828).
   for (int rot = 0; rot < 2; rot++) {
      const double hf[6] = {0, 0, 0, 0, 0, 0.917}, lih[6] = {0, 0, 0, 0, 0, 1.595};
      Labels h = run({"H", "F"}, vec(hf, 6), a, b, rot), li = run({"Li", "H"}, vec(lih, 6), a, b, rot);
      printf("HF: %s\nLiH: %s\n", join(h, 0, h.size(), true).c_str(), join(li, 0, li.size(), true).c_str());
      CHECK(join(h, 0, 4, true) == "\xCF\x83(H 1s/F 2s) \xCF\x83(H 1s/F 2p) nb (F 2p) \xCF\x83*(H 1s/F 2s+2p)",
            "HF: %s", join(h, 0, h.size(), true).c_str());
      CHECK(!li.empty() && li[0].full == "\xCF\x83(Li 2s+2p/H 1s)" && li.back().antibonding,
            "LiH: %s", join(li, 0, li.size(), true).c_str());
   }
   //  The bond length a method gives must not change sigma/pi/*/nb: +-3 %.  (Without
   //  BF, whose pi level sits on the 5 % share limit.)
   {
      struct { const char *l, *r; double R; } d[] = {{"C","O",1.128}, {"H","F",0.917}, {"Li","H",1.595}, {"C","N",1.177},
         {"N","O",1.151}, {"C","H",1.12}, {"O","H",0.97}, {"H","Cl",1.275}, {"C","S",1.535}};
      for (size_t m = 0; m < sizeof(d)/sizeof(d[0]); m++) {
         std::string first;
         for (int k = 0; k < 3; k++) {
            const double xyz[6] = {0, 0, 0, 0, 0, d[m].R*(0.97 + 0.03*k)};
            Labels l = run({d[m].l, d[m].r}, vec(xyz, 6), a, b, false);
            const std::string now = join(l, 0, l.size(), false);
            if (!k) first = now;
            CHECK(now == first, "%s%s: %s / %s", d[m].l, d[m].r, first.c_str(), now.c_str());
         }
      }
   }
   //  The same rule on populations of the stored B3LYP/6-31G* CO, from its own
   //  coefficients (total, sum of |parts|): 3 sigma, 4 sigma, 5 sigma.
   CHECK(ModelDiagram::overlapSign(0.612, 0.692) == 1, "CO 3 sigma, B3LYP");
   CHECK(ModelDiagram::overlapSign(-0.036, 1.218) == 0, "CO 4 sigma, B3LYP");
   CHECK(ModelDiagram::overlapSign(-0.228, 0.845) == 0, "CO 5 sigma, B3LYP");
   {
      //  The splitting as energy and as the share of the axis it is drawn over (#1126).
      double previous = 1e9, previousShare = 1e9;
      const double R[6] = {0.74, 1.0, 1.5, 2.0, 3.0, 5.0};
      for (int k = 0; k < 6; k++) {
         const double he[6] = {0, 0, 0, 0, 0, R[k]};
         Labels l = run({"He", "He"}, vec(he, 6), a, b, false);
         const double split = l.size() > 1 ? 27.2114*(l[1].energy - l[0].energy) : 0.0;
         printf("He2 %.2f A: %zu levels, splitting %.4f eV\n", R[k], l.size(), split);
         CHECK(split < previous, "He2 at %.2f A: %.4f eV", R[k], split);
         previous = split;
         double lo = l[0].energy, hi = l.back().energy;
         const double e0 = lo, e1 = l.size() > 1 ? l[1].energy : lo;
         MoAxis::widen(lo, hi, MoAxis::EV);
         const double share = (e1 - e0)/(hi - lo);
         printf("   drawn over %.1f %% of the axis\n", 100.0*share);
         CHECK(share <= previousShare && (R[k] < 3.0 || share < 0.03), "He2 at %.2f A: %.3f of the axis", R[k], share);
         previousShare = share;
      }
      CHECK(previous < 1e-3, "He2 at 5 A: %.4f eV", previous);
   }
   {  //  two pairs 0.08 eV apart, 15 eV between them: the pairs stay narrow
      const double ev = MoAxis::EV;
      std::vector<double> kE, kF;
      MoAxis::knots({-1.0*ev, 0, 0.04*ev, 0.08*ev, 15*ev, 15.04*ev, 15.08*ev, 16*ev}, ev, kE, kF);
      CHECK(kF.size() == 8 && kF[3] - kF[1] < 0.05, "near-degenerate pair drawn over %.3f", kF.size() == 8 ? kF[3] - kF[1] : -1.0);
   }
   {
      //  NH3 without symmetry (#1595), ORCA RHF/def2-SVP: MOs 3,4 and 7,8 are
      //  pairs split by less than 0.5 mEh.  The model has the 3,4 pair as one
      //  level but 7,8 as two levels 0.8 mEh apart.
      const double e[10] = {-15.53647, -1.11880, -0.61891, -0.61873, -0.42151,
                            0.17680, 0.27015, 0.27023, 0.73600, 0.73617};
      std::vector<MoLevel> real;
      for (int r = 0; r < 10; r++) {
         MoLevel l;
         l.energy = e[r];
         l.label = std::to_string(r + 1);
         l.degeneracy = 1;
         l.occupancy = r < 5 ? 2.0 : 0.0;
         l.orbitals.push_back(r);
         real.push_back(l);
      }
      ModelDiagram::mergeNearDegenerate(real);
      std::string labels;
      for (size_t k = 0; k < real.size(); k++) labels += (k ? " " : "") + real[k].label;
      CHECK(labels == "1 2 3 5 6 7 9", "merged levels keep the calculation's MO numbers: %s", labels.c_str());

      //  Model MOs: 0 sigma(2s), 1-2 sigma(2p) pair, 3 lone pair, 4-5 sigma*.
      //  Each sigma* is mostly one of MOs 7/8; MOs 9,10 together hold more of
      //  it than the 7,8 pair does, which is what pulled both onto 9,10.
      std::vector< std::vector<double> > O(6, std::vector<double>(10, 0.02));
      O[0][1] = 0.97;
      O[1][2] = 0.70; O[1][3] = 0.70; O[2][2] = 0.70; O[2][3] = -0.70;
      O[3][4] = 0.97;
      O[4][6] = 0.61; O[4][7] = 0.35; O[4][8] = 0.50; O[4][9] = 0.50;
      O[5][6] = 0.35; O[5][7] = 0.61; O[5][8] = 0.50; O[5][9] = 0.50;
      const std::vector< std::vector<int> > mos = {{0}, {1, 2}, {3}, {4}, {5}};
      const std::vector<int> dg = {1, 2, 1, 1, 1};
      std::vector<ModelDiagram::CalcMatch> m;
      ModelDiagram::matchCalculated(mos, dg, O, real, m);
      std::string got;
      std::vector<int> used;
      bool twice = false;
      for (size_t c = 0; c < m.size(); c++) {
         if (m[c].level < 0) { got += " -"; continue; }
         const MoLevel& R = real[m[c].level];
         got += " " + R.label + "[";
         for (size_t q = 0; q < R.orbitals.size(); q++) {
            got += (q ? "," : "") + std::to_string(R.orbitals[q] + 1);
            if (std::find(used.begin(), used.end(), R.orbitals[q]) != used.end()) twice = true;
            used.push_back(R.orbitals[q]);
         }
         got += "]";
      }
      CHECK(!twice, "a calculated MO matched to two model levels:%s", got.c_str());
      CHECK(got == " 2[2] 3[3,4] 5[5] 7[7] 8[8]", "NH3 C1 match:%s", got.c_str());
   }
   {
      //  Benzene's two e2g* model levels both rest on the calculation's 5e2g
      //  (orca-benzene); with symmetry labels neither may be pushed onto
      //  another level, nor the level split and renamed.
      std::vector<MoLevel> real;
      const char* lab[3] = {"5e2g", "1a2u", "6e2g"};
      const char* irr[3] = {"E2G", "A2U", "E2G"};
      const int orb[3][2] = {{0, 1}, {2, -1}, {3, 4}};
      for (int k = 0; k < 3; k++) {
         MoLevel l;
         l.energy = 0.1*k;
         l.label = lab[k];
         l.irrep = irr[k];
         l.degeneracy = k == 1 ? 1 : 2;
         for (int q = 0; q < l.degeneracy; q++) l.orbitals.push_back(orb[k][q]);
         real.push_back(l);
      }
      std::vector< std::vector<double> > O(4, std::vector<double>(5, 0.0));
      O[0][0] = 0.58; O[1][1] = 0.58;          // model level A: 5e2g
      O[2][0] = 0.50; O[3][1] = 0.50;          // model level B: 5e2g too
      O[2][3] = 0.42; O[3][4] = 0.42;          //   and less of 6e2g
      const std::vector< std::vector<int> > mos = {{0, 1}, {2, 3}};
      const std::vector<int> dg = {2, 2};
      std::vector<ModelDiagram::CalcMatch> m;
      ModelDiagram::matchCalculated(mos, dg, O, real, m);
      std::string got;
      for (size_t c = 0; c < m.size(); c++)
         got += " " + (m[c].level < 0 ? std::string("-") : real[m[c].level].label);
      CHECK(got == " 5e2g 5e2g" && real.size() == 3, "benzene e2g* match:%s (%d levels)", got.c_str(), (int)real.size());
   }
   printf(failures ? "FAILED\n" : "ok\n");
   return failures ? 1 : 0;
}
