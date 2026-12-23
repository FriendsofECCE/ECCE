//  The cluster cut between a GROMACS step and the next step (#1193): whole
//  molecules around one atom, a molecule the box wraps kept in one piece,
//  refusals with a sentence.  No arguments.
#include <cstdio>
#include <sstream>
#include <string>

#include "dsm/GromacsCalc.H"
#include "tdat/Fragment.H"

using std::string;

static int failures = 0;
static void check(const char *what, bool ok, const string& detail = "")
{
  std::printf("%s  %s %s\n", ok ? "ok  " : "FAIL", what, detail.c_str());
  if (!ok) failures++;
}

// Three waters in a 3 nm box (.gro, nm): A at the centre, B 0.3 nm away,
// C far away and wrapped over the box face (O at 2.95, H beyond the face).
static const char *kGro =
"three waters\n"
"    9\n"
"    1SOL     OW    1   1.500   1.500   1.500\n"
"    1SOL    HW1    2   1.596   1.500   1.500\n"
"    1SOL    HW2    3   1.464   1.593   1.500\n"
"    2SOL     OW    4   1.800   1.500   1.500\n"
"    2SOL    HW1    5   1.896   1.500   1.500\n"
"    2SOL    HW2    6   1.764   1.593   1.500\n"
"    3SOL     OW    7   2.980   0.500   0.500\n"
"    3SOL    HW1    8   0.076   0.500   0.500\n"
"    3SOL    HW2    9   2.944   0.593   0.500\n"
"   3.00000   3.00000   3.00000\n";

int main()
{
  Fragment frag;
  std::istringstream in(kGro);
  if (!frag.restoreGRO(in, true)) { std::puts("FAIL  .gro not read"); return 1; }
  string why;
  Fragment *small = GromacsCalc::clusterFragment(frag, 1, 2.0, why);
  check("a radius of 2 A around the first oxygen gives one water",
        small && small->numAtoms() == 3, why);
  delete small;
  // The oxygen of B is 3 A away; one atom of B within 3.5 A takes all of B.
  Fragment *two = GromacsCalc::clusterFragment(frag, 1, 3.5, why);
  check("whole molecules: a radius that reaches one atom of B takes B",
        two && two->numAtoms() == 6, why);
  delete two;
  // Atom 7 sits at the box face: its molecule is wrapped.
  Fragment *wrapped = GromacsCalc::clusterFragment(frag, 7, 2.0, why);
  bool whole = wrapped && wrapped->numAtoms() == 3;
  if (whole) {
    double d = 0;
    const double *a = wrapped->atomRef(0)->coordinates();
    const double *b = wrapped->atomRef(1)->coordinates();
    for (int k = 0; k < 3; k++) d += (a[k] - b[k]) * (a[k] - b[k]);
    whole = d < 1.5 * 1.5;
  }
  check("a molecule wrapped by the box comes out in one piece", whole, why);
  delete wrapped;
  why.clear();
  check("an atom that is not there is refused with a sentence",
        !GromacsCalc::clusterFragment(frag, 10, 3.0, why) && !why.empty(), why);
  why.clear();
  check("a radius of 0 is refused",
        !GromacsCalc::clusterFragment(frag, 1, 0.0, why) && !why.empty(), why);
  Fragment nobox;
  std::istringstream in2("x\n    1\n    1SOL     OW    1   1.500   1.500   1.500\n   0.0 0.0 0.0\n");
  nobox.restoreGRO(in2, true);
  why.clear();
  check("a structure without a box is refused",
        !GromacsCalc::clusterFragment(nobox, 1, 3.0, why) && !why.empty(), why);
  std::puts(failures ? "FAILED" : "PASSED");
  return failures ? 1 : 0;
}
