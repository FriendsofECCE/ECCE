//  #1498: a molecule from SMILES has no atom shapes, and UFF without them types
//  every carbon sp3 and leaves out the torsions: Clean twisted ring C=C bonds.
//  Builds as Add from SMILES does, then Clean, and measures each double bond;
//  a second Clean starts from a twisted copy.  With an argument the cleaned
//  structures are written there as .xyz, for an optimisation outside ECCE.
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "tdat/BondOrderRule.H"
#include "tdat/ForceField.H"
#include "tdat/FragGraft.H"
#include "tdat/Fragment.H"
#include "tdat/ShapeData.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "tdat/UFFDesc.H"

using std::string;
using std::vector;

static int failures = 0;

static void check(bool ok, const string& what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) failures++;
}

static void clean(Fragment& f)
{
  vector<int> all;
  UFFDesc desc;
  ForceField ff(&f, &all, &desc);
  ff.optimize(100, 0.0001, 5.0);
}

static double dihedral(Fragment& f, int i, int j, int k, int l)
{
  const double *a = f.atomRef(i)->coordinates(), *b = f.atomRef(j)->coordinates(),
               *c = f.atomRef(k)->coordinates(), *d = f.atomRef(l)->coordinates();
  double u[3], v[3], w[3], m[3], n[3];
  for (int x = 0; x < 3; x++) { u[x] = b[x]-a[x]; v[x] = c[x]-b[x]; w[x] = d[x]-c[x]; }
  for (int x = 0; x < 3; x++) {
    int y = (x+1)%3, z = (x+2)%3;
    m[x] = u[y]*v[z] - u[z]*v[y];
    n[x] = v[y]*w[z] - v[z]*w[y];
  }
  double mn = 0, vv = 0, un = 0;
  for (int x = 0; x < 3; x++) { mn += m[x]*n[x]; vv += v[x]*v[x]; un += u[x]*n[x]; }
  return atan2(sqrt(vv)*un, mn) * 180 / M_PI;
}

static int other(const TBond* b, int i)
{ return b->atom1()->index() == i ? b->atom2()->index() : b->atom1()->index(); }

//  The largest distance of a dihedral over a double (or aromatic) bond from
//  0 or 180 degrees; for ring bonds that is the twist.
//  Hydrogens bend out of the plane by some degrees in a strained ring, so they
//  have their own, wider limit.
static double worstTwist(Fragment& f, int& found, double* withH = 0)
{
  double worst = 0;
  if (withH) *withH = 0;
  found = 0;
  vector<TBond*>* bonds = f.bonds();
  for (TBond* b : *bonds) {
    if (b->order() < 1.4 || b->order() > 2.1) continue;
    int j = b->atom1()->index(), k = b->atom2()->index();
    for (TBond* p : f.atomRef(j)->bondList())
      for (TBond* q : f.atomRef(k)->bondList()) {
        int i = other(p, j), l = other(q, k);
        if (i == k || l == j || i == l) continue;
        found++;
        double t = fabs(dihedral(f, i, j, k, l));
        if (t > 90) t = 180 - t;
        if (withH && t > *withH) *withH = t;
        if (f.atomRef(i)->atomicNumber() > 1 && f.atomRef(l)->atomicNumber() > 1 &&
            t > worst) worst = t;
      }
  }
  delete bonds;
  return worst;
}

static void write(Fragment& f, const string& path)
{
  FILE* out = fopen(path.c_str(), "w");
  if (!out) return;
  fprintf(out, "%d\n\n", (int)f.numAtoms());
  for (size_t i = 0; i < f.numAtoms(); i++) {
    const double* c = f.atomRef(i)->coordinates();
    fprintf(out, "%s %.6f %.6f %.6f\n", f.atomRef(i)->atomicSymbol().c_str(),
            c[0], c[1], c[2]);
  }
  fclose(out);
}

