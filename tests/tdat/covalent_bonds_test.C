//  Fragment::addCovalentBonds: H2, Li2 and LiH are drawn with a bond, while
//  contacts between hydrogens, ions and structures with a lattice are not.
//  argv[1] is data/client/examples: a stored H2 must have the bond too.
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"

static int failures = 0;

struct At { const char* el; double x, y, z; };

static void add(Fragment& frag, const std::vector<At>& atoms)
{
  for (const At& a : atoms) {
    double xyz[3] = {a.x, a.y, a.z};
    frag.addAtom(a.el, xyz);
  }
}

static void expect(const std::string& what, Fragment& frag, int want)
{
  frag.addCovalentBonds();
  frag.addCovalentBonds();  // a second call adds nothing
  const int got = (int)frag.numBonds();
  const bool ok = got == want;
  printf("%s %s: %d bond(s), expected %d\n", ok ? "ok  " : "FAIL",
         what.c_str(), got, want);
  if (!ok) ++failures;
}

static void expect(const std::string& what, const std::vector<At>& atoms,
                   int want)
{
  Fragment frag;
  add(frag, atoms);
  expect(what, frag, want);
}

static void pair(const char* a, const char* b, double r, int want)
{
  char what[64];
  std::snprintf(what, sizeof what, "%s-%s at %.3f A", a, b, r);
  expect(what, {{a, 0, 0, 0}, {b, 0, 0, r}}, want);
}

static void periodic(const char* a, const char* b, double r)
{
  Fragment frag;
  add(frag, {{a, 0, 0, 0}, {b, 0, 0, r}});
  LatticeDef* cell = new LatticeDef(8., 8., 8., 90., 90., 90.);
  frag.setLattice(cell);
  expect(std::string(a) + "-" + b + " in a cell", frag, 0);
}

int main(int argc, char** argv)
{
  pair("H", "H", 0.743, 1);
  pair("H", "H", 0.3, 1);
  pair("H", "H", 1.057, 0);  // H2+
  pair("H", "H", 2.0, 0);
  pair("Li", "Li", 2.73, 1);
  pair("Li", "Li", 4.0, 0);
  pair("Li", "H", 1.603, 1);
  pair("H", "Li", 1.603, 1);
  pair("Li", "H", 3.0, 0);
  pair("Na", "H", 1.89, 1);
  pair("Na", "Cl", 2.386, 0);
  pair("Li", "F", 1.587, 0);
  pair("H", "F", 0.92, 1);
  pair("He", "He", 3.0, 0);
  periodic("H", "H", 0.743);
  periodic("Li", "Li", 2.73);

  expect("H3+", {{"H", 0, 0, 0}, {"H", 0.873, 0, 0}, {"H", 0.4365, 0.756, 0}},
         0);
  expect("H + H2 transition state",
         {{"H", 0, 0, 0}, {"H", 0, 0, 0.93}, {"H", 0, 0, 1.86}}, 0);
  expect("two H2", {{"H", 0, 0, 0}, {"H", 0, 0, 0.74},
                    {"H", 3, 0, 0}, {"H", 3, 0, 0.74}}, 2);
  // The hydrogens of two waters pushed together, 0.8 A apart.
  expect("H...H contact of two waters",
         {{"O", 0, 0, 0}, {"H", 0.96, 0, 0}, {"H", -0.24, 0.93, 0},
          {"O", 2.72, 0, 0}, {"H", 1.76, 0, 0}, {"H", 2.96, 0.93, 0}}, 4);
  // CH4 + H: the hydrogen on its way belongs to the carbon by distance.
  expect("hydrogen between a carbon and a hydrogen",
         {{"C", 0, 0, 0}, {"H", 0, 0, 1.2}, {"H", 0, 0, 2.05}}, 1);
  expect("H2 beside water",
         {{"O", 0, 0, 0}, {"H", 0.96, 0, 0}, {"H", -0.24, 0.93, 0},
          {"H", 0, 0, 3}, {"H", 0, 0, 3.74}}, 3);
  expect("Li4", {{"Li", 0, 0, 0}, {"Li", 2.7, 0, 0}, {"Li", 0, 2.7, 0},
                 {"Li", 2.7, 2.7, 0}}, 0);

  if (argc > 1) {
    const std::string file = std::string(argv[1]) +
        "/genchem/molecular-orbitals-of-diatomics/ecceqm-H2/stored/H2/"
        "Parameters/chemsys.mvm";
    std::ifstream in(file.c_str());
    Fragment frag;
    const bool read = in && frag.restoreMVM(in);
    const bool ok = read && frag.numBonds() == 1;
    printf("%s the stored H2 example has its bond\n", ok ? "ok  " : "FAIL");
    if (!ok) ++failures;
  }
  printf("%d failure(s)\n", failures);
  return failures ? 1 : 0;
}
