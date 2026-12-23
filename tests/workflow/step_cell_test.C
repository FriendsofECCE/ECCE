// The last frame of a cell optimisation is drawn and copied in the cell of
// that step, not in the input cell (#699): the cell numbers of a step reach
// the structure's own lattice.
#include <cmath>
#include <cstdio>
#include <vector>

#include "dsm/MdTrace.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"

static int failures = 0;
static void check(const char *what, bool ok)
{
  std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

int main()
{
  Fragment frag;
  const double x[3] = {0, 0, 0};
  frag.addAtom("Si", x);
  std::vector<double> input(9, 0.0);
  input[0] = input[4] = input[8] = 10.0;
  frag.setLattice(MdTrace::boxFromVectors(input));

  std::vector<double> last(9, 0.0);
  last[0] = 10.8; last[4] = 10.8; last[8] = 11.5;
  check("a step's cell is assigned", MdTrace::assignCell(&frag, last));
  double a, b, c, al, be, ga;
  frag.getLattice()->getLattice(a, b, c, al, be, ga);
  check("the lengths are those of the last step",
        std::fabs(a - 10.8) < 1e-6 && std::fabs(b - 10.8) < 1e-6 && std::fabs(c - 11.5) < 1e-6);
  Fragment molecule;
  check("a molecule has no cell to give", !MdTrace::assignCell(&molecule, last));
  check("eight numbers are no cell", !MdTrace::assignCell(&frag, std::vector<double>(8, 1.0)));
  std::puts(failures ? "FAILED" : "PASSED");
  return failures ? 1 : 0;
}