int main(int argc, char** argv)
{
  struct Case { const char *name, *smiles; double limit; };
  // Limits: the twist an optimised molecule has, plus what UFF adds.
  const Case cases[] = {
    {"cyclohexene", "C1CCC=CC1", 12},
    {"cyclopentene", "C1CC=CC1", 8},
    {"cyclohexa-1,3-diene", "C1CC=CC=C1", 8},
    {"cis-cyclooctene", "C1CCC/C=C\\CC1", 12},
    {"norbornene", "C1CC2CC1C=C2", 12},
    {"ethene", "C=C", 5},
    {"butadiene", "C=CC=C", 5},
    {"benzene", "c1ccccc1", 5},
    {"1-pyrroline", "C1CC=NC1", 8},
    {"diazepam", "CN1C(=O)CN=C(c2ccccc2)c2cc(Cl)ccc21", 15},
  };
  char line[300];
  for (const Case& c : cases) {
    FragGraft::Mol m;
    string why;
    if (!FragGraft::smilesTo3D(c.smiles, m, why)) {
      check(false, string(c.name) + ": " + why);
      continue;
    }
    Fragment f;
    for (size_t i = 0; i < m.el.size(); i++) {
      const double p[3] = {m.xyz[i][0], m.xyz[i][1], m.xyz[i][2]};
      f.addAtom(m.el[i], p);
    }
    vector<std::pair<int, int> > pairs;
    for (const FragGraft::Bond& b : m.bonds) pairs.push_back(std::make_pair(b.a, b.b));
    BondOrderRule::Result orders = BondOrderRule::perceive(m.el, pairs);
    for (size_t i = 0; i < m.bonds.size(); i++)
      new TBond(f.atomRef(m.bonds[i].a), f.atomRef(m.bonds[i].b), orders.orders[i]);

    int n;
    double built = worstTwist(f, n);
    clean(f);
    double withH, cleaned = worstTwist(f, n, &withH);
    snprintf(line, sizeof line, "%s: built %.1f, cleaned %.1f degrees from planar"
             " (limit %.0f), with H %.1f (limit 15), %d dihedrals", c.name, built,
             cleaned, c.limit, withH, n);
    check(n > 0 && cleaned <= c.limit && withH <= 15, line);
    if (argc > 1) write(f, string(argv[1]) + "/" + c.name + ".xyz");

    //  Twist the first double bond by moving its atoms apart along the normal.
    vector<TBond*>* bonds = f.bonds();
    for (TBond* b : *bonds) {
      TAtm *a1 = b->atom1(), *a2 = b->atom2();
      if (b->order() < 1.4 || a1->bondList().size() < 2 ||
          a2->bondList().size() < 2) continue;
      const double z[3] = {0, 0, 0};
      double u[3], v[3], nrm[3], len = 0;
      TBond* side = 0;
      for (TBond* s : a1->bondList()) if (s != b) side = s;
      if (!side) continue;
      const double *p = a1->coordinates(), *q = a2->coordinates(),
                   *r = f.atomRef(other(side, a1->index()))->coordinates();
      for (int x = 0; x < 3; x++) { u[x] = q[x]-p[x]; v[x] = r[x]-p[x]; nrm[x] = z[x]; }
      for (int x = 0; x < 3; x++) {
        int y = (x+1)%3, w = (x+2)%3;
        nrm[x] = u[y]*v[w] - u[w]*v[y];
        len += nrm[x]*nrm[x];
      }
      len = sqrt(len);
      double c1[3], c2[3];
      for (int x = 0; x < 3; x++) {
        c1[x] = p[x] + 0.35*nrm[x]/len;
        c2[x] = q[x] - 0.35*nrm[x]/len;
      }
      a1->coordinates(c1);
      a2->coordinates(c2);
      break;
    }
    delete bonds;
    double bent;
    worstTwist(f, n, &bent);
    clean(f);
    clean(f);
    double restored = worstTwist(f, n, &withH);
    snprintf(line, sizeof line, "%s: twisted by %.1f degrees, after Clean %.1f, with H %.1f",
             c.name, bent, restored, withH);
    check(bent > 10 && restored <= c.limit && withH <= 15, line);
  }

  //  A carbon whose neighbours changed since its shape was set: ethane drawn,
  //  two hydrogens taken away.
  {
    Fragment f;
    const double xyz[6][3] = {{0,0,0}, {1.5,0,0}, {-0.4,1,0}, {-0.4,-0.5,0.9},
                              {1.9,-1,0}, {1.9,0.5,0.9}};
    for (int i = 0; i < 6; i++) f.addAtom(i < 2 ? "C" : "H", xyz[i]);
    new TBond(f.atomRef(0), f.atomRef(1), 2.0);
    for (int i = 2; i < 6; i++) new TBond(f.atomRef(i < 4 ? 0 : 1), f.atomRef(i), 1.0);
    f.atomRef(0)->shape(ShapeData::tetrahedral);
    f.atomRef(1)->shape(ShapeData::tetrahedral);
    clean(f);
    clean(f);
    int n;
    double t;
    worstTwist(f, n, &t);
    snprintf(line, sizeof line, "ethene from ethane: %.1f degrees after Clean", t);
    check(t <= 5, line);
  }
  printf("%s\n", failures ? "FAILED" : "PASSED");
  return failures ? 1 : 0;
}
