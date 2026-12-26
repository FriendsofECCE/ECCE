//  The point group stored with a structure, through the commands that edit it
//  and through Undo and Redo (#1541).  An edit that breaks the symmetry leaves
//  C1; what moves the whole molecule, or works with the group, keeps it.
#include <cmath>
#include <iostream>
#include <sstream>
#include <string>

#include "inv/ChemKit/ChemInit.H"
#include "inv/SoDB.H"
#include "inv/SoInteraction.H"
#include "inv/nodekits/SoNodeKit.H"
#include "tdat/TAtm.H"
#include "util/Command.H"
#include "util/CommandManager.H"
#include "util/CommandParameter.H"
#include "util/EcceException.H"
#include "viz/AddFragmentCmd.H"
#include "viz/AssignSymmetryCmd.H"
#include "viz/AtomEditCmd.H"
#include "viz/AtomNodesInit.H"
#include "viz/DeleteCmd.H"
#include "viz/FindIrreduceFragCmd.H"
#include "viz/FindSymmetryCmd.H"
#include "viz/FragAssignCmd.H"
#include "viz/GenerateFragCmd.H"
#include "viz/NodesInit.H"
#include "viz/PointGroupKeeper.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "viz/SetCoordinatesCmd.H"
#include "viz/SmilesCmd.H"
#include "viz/TranslateCmd.H"
#include "wxviz/SGSelection.H"

static int failures = 0;

static void check(const std::string& what, const std::string& got,
                  const std::string& wanted)
{
  const bool ok = got == wanted;
  if (!ok) failures++;
  std::cout << (ok ? "ok    " : "FAIL  ") << what << ": " << got;
  if (!ok) std::cout << ", expected " << wanted;
  std::cout << "\n";
}

//  Water in the standard orientation, with its group found by the program.
struct Scene {
  SGContainer* sg;
  CommandManager cm;
  PointGroupKeeper keeper;

  Scene() : sg(new SGContainer), cm("test", 50) {
    sg->ref();
    SGFragment* f = frag();
    f->clear();
    const double o[3] = {0, 0, 0.1173}, a[3] = {0, 0.7572, -0.4692},
                 b[3] = {0, -0.7572, -0.4692};
    f->addAtom("O", o);
    f->addAtom("H", a);
    f->addAtom("H", b);
    f->addCovalentBonds();
    f->touchNumbers();
    sg->touchChemDisplay();
  }
  ~Scene() { cm.clearCommands(); sg->unref(); }

  SGFragment* frag() { return sg->getFragment(); }
  std::string group() { return frag()->pointGroup(); }

  //  As the Builder runs a command.
  bool run(Command* cmd) {
    try {
      if (keeper.execute(cmd, *sg)) { cm.append(cmd); return true; }
      std::cout << "      " << cmd->getErrorMessage() << "\n";
    } catch (EcceException& e) {
      std::cout << "      " << e.what() << "\n";
    }
    delete cmd;
    return false;
  }
  void find() {
    Command* cmd = new FindSymmetryCmd("Find Symmetry", sg);
    cmd->getParameter("threshold")->setDouble(0.01);
    run(cmd);
  }
  void irreducible() {
    Command* cmd = new FindIrreduceFragCmd("Find Irreducible", sg);
    cmd->getParameter("threshold")->setDouble(0.01);
    run(cmd);
  }
  std::string mark() {
    const Fragment::Drawn d = frag()->drawn();
    return d == Fragment::Drawn::WHOLE ? "whole"
         : d == Fragment::Drawn::UNIQUE_PART ? "part" : "unknown";
  }
  int hydrogen() {
    for (size_t i = 0; i < frag()->numAtoms(); i++)
      if (frag()->atomRef(i)->atomicSymbol() == "H") return i;
    return -1;
  }
  void moveAtom(int i, double x, double y, double z) {
    Command* cmd = new SetCoordinatesCmd("Set Coordinates", sg);
    cmd->getParameter("atomnum")->setInteger(i);
    cmd->getParameter("x")->setDouble(x);
    cmd->getParameter("y")->setDouble(y);
    cmd->getParameter("z")->setDouble(z);
    run(cmd);
  }
  void translate(const std::string& apply) {
    Command* cmd = new TranslateCmd("Translate", sg);
    cmd->getParameter("x")->setDouble(0.7);
    cmd->getParameter("apply")->setString(apply);
    run(cmd);
  }
  void select(int i) { frag()->m_atomHighLight.assign(1, i); }

