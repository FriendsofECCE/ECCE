// The numbers behind the viewer's surfaces, planes and edits: densities of an
// unrestricted run, the grid a request gets, a refused compute, the unit of a
// plane spacing, residues of added atoms, occupancies and a frame's cell.
//
//     viewer_numbers_test SOURCE_DIR
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include "inv/SoDB.H"
#include "inv/nodekits/SoNodeKit.H"
#include "inv/SoInteraction.H"
#include "wxviz/SGSelection.H"
#include "inv/ChemKit/ChemInit.H"
#include "dsm/EDSIFactory.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/IPropCalculation.H"
#include "dsm/PropertyTask.H"
#include "dsm/PropFactory.H"
#include "dsm/Resource.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/PropTSVecTable.H"
#include "tdat/Residue.H"
#include "tdat/SingleGrid.H"
#include "tdat/TAtm.H"
#include "util/EcceURL.H"
#include "viz/AddAtomsCmd.H"
#include "viz/AtomNodesInit.H"
#include "viz/ComputeMoCmd.H"
#include "viz/GTStepCmd.H"
#include "viz/LatticePlanes.H"
#include "viz/NodesInit.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "viz/WaterShellCmd.H"
using std::string;
using std::vector;
namespace fs = std::filesystem;

static int failures = 0;
static void check(bool good, const string& what)
{
  std::cout << (good ? "ok   " : "FAIL ") << what << std::endl;
  if (!good) failures++;
}

static SGContainer *scene;

// A stored calculation, copied so that the test can change its files.
static fs::path stored(const string& from, const string& name)
{
  const fs::path to = fs::absolute("viewer_numbers_" + name);
  fs::remove_all(to);
  fs::copy(from, to, fs::copy_options::recursive);
  return to;
}

static PropertyTask* opened(const fs::path& at)
{
  return dynamic_cast<PropertyTask*>(EDSIFactory::getResource(EcceURL("file://" + at.string())));
}

// Coefficients with one 1 each: orbital 1 is basis function `function`.
static void oneFunctionOrbitals(const fs::path& calc, const char *key, int function, int size)
{
  std::ofstream f(calc / "Props" / key);
  f << "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\" ?>\n"
       "<table columnLabel=\"Basis Function\" columns=\"" << size << "\" name=\"" << key
    << "\" rowLabel=\"Basis Function\" rows=\"" << size << "\" units=\"NA\">";
  for (int r = 0; r < size; r++)
    for (int c = 0; c < size; c++) f << (c == (r + function) % size ? 1 : 0) << " ";
  f << "</table>\n";
}

static void occupations(const fs::path& calc, const char *key, int size)
{
  std::ofstream f(calc / "Props" / key);
  f << "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\" ?>\n<vector name=\"" << key
    << "\" rowLabel=\"Basis Function\" rows=\"" << size << "\" units=\"electrons\">1";
  for (int r = 1; r < size; r++) f << " 0";
  f << "</vector>\n";
}

struct Result { bool ok, failed; string why; SingleGrid *grid; vector<float> values; };

static Result compute(PropertyTask *calc, const string& type, const string& spin,
                      int nx, int ny, int nz, double half = 2.0)
{
  ComputeMoCmd mo("Compute Mo", scene, calc, 0);
  mo.getParameter("FieldType")->setString(type);
  mo.getParameter("CoefCutoff")->setDouble(0.0);
  mo.getParameter("SelectedMO")->setInteger(1);
  mo.getParameter("Type")->setString(spin);
  mo.getParameter("Code")->setString("ECCE-QM");
  const char *axis[3] = {"X", "Y", "Z"};
  const int n[3] = {nx, ny, nz};
  for (int k = 0; k < 3; k++) {
    mo.getParameter(string("res") + axis[k])->setInteger(n[k]);
    mo.getParameter(string("from") + axis[k])->setDouble(-half);
    mo.getParameter(string("to") + axis[k])->setDouble(half);
  }
  Result r;
  r.ok = mo.execute();
  r.failed = mo.getParameter("FieldFailed")->getInteger() != 0;
  r.why = mo.getParameter("FieldComplaint")->getString();
  r.grid = scene->getCurrentGrid();
  if (r.grid && r.grid->fieldData())
    r.values.assign(r.grid->fieldData(), r.grid->fieldData() + r.grid->gridSize());
  return r;
}

static bool sized(const Result& r, int nx, int ny, int nz)
{
  const int *d = r.grid ? r.grid->dimensions() : 0;
  return d && d[0] == nx && d[1] == ny && d[2] == nz;
}

