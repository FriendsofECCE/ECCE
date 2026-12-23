//  The last frame of a LAMMPS run as a cluster (#1193): the box of the last
//  LATTICEVEC record (Angstrom, as lammps.geomtrace writes it) and the
//  coordinates of the last frame go through the same cut as a GROMACS run's.
//  No arguments.
#include <cstdio>
#include <string>
#include <vector>

#include "dsm/GromacsCalc.H"
#include "dsm/MdTrace.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"

using std::string;

static int failures = 0;
static void check(const char *what, bool ok, const string& detail = "")
{
  std::printf("%s  %s %s\n", ok ? "ok  " : "FAIL", what, detail.c_str());
  if (!ok) failures++;
}

int main()
{
  // Three waters in a 30 A box, as the last dump frame holds them: unwrapped
  // coordinates, the third molecule across the +x face.
  const char *sym[9] = {"O","H","H","O","H","H","O","H","H"};
  const double xyz[9][3] = {
    {15.0,15.0,15.0},{15.96,15.0,15.0},{14.64,15.93,15.0},
    {18.0,15.0,15.0},{18.96,15.0,15.0},{17.64,15.93,15.0},
    {29.8,5.0,5.0},{30.76,5.0,5.0},{29.44,5.93,5.0}};
  Fragment frag;
  for (int i = 0; i < 9; i++) frag.addAtom(sym[i], xyz[i]);
  frag.addCovalentBonds();

  std::vector<double> v(9, 0.0);
  v[0] = v[4] = v[8] = 30.0;
  LatticeDef *box = MdTrace::boxFromVectors(v);
  check("nine numbers make a box", box != 0);
  check("fewer than nine make none", MdTrace::boxFromVectors(std::vector<double>(6, 1.0)) == 0);
  string why;
  check("without the box the cut is refused",
        !GromacsCalc::clusterFragment(frag, 1, 2.0, why) && !why.empty(), why);
  frag.setLattice(box);
  Fragment *one = GromacsCalc::clusterFragment(frag, 1, 2.0, why);
  check("a radius of 2 A round the first oxygen gives one water",
        one && one->numAtoms() == 3, why);
  delete one;
  Fragment *two = GromacsCalc::clusterFragment(frag, 1, 3.5, why);
  check("whole molecules: reaching one atom of the second takes all of it",
        two && two->numAtoms() == 6, why);
  delete two;
  Fragment *wrapped = GromacsCalc::clusterFragment(frag, 7, 2.0, why);
  check("a molecule across the box face comes out whole",
        wrapped && wrapped->numAtoms() == 3, why);
  delete wrapped;
  std::puts(failures ? "FAILED" : "PASSED");
  return failures ? 1 : 0;
}
