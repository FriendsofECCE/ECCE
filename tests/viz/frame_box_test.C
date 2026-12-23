// #1181: the box of an MD run around a structure without a cell.  GTStepCmd
// draws it per frame and changes nothing else: no lattice, no copies, no moves.
#include <cmath>
#include <iostream>
#include <string>
#include <vector>
#include "inv/SoDB.H"
#include "inv/nodekits/SoNodeKit.H"
#include "inv/SoInteraction.H"
#include "inv/nodes/SoSwitch.H"
#include "wxviz/SGSelection.H"
#include "inv/ChemKit/ChemInit.H"
#include "dsm/IPropCalculation.H"
#include "tdat/LatticeDef.H"
#include "dsm/PropFactory.H"
#include "tdat/PropTSVecTable.H"
#include "viz/NodesInit.H"
#include "viz/AtomNodesInit.H"
#include "viz/GTStepCmd.H"
#include "viz/ShowFragCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "viz/SGLattice.H"
using std::string;
using std::vector;

static int failures = 0;
static void check(bool good, const string& what)
{
  std::cout << (good ? "ok   " : "FAIL ") << what << std::endl;
  if (!good) failures++;
}

namespace {
class Run : public IPropCalculation {
public:
  PropTSVecTable *trace, *cells;
  TProperty* getProperty(const string& name) {
    return name == "GEOMTRACE" ? trace : name == "LATTICEVEC" ? cells : 0;
  }
  vector<string> propertyNames(void) { return vector<string>(); }
  TProperty* updateProperty(const string&, const string&) { return 0; }
  bool putProperty(TProperty*) { return false; }
  bool deleteProperties(void) { return false; }
  void flushPropertyCache(void) { }
  bool fragment(Fragment*) { return false; }
  Fragment* fragment() const { return 0; }
  bool getFragment(Fragment&) { return false; }
  Fragment* getFragmentStep(int) { return 0; }
  Fragment* getFragmentStep(int, PropertyDoc&) { return 0; }
  bool getFragmentStep(Fragment*, int) { return false; }
  long getFragmentModifiedDate() const { return 0; }
  EcceURL getURL() const { return EcceURL(); }
  bool isReadOnly() const { return true; }
  bool promptBeforeSave(Fragment*, string&, string&) { return false; }
};
}

static SGContainer *scene;

static void show(Run& run, int step)
{
  GTStepCmd cmd("Trace Step", scene, &run);
  cmd.getParameter("Index")->setInteger(step);
  cmd.execute();
}

static bool shown()
{
  return ((SoSwitch*)scene->findNode("latticeswitch"))->whichChild.getValue() == SO_SWITCH_ALL;
}

// Whether the lines drawn span (0,0,0) to (x,y,z).
static bool drawn(double x, double y, double z)
{
  double lo[3], hi[3];
  const double want[3] = {x, y, z};
  if (!((SGLattice*)scene->findNode("lattice"))->drawnBounds(lo, hi)) return false;
  for (int k = 0; k < 3; k++)
    if (std::fabs(lo[k]) > 1e-4 || std::fabs(hi[k] - want[k]) > 1e-4) return false;
  return true;
}

static bool drawnNothing()
{
  double lo[3], hi[3];
  return !((SGLattice*)scene->findNode("lattice"))->drawnBounds(lo, hi);
}

int main()
{
  SoDB::init();
  SoNodeKit::init();
  SoInteraction::init();
  ChemInit::initClasses();
  SGSelection::initClass();
  NodesInit::initClasses();
  AtomNodesInit::initClasses();
  SGFragment::initClass();
  SGContainer::initClass();
  scene = new SGContainer;
  scene->ref();
  SGFragment *frag = scene->getFragment();
  frag->clear();
  const double at[3] = {1.0, 1.0, 1.0};
  frag->addAtom("Ar", at);

  // One atom became two; the box shrinks, and an atom is outside it.
  Run run;
  run.trace = dynamic_cast<PropTSVecTable*>(PropFactory::getProperty("GEOMTRACE"));
  run.cells = dynamic_cast<PropTSVecTable*>(PropFactory::getProperty("LATTICEVEC"));
  if (!run.trace || !run.cells) {
    check(false, "the properties are known (ECCE_HOME)");
    return 1;
  }
  const double edge[3] = {20.0, 19.0, 18.0};
  for (double a : edge) {
    vector<double> xyz = {1.0, 1.0, 1.0, a + 0.5, 9.0, 9.0};
    vector<double> cell = {a, 0.0, 0.0, 0.0, a + 1, 0.0, 0.0, 0.0, a + 2};
    run.trace->appendTable(2, 3, xyz);
    run.cells->appendTable(3, 3, cell);
  }
  const vector<string> atoms = {"1-Ar", "2-Ar"}, columns = {"X", "Y", "Z"}, steps = {"1", "2", "3"};
  run.trace->labels(&atoms, &columns, &steps);

  check(!shown() && !scene->frameBox(), "no box before the trace");
  for (int step : {0, 2, 0}) {
    show(run, step);
    const string name = "frame " + std::to_string(step) + ": ";
    check(shown() && drawn(edge[step], edge[step] + 1, edge[step] + 2), name + "its box is drawn from the origin");
    check(!frag->getLattice() && frag->numAtoms() == 2, name + "two atoms and no lattice");
    check(std::fabs(frag->atomRef(1)->coordinates()[0] - edge[step] - 0.5) < 1e-6,
          name + "the atom outside the box stays there");
  }

  SoSwitch *sw = (SoSwitch*)scene->findNode("latticeswitch");
  sw->whichChild.setValue(SO_SWITCH_NONE);
  show(run, 1);
  check(!shown(), "switched off, the next frame does not show it");
  sw->whichChild.setValue(SO_SWITCH_ALL);
  scene->touchLattice();
  check(drawn(19, 20, 21), "switched on again, it is the box of the frame");

  ShowFragCmd back("Load", scene, &run);
  back.getParameter("index")->setInteger(-1);
  back.execute();
  check(!shown() && !scene->frameBox() && drawnNothing(), "it goes with the frame");

  PropTSVecTable *cells = run.cells;
  run.cells = 0;
  show(run, 0);
  check(!shown() && drawnNothing(), "results without boxes show none");

  // A structure with a cell: as before, the lattice follows the frames.
  run.cells = cells;
  LatticeDef *lattice = new LatticeDef(5., 5., 5., 90., 90., 90.);
  lattice->setCentering(false);
  frag->setLattice(lattice);
  show(run, 2);
  double a, b, c, al, be, ga;
  frag->getLattice()->getLattice(a, b, c, al, be, ga);
  check(!scene->frameBox() && !shown() && drawn(18, 19, 20) && std::fabs(a - 18) < 1e-6,
        "a structure with a cell keeps its own, and its switch");
  return failures != 0;
}
