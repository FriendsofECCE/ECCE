//  #325: a Metal (pi) bond joins two atoms directly: no nubs needed, none
//  consumed, no hydrogens touched; the order survives an MVM round trip.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "tdat/Fragment.H"
#include "tdat/TBond.H"

static int failures = 0;

static void check(bool ok, const std::string& what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) failures++;
}

// A flat ring of n carbons with one H each, at height zc; returns the index
// of the first carbon.
static int addRing(Fragment& f, int n, double zc)
{
  int first = f.numAtoms();
  double rc = (n == 6) ? 1.39 : 1.21, rh = rc + 1.08;
  for (int i = 0; i < n; i++) {
    double a = 2 * M_PI * i / n;
    double c[3] = {rc * cos(a), rc * sin(a), zc};
    f.addAtom("C", c);
  }
  for (int i = 0; i < n; i++) {
    double a = 2 * M_PI * i / n;
    double h[3] = {rh * cos(a), rh * sin(a), zc};
    f.addAtom("H", h);
  }
  for (int i = 0; i < n; i++) {
    f.addBond(first + i, first + (i + 1) % n, 1.5);
    f.addBond(first + i, first + n + i, 1.0);
  }
  return first;
}

static int count(Fragment& f, const char* sym)
{
  int n = 0;
  for (int i = 0; i < f.numAtoms(); i++)
    if (f.atomRef(i)->atomicSymbol() == sym) n++;
  return n;
}

