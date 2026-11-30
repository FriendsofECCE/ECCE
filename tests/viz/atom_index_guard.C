// #1315: SGFragment::getAtomCoordinates must not read p_atoms out of range.
// Each bad index runs in a child so a crash is a failure, not a dead test.
#include <climits>
#include <iostream>
#include <sys/wait.h>
#include <unistd.h>
#include "inv/SoDB.H"
#include "inv/nodekits/SoNodeKit.H"
#include "inv/SoInteraction.H"
#include "wxviz/SGSelection.H"
#include "inv/ChemKit/ChemInit.H"
#include "viz/NodesInit.H"
#include "viz/AtomNodesInit.H"
#include "viz/SGFragment.H"
#include "viz/SGContainer.H"

static int probe(SGFragment *frag, int index)
{
  pid_t pid = fork();
  if (pid == 0) {
    SbVec3f v = frag->getAtomCoordinates(index);
    _exit(v == SbVec3f(0.f, 0.f, 0.f) ? 0 : 3);
  }
  int status = 0;
  waitpid(pid, &status, 0);
  return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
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
  SGContainer *scene = new SGContainer;
  scene->ref();
  SGFragment *frag = scene->getFragment();
  frag->clear();
  const double c1[3] = {1.0, 2.0, 3.0};
  const double c2[3] = {0.0, 0.0, 1.0};
  frag->addAtom("H", c1);
  frag->addAtom("H", c2);
  int n = frag->getNumberOfAtoms();
  int rc = 0;
  if (n != 2 || frag->getAtomCoordinates(0) != SbVec3f(1.f, 2.f, 3.f)) {
    std::cerr << "setup failed, n=" << n << "\n";
    rc = 1;
  }
  for (int bad : {n, n + 1, -1, INT_MAX}) {
    int r = probe(frag, bad);
    if (r != 0) {
      std::cerr << "index " << bad << ": child status " << r << "\n";
      rc = 1;
    }
  }
  return rc;
}
