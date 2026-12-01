// Docking set-up (#1298): the picker facts, the summary line and the combined structure.
#include <cstdio>
#include <iostream>
#include <string>

#include "tdat/DockFragmentIO.H"
#include "tdat/DockSetup.H"
#include "tdat/Fragment.H"

static int bad = 0;
static void check(bool ok, const std::string& what)
{
  if (!ok) { std::cout << "FAIL: " << what << "\n"; bad++; }
}

int main(int argc, char **argv)
{
  const std::string d = std::string(argc > 1 ? argv[1] : ".") + "/tests/dock/fixtures/";
  Fragment rec, lig;
  check(DockFragmentIO::read(rec, d + "1iep.pdb", "PDB"), "receptor reads");
  check(DockFragmentIO::read(lig, d + "benzoate.sdf", "SDF"), "ligand reads");
  check(DockSetup::looksLikeProtein(rec), "1iep looks like a protein");
  check(!DockSetup::looksLikeProtein(lig), "benzoate does not");

  const std::string line = DockSetup::summaryLine("1IEP", &rec, "benzoate", &lig);
  std::cout << line << "\n";
  check(line.find("Receptor 1IEP (") == 0 && line.find(" chains)") != std::string::npos,
        "receptor part: " + line);
  check(line.find("Ligand benzoate (14 atoms, net charge -1)") != std::string::npos,
        "ligand part names the derived net charge -1: " + line);
  check(DockSetup::summaryLine("a", 0, "b", 0) == "Receptor none chosen - Ligand none chosen",
        "empty pickers");

  int first = 0, count = 0;
  Fragment *both = DockSetup::combine(rec, lig, first, count);
  check(first == rec.numAtoms() && count == lig.numAtoms() &&
        both->numAtoms() == rec.numAtoms() + lig.numAtoms(), "atom counts of the combined structure");
  check(DockSetup::ligandAtomSpec(first, count) ==
        std::to_string(first + 1) + "-" + std::to_string(first + count), "ligand atom set");
  double rhi = -1e30, llo = 1e30;
  for (int i = 0; i < both->numAtoms(); i++) {
    const double x = both->atomRef(i)->coordinates()[0];
    if (i < first) rhi = x > rhi ? x : rhi; else llo = x < llo ? x : llo;
  }
  check(llo >= rhi + 4.9, "ligand is clear of the receptor");
  delete both;
  std::cout << (bad ? "FAIL\n" : "ok\n");
  return bad ? 1 : 0;
}
