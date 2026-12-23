//  Every structure command that rebuilds bonds, run on a melt (#1202): the
//  chains come out whole, or the command refuses and changes nothing.
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

#include "melt.H"

#include "inv/ChemKit/ChemInit.H"
#include "inv/SoDB.H"
#include "inv/SoInteraction.H"
#include "inv/nodekits/SoNodeKit.H"
#include "util/Command.H"
#include "util/CommandParameter.H"
#include "util/EcceException.H"
#include "util/Filesystem.H"
#include "viz/AtomNodesInit.H"
#include "viz/AddFragmentCmd.H"
#include "viz/DeleteCmd.H"
#include "viz/GenBondsCmd.H"
#include "viz/NodesInit.H"
#include "viz/PBCEquivRectCmd.H"
#include "viz/PBCFoldCmd.H"
#include "viz/PBCGenerateFragCmd.H"
#include "viz/PBCLayerCmd.H"
#include "viz/PBCReplicateCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "viz/SolvateCmd.H"
#include "viz/TransformCellCmd.H"
#include "wxviz/SGSelection.H"

static const int CHAINS = 6, LENGTH = 8;

struct Scene {
  SGContainer* sg;
  SGFragment* frag;
  Scene() : sg(new SGContainer) {
    sg->ref();
    frag = sg->getFragment();
    frag->clear();
    fillMelt(*frag, CHAINS, LENGTH);
    frag->touchNumbers();
    sg->touchChemDisplay();
  }
  ~Scene() { sg->unref(); }
  //  Beads in the cell one by one, so that chains cross its faces.
  void cut() {
    for (size_t i = 0; i < frag->numAtoms(); i++) {
      const double* x = frag->atomRef(i)->coordinates();
      frag->atomRef(i)->coordinates(x[0] - BOX*floor(x[0]/BOX), x[1], x[2]);
    }
  }
};

static bool run(Command& cmd)
{
  try { return cmd.execute(); } catch (EcceException& e) { return false; }
}

static std::string text(Fragment& f)
{
  std::ostringstream os;
  os << f.name() << "\n" << (f.getLattice() != 0) << "\n";
  f.dumpMVM(os, true);
  return os.str();
}

