// Fragment::covalentRadii() (#1333): one covalent radius per atom, in order.
#include "tdat/Fragment.H"
#include "tdat/TAtm.H"
#include "tdat/TPerTab.H"
#include <cmath>
#include <cstdio>

int main()
{
  const char* sym[3] = {"O", "H", "H"};
  const double xyz[3][3] = {{0,0,0.1173}, {0,0.7572,-0.4692}, {0,-0.7572,-0.4692}};
  Fragment f;
  for (int i = 0; i < 3; i++) f.addAtom(new TAtm(sym[i], xyz[i]));

  TPerTab tpt;
  double* r = f.covalentRadii();
  int fails = 0;
  for (int i = 0; i < 3; i++) {
    double want = tpt.covalentRadius(tpt.atomicNumber(sym[i]));
    bool ok = fabs(r[i] - want) < 1e-9;
    printf("%s atom %d (%s): %g, covalent %g\n", ok ? "ok  " : "FAIL", i,
           sym[i], r[i], want);
    if (!ok) fails++;
  }
  double vdw = tpt.vwr(tpt.atomicNumber("O"));
  bool differs = fabs(r[0] - vdw) > 1e-9;
  printf("%s O is not the van der Waals radius (%g)\n",
         differs ? "ok  " : "FAIL", vdw);
  if (!differs) fails++;
  delete[] r;
  return fails ? 1 : 0;
}