static void surfaces(const string& source)
{
  setenv("ECCE_SURFACE_PROPS", "1", 1);   // the walk over the stored basis
  setenv("ECCE_NCI_SPACING", "1.0", 1);   // no refinement past the request
  const string h = source + "/tests/builder/difference-fixtures/h2-a";
  const int size = 14;
  const fs::path at = stored(h, "uhf");
  oneFunctionOrbitals(at, "MO", 0, size);
  oneFunctionOrbitals(at, "MOBETA", 1, size);
  occupations(at, "ORBOCC", size);
  occupations(at, "ORBOCCBETA", size);
  PropertyTask *calc = opened(at);
  std::unique_ptr<Fragment> f(calc ? calc->fragment() : 0);
  if (!f) { check(false, "the stored hydrogen atom is read"); return; }
  (Fragment&)*scene->getFragment() = *f;

  const Result a = compute(calc, "MO", "alpha", 12, 12, 12);
  const Result b = compute(calc, "MO", "beta", 12, 12, 12);
  const Result total = compute(calc, "Density", "alpha", 12, 12, 12);
  const Result spin = compute(calc, "Spin Density", "alpha", 12, 12, 12);
  check(a.values.size() == 1728 && b.values.size() == 1728 && total.values.size() == 1728 &&
        spin.values.size() == 1728, "two orbitals and two densities");
  if (a.values.size() == b.values.size() && b.values.size() == total.values.size() &&
      total.values.size() == spin.values.size()) {
    double offTotal = 0, offSpin = 0, most = 0;
    for (size_t i = 0; i < a.values.size(); i++) {
      const double aa = a.values[i]*a.values[i], bb = b.values[i]*b.values[i];
      most = std::max(most, bb);
      offTotal = std::max(offTotal, std::fabs(total.values[i] - aa - bb));
      offSpin = std::max(offSpin, std::fabs(spin.values[i] - aa + bb));
    }
    check(most > 1e-3, "the beta orbital is not zero");
    check(offTotal < 1e-5, "total density = alpha + beta, worst " + std::to_string(offTotal));
    check(offSpin < 1e-5, "spin density = alpha - beta, worst " + std::to_string(offSpin));
  }

  for (const char *type : {"MO", "Density", ELF_FIELD_TYPE}) {
    const Result first = compute(calc, type, "alpha", 10, 15, 20);
    check(first.ok && sized(first, 10, 15, 20), string(type) + ": 10 x 15 x 20");
    const Result again = compute(calc, type, "alpha", 10, 15, 20);
    check(again.ok && again.grid == first.grid, string(type) + ": asked again, the same grid");
    const Result turned = compute(calc, type, "alpha", 20, 15, 10);
    check(turned.ok && sized(turned, 20, 15, 10), string(type) + ": 20 x 15 x 10 has as many points and is another grid");
    const Result wide = compute(calc, type, "alpha", 20, 15, 10, 3.0);
    check(wide.ok && std::fabs(wide.grid->corner()[0] - 3.0) < 1e-6, string(type) + ": so is one of another box");
  }

  const fs::path none = stored(h, "noocc");
  fs::remove(none / "Props" / "ORBOCCBETA");
  PropertyTask *without = opened(none);
  scene->clearGrids();
  const Result orbital = compute(without, "MO", "alpha", 12, 12, 12);
  check(orbital.ok && !orbital.failed, "no beta occupations: an orbital is drawn");
  const Result refused = compute(without, "Spin Density", "alpha", 12, 12, 12);
  check(!refused.ok && refused.failed && !refused.why.empty(),
        "the spin density is refused, and the caller is told: " + refused.why);
}

static void planes()
{
  SGFragment *frag = scene->getFragment();
  frag->clear();
  const double at[3] = {1, 1, 1};
  frag->addAtom("Ar", at);
  frag->setLattice(new LatticeDef(10., 10., 10., 90., 90., 90.));
  LatticePlanes::Spec s;
  s.h = 1; s.k = 0; s.l = 0; s.family = false;
  frag->lengthUnit(Fragment::REDUCED);
  scene->setLatticePlanes({s});
  string text = scene->latticePlanes()->report();
  check(text.find("d = 10.0000 \xCF\x83,") != string::npos, "a spacing in reduced units: " + text);
  frag->lengthUnit(Fragment::ANGSTROM);
  scene->setLatticePlanes({s});
  text = scene->latticePlanes()->report();
  check(text.find("d = 10.0000 \xC3\x85,") != string::npos, "a spacing in angstrom: " + text);
  scene->setLatticePlanes({});
}

static void zinc(int number)
{
  SGFragment *frag = scene->getFragment();
  frag->clear();
  const double at[3] = {0, 0, 0};
  frag->addAtom("Zn", at);
  Residue *r = new Residue("ZN  ", number);
  frag->addResidue(r);
  frag->atomRef(0)->atomResidue(r);
  r->firstAtomPtr(frag->atomRef(0));
}