//  Paste, Structure Library and Add Structure are this command, with the
//  structure as text or as a file.  The Builder shows an exception's text and
//  puts only a command that returned true on the undo stack.
static void refuses(const std::string& what, Fragment& onto, SGContainer* sg,
                    Fragment& added, bool asFile)
{
  std::ostringstream os;
  added.dumpMVM(os, true);
  const char* tmp = getenv("ECCE_REALUSERHOME");
  const std::string path = std::string(tmp ? tmp : ".") + "/beads-added.mvm";
  AddFragmentCmd cmd("add", sg);
  cmd.getParameter("streamType")->setString("MVM");
  if (asFile) {
    ecce::fs::create_directories(tmp ? tmp : ".");
    std::ofstream(path.c_str()) << os.str();
    cmd.getParameter("fileName")->setString(path);
  } else
    cmd.getParameter("mvmStream")->setString(os.str());
  const std::string before = text(onto);
  std::string said;
  bool done = false;
  try { done = cmd.execute(); } catch (EcceException& e) { said = e.what(); }
  check(!done && said.find("reduced units") != std::string::npos && text(onto) == before,
        what + (asFile ? ", from a file" : ", as text") + ": refused, nothing changed");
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

  { Scene s; s.cut();
    PBCFoldCmd cmd("fold", s.sg, NULL);
    check(run(cmd) && intact(*s.frag, CHAINS, LENGTH), "Fold"); }
  { Scene s;
    GenBondsCmd cmd("bonds", s.sg);
    check(run(cmd) && intact(*s.frag, CHAINS, LENGTH), "Generate Bonds"); }
  { Scene s;
    PBCEquivRectCmd cmd("rect", s.sg, NULL);
    run(cmd);
    check(intact(*s.frag, CHAINS, LENGTH), "Equivalent rectangular cell"); }
  { Scene s;
    PBCReplicateCmd cmd("replicate", s.sg, NULL);
    cmd.getParameter("axis1")->setInteger(2);
    cmd.getParameter("axis2")->setInteger(1);
    cmd.getParameter("axis3")->setInteger(2);
    cmd.getParameter("x1")->setDouble(BOX);
    cmd.getParameter("y2")->setDouble(BOX);
    cmd.getParameter("z3")->setDouble(BOX);
    run(cmd);
    check(intact(*s.frag, CHAINS, LENGTH, 4), "Replicate 2 x 1 x 2"); }
  { Scene s;
    PBCLayerCmd cmd("layers", s.sg, NULL);
    cmd.getParameter("layers")->setInteger(2);
    cmd.getParameter("spacing")->setDouble(BOX);
    check(run(cmd) && intact(*s.frag, CHAINS, LENGTH, 2), "Stack layers"); }
  { Scene s;
    TransformCellCmd cmd("transform", s.sg);
    check(!run(cmd) && !cmd.getErrorMessage().empty() &&
          intact(*s.frag, CHAINS, LENGTH), "Transform Cell refuses"); }
  { Scene s;
    PBCGenerateFragCmd cmd("generate", s.sg, NULL);
    check(!run(cmd) && intact(*s.frag, CHAINS, LENGTH), "Generate from symmetry refuses"); }
  { Scene s;
    s.frag->m_atomHighLight.push_back(3);
    DeleteCmd cmd("delete", s.sg);
    run(cmd);
    check(s.frag->numAtoms() == CHAINS*LENGTH - 1 && s.frag->numNubs() == 0 &&
          s.frag->numBonds() == CHAINS*(LENGTH - 1) - 2, "Delete a bead: two shorter chains, no open sites"); }
  { Scene s;
    s.frag->m_bondHighLight.push_back(3);
    DeleteCmd cmd("delete", s.sg);
    run(cmd);
    check(s.frag->numAtoms() == CHAINS*LENGTH && s.frag->numNubs() == 0 &&
          s.frag->numBonds() == CHAINS*(LENGTH - 1) - 1, "Delete a bond: the same"); }
  for (bool asFile : { false, true }) {
    Scene melt;
    melt.frag->name("melt");
    Fragment water;                       // with a cell, which must not be taken over
    const double o[3] = { 0, 0, 0 }, h[3] = { 0, 0.76, 0.59 };
    water.addAtom("O", o);
    water.addAtom("H", h);
    water.setLattice(new LatticeDef(5., 5., 5., 90., 90., 90.));
    refuses("A molecule onto a melt", *melt.frag, melt.sg, water, asFile);
    Scene mol;
    mol.frag->clear();
    mol.frag->name("water");
    mol.frag->addAtom("O", o);
    mol.frag->addAtom("H", h);
    mol.frag->touchNumbers();
    mol.sg->touchChemDisplay();
    refuses("A melt onto a molecule", *mol.frag, mol.sg, *melt.frag, asFile);
    Scene more;
    std::ostringstream os;
    melt.frag->dumpMVM(os, true);
    AddFragmentCmd cmd("paste", more.sg);
    cmd.getParameter("streamType")->setString("MVM");
    cmd.getParameter("mvmStream")->setString(os.str());
    check(run(cmd) && intact(*more.frag, CHAINS, LENGTH, 2), "a melt onto a melt is pasted");
  }
  { Scene s;
    const std::string before = text(*s.frag);
    SolvateCmd cmd("solvate", s.sg, NULL);
    PBCLayerCmd layer("layers", s.sg, NULL);
    layer.getParameter("water")->setInteger(5);
    layer.getParameter("spacing")->setDouble(BOX);
    check(!run(cmd) && !cmd.getErrorMessage().empty() && !run(layer) &&
          !layer.getErrorMessage().empty() && text(*s.frag) == before,
          "Solvate, and layers with water, refuse a melt"); }
  //  What a trace, scan, reaction path or trajectory step does in its panel.
  { Scene s;
    for (size_t i = 0; i < s.frag->numAtoms(); i++) {
      const double* x = s.frag->atomRef(i)->coordinates();
      s.frag->atomRef(i)->coordinates(x[0], x[1] + 0.3, x[2]);
    }
    s.frag->deleteAllBonds();
    s.frag->addCovalentBonds();
    check(intact(*s.frag, CHAINS, LENGTH), "a new frame"); }

  printf("%d failure(s)\n", failures);
  return failures ? 1 : 0;
}
