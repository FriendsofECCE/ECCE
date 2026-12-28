// The last frame of a cell optimisation is drawn and copied in the cell of
// that step, not in the input cell (#699): the cell numbers of a step reach
// the structure's own lattice.
#include <cmath>
#include <cstdio>
#include "util/Filesystem.H"
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "dsm/EDSIFactory.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/MdTrace.H"
#include "dsm/PropertyTask.H"
#include "dsm/PropFactory.H"
#include "dsm/Resource.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/PropTSVecTable.H"
#include "util/EcceURL.H"

static int failures = 0;
static void check(const char *what, bool ok)
{
  std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

//  A task with `frames` structures and `boxes` cells of 10, 11, 12 ... Angstrom:
//  the edge of the last frame's box, the first atom's x (the frame's number) or
//  -1 without a frame.
static double edgeOfLastFrame(const std::string& from, int frames, int boxes, int atoms, double& x)
{
  namespace fs = ecce::fs;
  const fs::path to = fs::absolute("step_cell_task_" + std::to_string(frames) + std::to_string(boxes) + std::to_string(atoms));
  fs::remove_all(to);
  fs::copy(from, to, fs::copy_options::recursive);
  auto write = [&to](const char *key, int n, int rows, auto value) {
    std::ofstream f(to / "Props" / key);
    f << "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\" ?>\n<tsvectable columnLabel=\"Atom\" columnLabels=\"X Y Z\" "
         "columns=\"3\" name=\"" << key << "\" rowLabel=\"Geometry Step\" rows=\"" << rows
      << "\" units=\"Angstrom\" vectorLabel=\"Coordinate\" vectors=\"1\">\n";
    for (int s = 0; s < n; s++) {
      f << "  <step number=\"" << s + 1 << "\">";
      for (int i = 0; i < 3 * rows; i++) f << value(s, i) << " ";
      f << "</step>\n";
    }
    f << "</tsvectable>\n";
  };
  write("GEOMTRACE", frames, atoms, [](int s, int i) { return i == 0 ? s + 1.0 : 0.1 * i; });
  write("LATTICEVEC", boxes, 3, [](int s, int i) { return i % 4 == 0 ? 10.0 + s : 0.0; });
  PropertyTask *task = dynamic_cast<PropertyTask*>(EDSIFactory::getResource(EcceURL("file://" + to.string())));
  std::unique_ptr<Fragment> f(MdTrace::lastFrame(task));
  x = -1;
  if (!f || !f->getLattice()) return -1;
  x = f->atomRef(0)->coordinates()[0];
  double a, b, c, al, be, ga;
  f->getLattice()->getLattice(a, b, c, al, be, ga);
  return a;
}

int main(int argc, char **argv)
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
  // "Duplicate with Final Geometry": the frame's cell also when fewer were stored
  // than frames, and for a molecule the run put in a box.
  std::unique_ptr<TProperty> stored(PropFactory::getProperty("LATTICEVEC"));
  if (PropTSVecTable *cells = dynamic_cast<PropTSVecTable*>(stored.get())) {
    check("no stored cell, none given", !MdTrace::putInCellOfStep(&molecule, cells, 2) && !molecule.getLattice());
    cells->appendTable(3, 3, input);
    cells->appendTable(3, 3, last);
    frag.setLattice(MdTrace::boxFromVectors(input));
    for (Fragment *f : {&frag, &molecule}) {
      check("the nearest cell is given", MdTrace::putInCellOfStep(f, cells, 2) && f->getLattice());
      if (!f->getLattice()) continue;
      f->getLattice()->getLattice(a, b, c, al, be, ga);
      check("it is the last one", std::fabs(a - 10.8) < 1e-6 && std::fabs(c - 11.5) < 1e-6);
    }
    std::vector<double> flat(9, 0.0);
    cells->appendTable(3, 3, flat);
    check("a cell without volume is none", !MdTrace::putInCellOfStep(&frag, cells, 2));
  } else check("the property is known", false);
  check("eight numbers are no cell", !MdTrace::assignCell(&frag, std::vector<double>(8, 1.0)));
  if (argc > 1) {
    EDSIServerCentral central;
    const std::string task = std::string(argv[1]) + "/tests/tdat/fukui-fixtures/h2co";
    double x;
    check("the last frame in its box", std::fabs(edgeOfLastFrame(task, 3, 3, 4, x) - 12) < 1e-6 && std::fabs(x - 3) < 1e-6);
    check("more boxes than frames: the box of the frame", std::fabs(edgeOfLastFrame(task, 2, 3, 4, x) - 11) < 1e-6 && std::fabs(x - 2) < 1e-6);
    check("one box for the whole run", std::fabs(edgeOfLastFrame(task, 3, 1, 4, x) - 10) < 1e-6 && std::fabs(x - 3) < 1e-6);
    check("frames of another structure give none", edgeOfLastFrame(task, 2, 3, 5, x) < 0);
  }
  std::puts(failures ? "FAILED" : "PASSED");
  return failures ? 1 : 0;
}