// Every atom has a residue, in the structure and in its copy, and is written.
static void complete(const string& what)
{
  Fragment *frag = scene->getFragment();
  const size_t atoms = frag->numAtoms();
  size_t with = 0, lines = 0;
  for (size_t i = 0; i < atoms; i++) with += frag->atomRef(i)->getResidue() != 0;
  std::ostringstream out;
  frag->dumpPDB(out);
  std::istringstream in(out.str());
  for (string l; std::getline(in, l); )
    lines += l.compare(0, 4, "ATOM") == 0 || l.compare(0, 6, "HETATM") == 0;
  check(atoms > 1 && with == atoms && lines == atoms,
        what + ": " + std::to_string(atoms) + " atoms, " + std::to_string(with) +
        " in a residue, " + std::to_string(lines) + " in the PDB file");
}

static void residues()
{
  for (int number : {0, -3, 7}) {
    const string name = "residue " + std::to_string(number);
    zinc(number);
    WaterShellCmd("water", scene, 0, 1, 2.1).execute();
    complete(name + ", a water");
    zinc(number);
    AddAtomsCmd::Change change;
    change.moved = {{{0.0, 0.0, 0.0}}};   // the zinc stays
    change.symbols = {"O"};
    change.added = {{{2.0, 0.0, 0.0}}};
    AddAtomsCmd("ligand", scene, change).execute();
    complete(name + ", a ligand");
  }
  // An atom drawn into it has no residue; the copy is the same.
  zinc(5);
  Fragment *frag = scene->getFragment();
  const double x[3] = {3, 0, 0}, y[3] = {0, 3, 0};
  frag->addAtom("H", x);
  frag->addAtom("Zn", y);
  frag->atomRef(2)->atomResidue(frag->residue(0));
  Fragment copy;
  copy = *frag;
  check(copy.atomRef(0)->getResidue() == copy.residue(0) && copy.atomRef(1)->getResidue() == 0 &&
        copy.atomRef(2)->getResidue() == copy.residue(0),
        "a copy: atoms with, without and with a residue");
}

static void occupancies()
{
  Fragment frag;
  const double at[3] = {0, 0, 0};
  frag.addAtom("Na", at);
  check(frag.atomRef(0)->occupancy() == 1.0f, "a drawn atom has occupancy 1");
  zinc(1);
  Fragment *f = scene->getFragment();
  f->atomRef(0)->occupancy(0);
  std::ostringstream out;
  f->dumpPDB(out);
  const string text = out.str();
  const size_t line = std::min(text.find("HETATM"), text.find("ATOM  "));
  check(line != string::npos && std::stod(text.substr(line + 54, 6)) == 0.0,
        "an occupancy of 0 is written as 0");
}

static double edge(const LatticeDef *l)
{
  double a = -1, b, c, al, be, ga;
  if (l) const_cast<LatticeDef*>(l)->getLattice(a, b, c, al, be, ga);
  return a;
}

// Three frames and two cells (10 and 11): the last frame is drawn in 11 and
// the task's own last structure, which a copy starts from, has the same.
static void cells(const string& source)
{
  const fs::path at = stored(source + "/tests/tdat/fukui-fixtures/h2co", "cells");
  auto write = [&at](const char *key, int n, int rows, auto value) {
    std::ofstream f(at / "Props" / key);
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
  write("GEOMTRACE", 3, 4, [](int s, int i) { return i == 0 ? s + 1.0 : 0.1 * i; });
  write("LATTICEVEC", 2, 3, [](int s, int i) { return i % 4 == 0 ? 10.0 + s : 0.0; });
  PropertyTask *task = opened(at);
  SGFragment *frag = scene->getFragment();
  std::unique_ptr<Fragment> f(task ? task->fragment() : 0);
  if (!f) { check(false, "the stored molecule is read"); return; }
  f->setLattice(new LatticeDef(9., 9., 9., 90., 90., 90.));
  (Fragment&)*frag = *f;
  GTStepCmd step("Trace Step", scene, task);
  step.getParameter("Index")->setInteger(2);
  step.execute();
  const double drawn = edge(frag->getLattice());
  task->getFragmentStep(f.get(), -1);
  const double copied = edge(f->getLattice());
  check(std::fabs(drawn - 11) < 1e-6 && std::fabs(copied - drawn) < 1e-6,
        "the last frame's cell: drawn " + std::to_string(drawn) + ", copied " + std::to_string(copied));
}

int main(int argc, char **argv)
{
  if (argc < 2) return 2;
  const string source = argv[1];
  SoDB::init();
  SoNodeKit::init();
  SoInteraction::init();
  ChemInit::initClasses();
  SGSelection::initClass();
  NodesInit::initClasses();
  AtomNodesInit::initClasses();
  SGFragment::initClass();
  SGContainer::initClass();
  EDSIServerCentral central;
  scene = new SGContainer;
  scene->ref();
  planes();
  cells(source);
  occupancies();
  residues();
  surfaces(source);
  std::cout << (failures ? "FAILED" : "PASSED") << std::endl;
  return failures != 0;
}