int main()
{
  const double fe[3] = {0, 0, 1.6};
  const double nubpos[3] = {0, 0, 3.6};
  DisplayStyle style;

  // Fe with a Nub that must survive, + benzene.
  Fragment f;
  f.addAtom("Fe", fe);
  f.addAtom("Nub", nubpos);
  f.addBond(0, 1, 1.0);
  int ring = addRing(f, 6, 0.0);
  int atoms = f.numAtoms(), hs = count(f, "H"), nubs = count(f, "Nub");
  bool threw = false;
  try {
    for (int i = 0; i < 6; i++)
      f.bondAtoms(f.atomRef(0), f.atomRef(ring + i), TBond::Metal, style);
  } catch (...) { threw = true; }
  check(!threw, "six Fe-C Metal bonds to nubless ring carbons succeed");
  check(f.numAtoms() == atoms, "atom count unchanged");
  check(count(f, "H") == hs, "hydrogen count unchanged");
  check(count(f, "Nub") == nubs, "Fe keeps its nub");
  int metal = 0;
  for (int i = 0; i < 6; i++) {
    TBond* b = f.bond(0, ring + i);
    if (b && b->order() == TBond::Metal) metal++;
  }
  check(metal == 6 && TBond::Metal == 0.5, "six bonds of order 0.5");

  threw = false;
  try { f.bondAtoms(f.atomRef(0), f.atomRef(ring), TBond::Metal, style); }
  catch (...) { threw = true; }
  check(threw, "a second Fe-C bond to the same atom is refused");

  // Picking the Nub stands for its parent.
  Fragment g;
  g.addAtom("Fe", fe);
  g.addAtom("Nub", nubpos);
  g.addBond(0, 1, 1.0);
  int r2 = addRing(g, 6, 0.0);
  g.bondAtoms(g.atomRef(1), g.atomRef(r2), TBond::Metal, style);
  check(g.bond(0, r2) != 0 && g.numAtoms() == 2 + 12 && count(g, "Nub") == 1,
        "a picked nub stands for its parent and is not consumed");

  // An ordinary order still needs nubs.
  threw = false;
  try { g.bondAtoms(g.atomRef(0), g.atomRef(r2 + 1), TBond::Single, style); }
  catch (...) { threw = true; }
  check(threw, "a single bond to a nubless carbon is still refused");

  // Ferrocene from Fe + two Cp.
  Fragment fc;
  fc.addAtom("Fe", fe);
  int c1 = addRing(fc, 5, 0.0), c2 = addRing(fc, 5, 3.3);
  int total = fc.numAtoms();
  for (int i = 0; i < 5; i++) {
    fc.bondAtoms(fc.atomRef(0), fc.atomRef(c1 + i), TBond::Metal, style);
    fc.bondAtoms(fc.atomRef(0), fc.atomRef(c2 + i), TBond::Metal, style);
  }
  check(fc.numAtoms() == total && count(fc, "H") == 10,
        "ferrocene: 21 atoms, 10 H");
  check(fc.numBonds() == 20 + 10, "ferrocene: 30 bonds incl. ten Fe-C");

  // Piano stool: tetrahedral Fe, three P, benzene on the fourth nub.
  {
    Fragment ps;
    const double a = 2.2 / sqrt(3.0);
    ps.addAtom("Fe", fe);
    const double pp[3][3] = {{ a, a, 1.6 - a}, {-a, -a, 1.6 - a}, {-a, a, 1.6 + a}};
    for (int i = 0; i < 3; i++) { ps.addAtom("P", pp[i]); ps.addBond(0, 1 + i, 1.0); }
    const double nb[3] = {a, -a, 1.6 + a};
    ps.addAtom("Nub", nb); ps.addBond(0, 4, 1.0);
    // A flat ring far away, tilted about x.
    int first = addRing(ps, 6, 0.0);
    for (int i = first; i < ps.numAtoms(); i++) {
      const double *c = ps.atomRef(i)->coordinates();
      double ct = cos(0.7), st = sin(0.7);
      double n3[3] = {c[0] + 9.0, c[1] * ct - c[2] * st + 5.0, c[1] * st + c[2] * ct - 3.0};
      ps.atomRef(i)->coordinates(n3);
    }
    int before = ps.numAtoms(), hs0 = count(ps, "H");
    std::vector<TAtm*> pick(1, ps.atomRef(first + 2));
    std::string msg;
    threw = false;
    try { ps.bondPiLigand(ps.atomRef(4), pick, style, msg); } catch (...) { threw = true; }
    check(!threw, "piano stool: benzene attaches at the Fe nub");
    printf("     message: %s\n", msg.c_str());
    check(msg.find("eta6") == 0, "message names eta6");
    check(ps.numAtoms() == before - 1 && count(ps, "H") == hs0 && count(ps, "Nub") == 0,
          "only the metal nub is consumed");
    int nm = 0;
    double cen[3] = {0, 0, 0};
    for (int i = 0; i < ps.numAtoms(); i++) {
      TBond* b = ps.bond(0, i);
      if (b && b->order() == TBond::Metal) {
        nm++;
        for (int k = 0; k < 3; k++) cen[k] += ps.atomRef(i)->coordinates()[k] / 6;
      }
    }
    check(nm == 6, "six Metal bonds");
    double d[3] = {cen[0] - fe[0], cen[1] - fe[1], cen[2] - fe[2]};
    double dl = sqrt(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]);
    printf("     Fe-centroid %.3f\n", dl);
    check(fabs(dl - 1.55) < 0.03, "Fe-centroid of a six-ring 1.55 A");
    double dirn[3] = {a, -a, a};
    double cosang = (d[0]*dirn[0] + d[1]*dirn[1] + d[2]*dirn[2]) / (dl * 2.2);
    check(cosang > 0.999, "centroid lies on the nub direction");
    double maxdev = 0;
    for (int i = 0; i < ps.numAtoms(); i++) {
      TBond* b = ps.bond(0, i);
      if (!b || b->order() != TBond::Metal) continue;
      const double *c = ps.atomRef(i)->coordinates();
      double r[3] = {c[0] - fe[0] - d[0], c[1] - fe[1] - d[1], c[2] - fe[2] - d[2]};
      maxdev = std::max(maxdev, fabs(r[0]*d[0] + r[1]*d[1] + r[2]*d[2]) / dl);
    }
    printf("     max out-of-plane deviation %.4f\n", maxdev);
    check(maxdev < 0.01, "ring plane perpendicular to the Fe-centroid line");
    check(ps.atomRef(1)->coordinates()[0] == pp[0][0], "the P atoms did not move");
  }

  // Ethene on an equatorial nub of a trigonal-bipyramidal Fe.
  {
    Fragment tb;
    tb.addAtom("Fe", fe);
    const double ax[2][3] = {{0, 0, 1.6 + 1.8}, {0, 0, 1.6 - 1.8}};
    const double eq[3][3] = {{1.8, 0, 1.6}, {-0.9, 1.56, 1.6}, {-0.9, -1.56, 1.6}};
    for (int i = 0; i < 2; i++) { tb.addAtom("C", ax[i]); tb.addBond(0, 1 + i, 1.0); }
    tb.addAtom("C", eq[1]); tb.addBond(0, 3, 1.0);
    tb.addAtom("C", eq[2]); tb.addBond(0, 4, 1.0);
    tb.addAtom("Nub", eq[0]); tb.addBond(0, 5, 1.0);
    int e0 = tb.numAtoms();
    const double ec[6][3] = {{5, 5, 0.67}, {5, 5, -0.67}, {5.9, 5, 1.2}, {4.1, 5, 1.2},
                             {5.9, 5, -1.2}, {4.1, 5, -1.2}};
    const char* es[6] = {"C", "C", "H", "H", "H", "H"};
    for (int i = 0; i < 6; i++) tb.addAtom(es[i], ec[i]);
    tb.addBond(e0, e0 + 1, 2.0);
    for (int i = 2; i < 6; i++) tb.addBond(e0 + (i < 4 ? 0 : 1), e0 + i, 1.0);
    std::vector<TAtm*> pick(1, tb.atomRef(e0));
    std::string msg;
    threw = false;
    try { tb.bondPiLigand(tb.atomRef(5), pick, style, msg); } catch (...) { threw = true; }
    check(!threw && msg.find("eta2") == 0, "ethene attaches at the equatorial nub: " + msg);
    // The nub (index 5) is deleted, so the ethene carbons are now 5 and 6.
    int c0 = e0 - 1;
    check(tb.bond(0, c0) != 0 && tb.bond(0, c0 + 1) != 0 &&
          tb.bond(0, c0)->order() == TBond::Metal, "two Metal bonds");
    const double *c1 = tb.atomRef(c0)->coordinates(), *c2 = tb.atomRef(c0 + 1)->coordinates();
    double mid[3] = {(c1[0]+c2[0])/2 - fe[0], (c1[1]+c2[1])/2 - fe[1], (c1[2]+c2[2])/2 - fe[2]};
    double ml = sqrt(mid[0]*mid[0] + mid[1]*mid[1] + mid[2]*mid[2]);
    double cc[3] = {c2[0]-c1[0], c2[1]-c1[1], c2[2]-c1[2]};
    double cl = sqrt(cc[0]*cc[0] + cc[1]*cc[1] + cc[2]*cc[2]);
    double cs = (cc[0]*mid[0] + cc[1]*mid[1] + cc[2]*mid[2]) / (cl * ml);
    printf("     Fe-midpoint %.3f, cos(C=C, M-mid) %.4f, C=C %.3f\n", ml, cs, cl);
    check(fabs(ml - 2.0) < 0.01, "Fe-midpoint 2.0 A");
    check(fabs(cs) < 0.01, "C=C perpendicular to the M-midpoint line");
    check(mid[0] > 1.9, "midpoint lies along the nub direction (+x)");
    check(count(tb, "Nub") == 0, "the nub is gone");
  }

  // Structure Library ligands arrive with a nub on each donor atom.
  {
    const char* home = getenv("ECCE_HOME");
    std::string dir = std::string(home ? home : ".") + "/data/client/StructureLibrary/Inorganic/Ligands/";
    Fragment cp;
    std::ifstream in((dir + "Cyclopentadienyl.mvm").c_str());
    check(in.good() && cp.restoreMVM(in, 1.0, false), "Cyclopentadienyl.mvm loads");
    Fragment m;
    m.addAtom("Fe", fe);
    const double up[3] = {0, 0, 3.6};
    m.addAtom("Nub", up);
    m.addBond(0, 1, 1.0);
    int off = m.numAtoms();
    for (int i = 0; i < cp.numAtoms(); i++) {
      double c[3] = {cp.atomRef(i)->coordinates()[0] + 6, cp.atomRef(i)->coordinates()[1],
                     cp.atomRef(i)->coordinates()[2] - 4};
      m.addAtom(cp.atomRef(i)->atomicSymbol().c_str(), c);
    }
    for (int i = 0; i < cp.numAtoms(); i++)
      for (int j = i + 1; j < cp.numAtoms(); j++) {
        TBond* b = cp.bond(i, j);
        if (b) m.addBond(off + i, off + j, b->order());
      }
    std::vector<TAtm*> pick(1, m.atomRef(off));   // a ring carbon
    std::string msg;
    threw = false;
    try { m.bondPiLigand(m.atomRef(1), pick, style, msg); } catch (...) { threw = true; }
    printf("     %s\n", msg.c_str());
    int nm = 0;
    for (int i = 1; i < m.numAtoms(); i++) {
      TBond* b = m.bond(0, i);
      if (b && b->order() == TBond::Metal) nm++;
    }
    printf("     threw=%d nm=%d atoms=%zu\n", (int)threw, nm, m.numAtoms());
    check(!threw && msg.find("eta5") == 0 && nm == 5, "Cp attaches eta5 with five Metal bonds");
    check(count(m, "Nub") == 0 && count(m, "H") == 5 && m.numAtoms() == 1 + 10,
          "no nubs left on the metal or the Cp; its hydrogens stay");

    // A sigma donor still goes through the nub path: Fe nub + pyridine N nub.
    Fragment py;
    std::ifstream pin((dir + "Pyridine.mvm").c_str());
    check(pin.good() && py.restoreMVM(pin, 1.0, false), "Pyridine.mvm loads");
    Fragment s;
    s.addAtom("Fe", fe);
    s.addAtom("Nub", up);
    s.addBond(0, 1, 1.0);
    int noff = s.numAtoms(), nn = -1, nnub = -1;
    for (int i = 0; i < py.numAtoms(); i++) {
      s.addAtom(py.atomRef(i)->atomicSymbol().c_str(), py.atomRef(i)->coordinates());
      if (py.atomRef(i)->atomicSymbol() == "N") nn = noff + i;
    }
    for (int i = 0; i < py.numAtoms(); i++)
      for (int j = i + 1; j < py.numAtoms(); j++) {
        TBond* b = py.bond(i, j);
        if (b) s.addBond(noff + i, noff + j, b->order());
      }
    for (int i = noff; i < s.numAtoms(); i++)
      if (s.atomRef(i)->atomicSymbol() == "Nub") nnub = i;
    int natoms = s.numAtoms();
    threw = false;
    try { s.bondAtoms(s.atomRef(0), s.atomRef(nn), TBond::Single, style); }
    catch (...) { threw = true; }
    int nafter = -1;
    for (int i = 0; i < s.numAtoms(); i++)
      if (s.atomRef(i)->atomicSymbol() == "N") nafter = i;
    check(!threw && nn >= 0 && nnub >= 0 && s.numAtoms() == natoms - 2 && nafter > 0 &&
          s.bond(0, nafter) != 0 && s.bond(0, nafter)->order() == TBond::Single,
          "pyridine bonds Fe-N through the nubs as before (both nubs consumed)");
  }


  // A metal with no free nub: the pi atoms are bonded where they are, the
  // ligand does not move; a lone sp3 carbon is no pi system (eta1 is a
  // sigma bond made with the Single order).
  {
    Fragment nf;
    nf.addAtom("Fe", fe);
    int r0 = addRing(nf, 6, 3.0);
    const double before0 = nf.atomRef(r0)->coordinates()[2];
    std::vector<TAtm*> pick(1, nf.atomRef(r0));
    std::string msg;
    bool ok = nf.bondPiLigand(nf.atomRef(0), pick, style, msg);
    int nm = 0;
    for (int i = 0; i < 6; i++) {
      TBond* b = nf.bond(0, r0 + i);
      if (b && b->order() == TBond::Metal) nm++;
    }
    check(ok && nm == 6 && nf.atomRef(r0)->coordinates()[2] == before0,
          "no free nub: six Metal bonds, ligand not moved");
    Fragment me;
    me.addAtom("Fe", fe);
    const double c0[3] = {5, 0, 0};
    me.addAtom("C", c0);
    std::vector<TAtm*> one(1, me.atomRef(1));
    check(!me.bondPiLigand(me.atomRef(0), one, style, msg) && me.bond(0, 1) == 0,
          "a lone carbon is no pi system: nothing is bonded");
  }

  // One picked atom of an open chain (#327): the whole chain when it is bent
  // round one side, else its C=C.
  {
    struct Chain { const char *what; std::vector<std::array<double,2> > c, h; int o; int seed, eta;
                   const char *hetero = "O"; int amine = -1; };
    // Flat, 1.4 A C-C, 1.08 A C-H; o: which "h" is the doubly bonded
    // hetero atom, amine: which is a singly bonded N.
    const Chain chains[] = {
      {"allyl from its end", {{0,0},{1.2,0.7},{2.4,0}}, {{-0.9,0.6},{0,-1.1},{1.2,1.8},{3.3,0.6},{2.4,-1.1}}, -1, 0, 3},
      {"allyl from its middle", {{0,0},{1.2,0.7},{2.4,0}}, {{-0.9,0.6},{0,-1.1},{1.2,1.8},{3.3,0.6},{2.4,-1.1}}, -1, 1, 3},
      {"s-cis butadiene", {{0,0},{0.7,1.2},{2.1,1.2},{2.8,0}}, {{-1.1,0},{0.5,-0.9},{0.2,2.1},{2.6,2.1},{2.3,-0.9},{3.9,0}}, -1, 2, 4},
      {"s-trans butadiene: its C=C", {{0,0},{0.7,1.2},{2.1,1.2},{2.8,2.4}}, {{-1.1,0},{0.5,-0.9},{0.2,2.1},{2.6,0.3},{2.3,3.3},{3.9,2.4}}, -1, 0, 2},
      {"an enone: its C=C", {{0,0},{1.2,0.7},{2.4,0}}, {{-0.9,0.6},{0,-1.1},{1.2,1.8},{3.4,0.7},{2.4,-1.1}}, 3, 0, 2},
      {"an unsaturated amide: its C=C", {{0,0},{1.2,0.7},{2.4,0}}, {{-0.9,0.6},{0,-1.1},{1.2,1.8},{3.4,0.7},{2.4,-1.1}}, 3, 0, 2, "O", 4},
      {"an unsaturated imine: its C=C", {{0,0},{1.2,0.7},{2.4,0}}, {{-0.9,0.6},{0,-1.1},{1.2,1.8},{3.4,0.7},{2.4,-1.1}}, 3, 1, 2, "N"},
    };
    for (const Chain& ch : chains) {
      Fragment f;
      f.addAtom("Fe", fe);
      for (const auto& c : ch.c) { const double x[3] = {c[0], c[1], 5.0}; f.addAtom("C", x); }
      const int n = ch.c.size();
      for (int i = 0; i + 1 < n; i++) f.addBond(1 + i, 2 + i, i == 1 ? 1.0 : 2.0);
      for (size_t k = 0; k < ch.h.size(); k++) {
        const double x[3] = {ch.h[k][0], ch.h[k][1], 5.0};
        f.addAtom((int)k == ch.o ? ch.hetero : (int)k == ch.amine ? "N" : "H", x);
        int near = 0;
        double best = 1e9;
        for (int i = 0; i < n; i++) {
          const double d = hypot(ch.c[i][0] - x[0], ch.c[i][1] - x[1]);
          if (d < best) { best = d; near = i; }
        }
        f.addBond(1 + near, 1 + n + (int)k, (int)k == ch.o ? 2.0 : 1.0);
      }
      std::vector<TAtm*> one(1, f.atomRef(1 + ch.seed));
      std::string msg;
      const bool ok = f.bondPiLigand(f.atomRef(0), one, style, msg);
      check(ok && msg.find("eta" + std::to_string(ch.eta) + ":") == 0,
            (std::string("one atom picked, ") + ch.what + ": " + msg).c_str());
    }
  }

  // The pi ligands of the Structure Library (#327): the hapticity after the
  // given picks, and nothing but the bonded atoms next to the metal.
  {
    const char* home = getenv("ECCE_HOME");
    const std::string dir = std::string(home ? home : ".") + "/data/client/StructureLibrary/Inorganic/Ligands/";
    // twist: degrees by which the second half of butadiene is turned.
    struct Pick { const char *name; std::vector<int> atoms; int eta; double twist = 0; };
    const Pick picks[] = {
      {"Pentamethylcyclopentadienyl", {2}, 5}, {"Indenyl", {0}, 5}, {"Indenyl", {5}, 6},
      {"Hexamethylbenzene", {1}, 6}, {"p_Cymene", {3}, 6}, {"Tropylium", {4}, 7},
      {"Cyclooctatetraenide", {6}, 8}, {"Allyl", {2}, 3}, {"Butadiene", {0}, 4},
      {"Butadiene", {1}, 4, 15}, {"Butadiene", {1}, 2, 35}, {"Butadiene", {0}, 2, 60},
      {"Ethene", {0}, 2}, {"Acetylene", {1}, 2}, {"Diphenylacetylene", {0}, 2},
      {"Dibenzylideneacetone", {0}, 2}, {"Dibenzylideneacetone", {4}, 2},
      {"2_Butyne", {0}, 2}, {"2_Butyne", {1}, 2},
      {"Cyclooctadiene", {0}, 2}, {"Cyclooctadiene", {4}, 2}, {"Norbornadiene", {1}, 2},
      {"Cyclooctadiene", {0, 1, 4, 5}, 4}, {"Cyclooctadiene", {0, 4, 1, 5}, 4},
      {"Norbornadiene", {0, 1, 3, 4}, 4}, {"Norbornadiene", {3, 0, 4, 1}, 4}};
    for (const Pick& p : picks)
      for (int side = -1; side <= 1; side += 2) {     // the metal's nub up or down
        Fragment lib;
        std::ifstream in((dir + p.name + ".mvm").c_str());
        const std::string what = std::string(p.name) + " eta" + std::to_string(p.eta);
        if (!in.good() || !lib.restoreMVM(in, 1.0, false)) { check(false, what + ": loads"); continue; }
        Fragment m;
        m.addAtom("Fe", fe);
        const double nub[3] = {0, 0, side * 1.8};
        m.addAtom("Nub", nub);
        m.addBond(0, 1, 1.0);
        for (int i = 0; i < lib.numAtoms(); i++) {
          const double* c = lib.atomRef(i)->coordinates();
          double x[3] = {c[0], c[1], c[2]};
          // C2-C3 of butadiene lies along x at the height of C2; C4 and its
          // hydrogens (5, 8, 9) go round it.
          if (p.twist && (i == 3 || i == 5 || i == 8 || i == 9)) {
            const double t = p.twist * M_PI / 180, y = c[1] - lib.atomRef(1)->coordinates()[1];
            x[1] = lib.atomRef(1)->coordinates()[1] + y * cos(t) - c[2] * sin(t);
            x[2] = y * sin(t) + c[2] * cos(t);
          }
          x[0] += 9;
          m.addAtom(lib.atomRef(i)->atomicSymbol().c_str(), x);
        }
        for (int i = 0; i < lib.numAtoms(); i++)
          for (int j = i + 1; j < lib.numAtoms(); j++)
            if (TBond* b = lib.bond(i, j)) m.addBond(2 + i, 2 + j, b->order());
        std::vector<TAtm*> pick;
        for (int a : p.atoms) pick.push_back(m.atomRef(2 + a));
        std::string msg;
        bool ok = false;
        try { ok = m.bondPiLigand(m.atomRef(1), pick, style, msg); } catch (...) {}
        double far = 0, near = 1e9, nearH = 1e9;
        for (int i = 1; i < m.numAtoms(); i++) {
          const double* c = m.atomRef(i)->coordinates();
          const double d = sqrt(pow(c[0] - fe[0], 2) + pow(c[1] - fe[1], 2) + pow(c[2] - fe[2], 2));
          if (m.bond(0, i)) far = std::max(far, d);
          else if (m.atomRef(i)->atomicSymbol() == "H") nearH = std::min(nearH, d);
          else near = std::min(near, d);
        }
        printf("     %s: bonded to %.2f A, others from %.2f, H from %.2f\n", what.c_str(), far, near, nearH);
        check(ok && msg.find("eta" + std::to_string(p.eta) + ":") == 0, what + ": " + msg);
        check(near > far && nearH > 1.9, what + ": only the bonded atoms are next to the metal");
      }
  }

  // MVM round trip keeps the 0.5 orders.
  std::stringstream ss;
  fc.dumpMVM(ss, true);
  Fragment back;
  bool ok = back.restoreMVM(ss, 1.0, false);
  int back_metal = 0;
  for (int i = 0; ok && i < back.numAtoms(); i++)
    for (int j = i + 1; j < back.numAtoms(); j++) {
      TBond* b = back.bond(i, j);
      if (b && b->order() == TBond::Metal) back_metal++;
    }
  check(ok && back.numAtoms() == total && back_metal == 10,
        "MVM save/reload keeps ten order-0.5 bonds");

  // Where the metal ends up (#327): the distance to the middle of the bonded
  // atoms, against what crystal structures of such complexes show.
  {
    const char* home = getenv("ECCE_HOME");
    const std::string dir = std::string(home ? home : ".") + "/data/client/StructureLibrary/Inorganic/Ligands/";
    struct Site { const char *metal, *ligand; std::vector<int> atoms; double expected; };
    const Site sites[] = {
      {"Fe", "Cyclopentadienyl", {0}, 1.65}, {"Ru", "Cyclopentadienyl", {0}, 1.82},
      {"Fe", "Pentamethylcyclopentadienyl", {0}, 1.66}, {"Cr", "Benzene", {0}, 1.61},
      {"Ru", "Benzene", {0}, 1.70}, {"Ru", "p_Cymene", {0}, 1.70},
      {"Cr", "Tropylium", {0}, 1.41}, {"U", "Cyclooctatetraenide", {0}, 1.92},
      {"Rh", "Cyclooctadiene", {0, 1, 4, 5}, 1.55}, {"Pt", "Ethene", {0}, 2.02},
      {"Pt", "2_Butyne", {0}, 2.0}};
    for (const Site& t : sites) {
      Fragment lib, m;
      std::ifstream in((dir + t.ligand + ".mvm").c_str());
      const std::string what = std::string(t.metal) + " " + t.ligand;
      if (!in.good() || !lib.restoreMVM(in, 1.0, false)) { check(false, what + ": loads"); continue; }
      const double nub[3] = {0, 0, 1.8};
      m.addAtom(t.metal, fe);
      m.addAtom("Nub", nub);
      m.addBond(0, 1, 1.0);
      for (int i = 0; i < lib.numAtoms(); i++) {
        const double* c = lib.atomRef(i)->coordinates();
        const double x[3] = {c[0] + 9, c[1], c[2]};
        m.addAtom(lib.atomRef(i)->atomicSymbol().c_str(), x);
      }
      for (int i = 0; i < lib.numAtoms(); i++)
        for (int j = i + 1; j < lib.numAtoms(); j++)
          if (TBond* b = lib.bond(i, j)) m.addBond(2 + i, 2 + j, b->order());
      std::vector<TAtm*> pick;
      for (int a : t.atoms) pick.push_back(m.atomRef(2 + a));
      std::string msg;
      bool ok = false;
      try { ok = m.bondPiLigand(m.atomRef(1), pick, style, msg); } catch (...) {}
      double mid[3] = {0, 0, 0};
      int n = 0;
      for (int i = 1; i < m.numAtoms(); i++)
        if (m.bond(0, i)) {
          n++;
          for (int k = 0; k < 3; k++) mid[k] += m.atomRef(i)->coordinates()[k];
        }
      const double d = n ? sqrt(pow(mid[0]/n - fe[0], 2) + pow(mid[1]/n - fe[1], 2) + pow(mid[2]/n - fe[2], 2)) : 0;
      printf("     %s: %.2f A to the middle, expected %.2f\n", what.c_str(), d, t.expected);
      check(ok && fabs(d - t.expected) < 0.1, what + ": the metal at a usual distance");
    }
  }

  return failures ? 1 : 0;
}
