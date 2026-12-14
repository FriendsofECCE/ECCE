// Fragment::openBondsText: where a structure's open bonds are (#1443).
#include "tdat/Fragment.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "tdat/Residue.H"
#include <cstdio>
#include <string>

static int fails = 0;
static void check(bool ok, const std::string& what, const std::string& got)
{
  printf("%s %s: %s\n", ok ? "ok  " : "FAIL", what.c_str(), got.c_str());
  if (!ok) fails++;
}

// A heavy atom of residue `res` with `nubs` open bonds.
static void site(Fragment& f, const char* sym, const char* name, Residue* res,
                 int nubs, double x)
{
  double xyz[3] = {x, 0, 0};
  f.addAtom(sym, xyz);
  TAtm* a = f.atomRef(f.numAtoms() - 1);
  a->atomName(name);
  if (res) a->atomResidue(res);
  for (int i = 0; i < nubs; i++) {
    double n[3] = {x, 0.5 * (i + 1), 0};
    f.addAtom("Nub", n);
    TAtm* nub = f.atomRef(f.numAtoms() - 1);
    if (res) nub->atomResidue(res);
    new TBond(a, nub, 1.0);
  }
}

int main()
{
  Fragment none;
  double o[3] = {0, 0, 0};
  none.addAtom("O", o);
  check(none.openBondsText() == "", "no nubs, no text", none.openBondsText());

  Fragment f;
  Residue* w1 = new Residue("HOH", 401);
  Residue* w2 = new Residue("HOH", 402);
  Residue* lys = new Residue("LYS", 23);
  f.addResidue(w1);
  f.addResidue(w2);
  f.addResidue(lys);
  site(f, "O", "O", w1, 2, 0);
  site(f, "O", "O", w2, 2, 4);
  site(f, "N", "NZ", lys, 1, 8);
  check(f.numNubs() == 5, "five nubs", std::to_string(f.numNubs()));
  std::string t = f.openBondsText();
  check(t == "5 open bonds (on HOH 401, HOH 402, LYS 23 NZ)",
        "water by residue, other atoms with their name", t);

  Fragment g;
  site(g, "C", "C", 0, 1, 0);
  site(g, "C", "C", 0, 1, 4);
  t = g.openBondsText();
  check(t == "2 open bonds (on C1, C3)", "no residue: element and index", t);

  Fragment h;
  for (int i = 0; i < 7; i++) site(h, "C", "C", 0, 1, 4.0 * i);
  t = h.openBondsText(5);
  check(t.find("and 2 more") != std::string::npos &&
        t.find("7 open bonds") == 0, "long lists are cut", t);
  return fails ? 1 : 0;
}