  //  The atoms the Calculation Editor makes of the structure.
  std::string expanded() {
    Fragment full(*frag());
    if (frag()->needsExpansion()) full.generateFullMolecule();
    return std::to_string(full.numAtoms());
  }

  void undoRedo(const std::string& what, const std::string& after) {
    check(what, group(), after);
    keeper.undo(cm, *sg);
    check(what + ", undone", group(), "C2v");
    check(what + ", undone, atoms of the calculation", expanded(), "3");
    keeper.redo(cm, *sg);
    check(what + ", redone", group(), after);
  }
};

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

  {
    Scene s;
    check("new structure", s.group(), "C1");
    s.find();
    check("Find", s.group(), "C2v");
    s.keeper.undo(s.cm, *s.sg);
    check("Find, undone", s.group(), "C1");
    s.keeper.redo(s.cm, *s.sg);
    check("Find, redone", s.group(), "C2v");
  }
  {
    Scene s;
    s.find();
    Command* cmd = new SmilesCmd("Add from SMILES", s.sg);
    cmd->getParameter("smiles")->setString("C=C");
    if (s.run(cmd)) s.undoRedo("Add from SMILES", "C1");
    else std::cout << "not run: Add from SMILES needs Open Babel\n";
  }
  {
    //  Water onto methanol, say: the group of what is added is not the whole's.
    Scene other;
    other.find();
    std::ostringstream mvm;
    other.frag()->dumpMVM(mvm);
    for (bool found : {true, false}) {
      Scene s;
      if (found) s.find();
      Command* cmd = new AddFragmentCmd("Paste", s.sg);
      cmd->getParameter("streamType")->setString("MVM");
      cmd->getParameter("mvmStream")->setString(mvm.str());
      cmd->getParameter("x")->setDouble(4);
      s.run(cmd);
      check("Paste, atoms", std::to_string(s.frag()->numAtoms()), "6");
      check(found ? "Paste" : "Paste onto C1", s.group(), "C1");
    }
  }
  {
    Scene s;
    s.find();
    s.select(1);
    Command* cmd = new AtomEditCmd("Edit Atom", s.sg);
    cmd->getParameter("elem")->setString("F");
    cmd->getParameter("geom")->setString("Terminal");
    s.run(cmd);
    check("Element, atoms of the calculation", s.expanded(),
          std::to_string(s.frag()->numAtoms()));
    s.undoRedo("Element", "C1");
  }
  {
    Scene s;
    s.find();
    s.select(1);
    s.run(new DeleteCmd("Delete", s.sg));
    s.undoRedo("Delete", "C1");
  }
  {
    Scene s;
    s.find();
    s.moveAtom(1, 0, 0.9, -0.4692);
    check("Typed coordinates, atoms of the calculation", s.expanded(), "3");
    s.undoRedo("Typed coordinates", "C1");
  }
  {
    Scene s;
    s.find();
    s.select(1);
    s.translate("selected");
    s.undoRedo("Move of some atoms", "C1");
  }
  {
    Scene s;
    s.find();
    s.translate("all");
    check("Move of the whole molecule", s.group(), "C2v");
  }
  for (bool whole : {true, false}) {
    //  A dragger: a command that only notes the structure, then the motion.
    Scene s;
    s.find();
    s.run(new FragAssignCmd("Rotate Atoms", s.sg));
    s.keeper.begin(*s.sg);
    for (int i = whole ? 0 : 1; i < (whole ? 3 : 2); i++) {
      const double* c = s.frag()->atomRef(i)->coordinates();
      const double x = c[0], y = c[1], z = c[2], t = 0.6;
      s.frag()->atomRef(i)->coordinates(x*cos(t) - y*sin(t), x*sin(t) + y*cos(t), z);
    }
    s.keeper.end(*s.sg);
    check(whole ? "Turn of the whole molecule" : "Turn of one atom", s.group(),
          whole ? "C2v" : "C1");
    s.keeper.undo(s.cm, *s.sg);
    check("  undone", s.group(), "C2v");
  }
  {
    //  The symmetry-unique part stands for the whole molecule.
    Scene s;
    s.find();
    Command* cmd = new FindIrreduceFragCmd("Find Irreducible", s.sg);
    cmd->getParameter("threshold")->setDouble(0.01);
    s.run(cmd);
    check("Unique part, atoms", std::to_string(s.frag()->numAtoms()), "2");
    int h = s.frag()->atomRef(0)->atomicSymbol() == "H" ? 0 : 1;
    const double* c = s.frag()->atomRef(h)->coordinates();
    s.moveAtom(h, c[0]*1.1, c[1]*1.1, -0.5);
    check("Unique part edited", s.group(), "C2v");
    check("Unique part edited, atoms of the calculation", s.expanded(), "3");
  }
  {
    //  Generate, reduce again, edit; Undo and Redo bring the mark back.
    Scene s;
    s.find();
    s.irreducible();
    check("Part marked", s.mark(), "part");
    Command* gen = new GenerateFragCmd("Generate", s.sg);
    gen->getParameter("threshold")->setDouble(0.01);
    s.run(gen);
    check("Generated", s.mark() + std::to_string(s.frag()->numAtoms()), "whole3");
    s.keeper.undo(s.cm, *s.sg);
    check("Generated, undone", s.mark(), "part");
    s.keeper.redo(s.cm, *s.sg);
    check("Generated, redone", s.mark(), "whole");
    s.irreducible();
    check("Reduced again", s.mark(), "part");
    s.keeper.undo(s.cm, *s.sg);
    check("Reduced again, undone", s.mark(), "whole");
    s.keeper.redo(s.cm, *s.sg);
    check("Reduced again, redone", s.mark(), "part");
    const int h = s.hydrogen();
    const double* c = s.frag()->atomRef(h)->coordinates();
    s.moveAtom(h, c[0]*1.1, c[1]*1.1, -0.5);
    check("Reduced again, edited", s.group() + " " + s.mark(), "C2v part");
    check("Reduced again, edited, atoms of the calculation", s.expanded(), "3");
    //  An atom of another molecule ends it.
    Command* add = new AddFragmentCmd("Paste", s.sg);
    std::ostringstream mvm;
    Scene other;
    other.frag()->dumpMVM(mvm);
    add->getParameter("streamType")->setString("MVM");
    add->getParameter("mvmStream")->setString(mvm.str());
    add->getParameter("x")->setDouble(4);
    s.run(add);
    check("Paste to a part", s.group() + " " + s.mark(), "C1 whole");
    s.keeper.undo(s.cm, *s.sg);
    check("Paste to a part, undone", s.group() + " " + s.mark(), "C2v part");
  }
  {
    //  A charged part, [HO-N-OH]+, with a mirror plane of its own.
    Scene s;
    SGFragment* f = s.frag();
    f->clear();
    const double n[3] = {0, 0, 0}, o1[3] = {1.10, 0.70, 0.2}, o2[3] = {-1.10, 0.70, 0.2},
                 h1[3] = {1.90, 0.12, 0.2}, h2[3] = {-1.90, 0.12, 0.2};
    f->addAtom("N", n);
    f->addAtom("O", o1);
    f->addAtom("O", o2);
    f->addAtom("H", h1);
    f->addAtom("H", h2);
    f->addCovalentBonds();
    f->touchNumbers();
    f->charge(1);
    s.sg->touchChemDisplay();
    s.find();
    s.irreducible();
    const int h = s.hydrogen();
    const double* c = f->atomRef(h)->coordinates();
    s.moveAtom(h, c[0] + 0.05, c[1] + 0.05, c[2]*1.05);
    check("Charged part edited", s.group() + " " + s.mark(), "Cs part");
    check("Charged part edited, atoms of the calculation", s.expanded(), "5");
  }
  {
    Scene s;
    Command* cmd = new AssignSymmetryCmd("Assign Symmetry", s.sg);
    cmd->getParameter("group")->setString("C2");
    s.run(cmd);
    check("Assign", s.group(), "C2");
    s.moveAtom(1, 0, 0.9, -0.4692);
    check("Assign, then an edit", s.group(), "C1");
  }

  std::cout << (failures ? "FAILED: " + std::to_string(failures) : "all passed")
            << "\n";
  return failures ? 1 : 0;
}
