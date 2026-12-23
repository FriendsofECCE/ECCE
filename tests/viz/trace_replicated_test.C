// #1430: a geometry trace on a replicated cell.  Each step cuts the block back
// to one cell, puts the frame on it and replicates again; the bond list used
// for drawing must never name an atom that was cut off (it wrote past the end
// of SGContainer::touchChemDisplay's per-atom array).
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
#include "viz/PBCReplicateCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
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

// Bonds of the drawing list with an end outside the fragment.
static int strayBonds(SGFragment *frag)
{
  int stray = 0;
  const int atoms = frag->numAtoms();
  for (int k = 0; k < (int)frag->numBonds(); k++) {
    const int from = frag->getBondFrom(k), to = frag->getBondTo(k);
    if (from < 0 || from >= atoms || to < 0 || to >= atoms) stray++;
  }
  return stray;
}

static void replicate(int n, double a)
{
  PBCReplicateCmd cmd("Replicate", scene, scene->getFragment());
  const char *axes[3] = {"axis1", "axis2", "axis3"};
  const char *parts[3][3] = {{"x1","y1","z1"}, {"x2","y2","z2"}, {"x3","y3","z3"}};
  for (int i = 0; i < 3; i++) {
    cmd.getParameter(axes[i])->setInteger(n);
    for (int j = 0; j < 3; j++)
      cmd.getParameter(parts[i][j])->setDouble(i == j ? a : 0.0);
  }
  cmd.execute();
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

  // Rock salt: 8 atoms in the cell, 216 in the 3 x 3 x 3 block, so the last
  // bonds of the block lie far outside an array for one cell.
  const double edge[3] = {3.80, 3.78, 3.76};
  vector<double> sites;
  for (int i = 0; i < 2; i++)
    for (int j = 0; j < 2; j++)
      for (int k = 0; k < 2; k++) {
        const double at[3] = {i * edge[0] / 2, j * edge[0] / 2, k * edge[0] / 2};
        frag->addAtom((i + j + k) % 2 ? "O" : "Ni", at);
        for (double x : at) sites.push_back(x / edge[0]);
      }
  frag->renumberAtoms();
  LatticeDef *cell = new LatticeDef(edge[0], edge[0], edge[0], 90., 90., 90.);
  frag->setLattice(cell);
  frag->addCovalentBonds();
  frag->touchNumbers();
  scene->touchChemDisplay();
  const int cellBonds = frag->numBonds();
  check(cellBonds > 0, "the cell has bonds");

  Run run;
  run.trace = dynamic_cast<PropTSVecTable*>(PropFactory::getProperty("GEOMTRACE"));
  run.cells = dynamic_cast<PropTSVecTable*>(PropFactory::getProperty("LATTICEVEC"));
  if (!run.trace || !run.cells) {
    check(false, "the properties are known (ECCE_HOME)");
    return 1;
  }
  for (double a : edge) {
    vector<double> xyz;
    for (double s : sites) xyz.push_back(s * a);
    run.trace->appendTable(8, 3, xyz);
    run.cells->appendTable(3, 3, {a, 0., 0., 0., a, 0., 0., 0., a});
  }

  replicate(3, edge[0]);
  check(frag->numAtoms() == 216, "3 x 3 x 3 cells are 216 atoms");
  for (int step = 0; step < 3; step++) {
    const string at = " (step " + std::to_string(step) + ")";
    // As GeomTracePropertyPanel::processStep and PBC::replicate do.
    if (step == 1) frag->resizeToUnitCell();
    else frag->resize(8);
    const int stray = strayBonds(frag);
    check(frag->numAtoms() == 8, "cut back to one cell" + at);
    check(stray == 0, std::to_string(stray) + " bonds of atoms that were cut off" + at);
    show(run, step);
    check((int)frag->numBonds() == cellBonds, "the bonds of one cell are drawn" + at);
    replicate(3, edge[step]);
    check(frag->numAtoms() == 216 && strayBonds(frag) == 0, "replicated again" + at);
  }
  std::cout << (failures ? "FAILED" : "all passed") << std::endl;
  return failures ? 1 : 0;
}
