// Docking set-up (#1298): the picker facts, the summary line and the combined structure.
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "dock/DockSplit.H"
#include "tdat/DockFragmentIO.H"
#include "tdat/DockSetup.H"
#include "tdat/Fragment.H"

static int bad = 0;
static void check(bool ok, const std::string& what)
{
  if (!ok) { std::cout << "FAIL: " << what << "\n"; bad++; }
}

// A PDB is read with Fragment::restorePDB, as the app does (it keeps the residues that
// looksLikeProtein needs); DockFragmentIO would send it to Open Babel.
static bool readReceptor(Fragment& f, const std::string& path)
{
  std::ifstream in(path.c_str());
  return in && f.restorePDB(in, 1.0, false, 1, " ", true, false, " ");
}

int main(int argc, char **argv)
{
  const std::string d = std::string(argc > 1 ? argv[1] : ".") + "/tests/dock/fixtures/";
  Fragment rec, lig;
  check(readReceptor(rec, d + "1iep.pdb"), "receptor reads");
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

  //  The receptor is a crystal structure: waters still in it, no hydrogens
  //  anywhere, and nothing in ECCE changes either (#1442).
  const std::string prep = DockSetup::preparationNote(rec, &lig);
  std::cout << prep << "\n";
  check(prep.find("crystal water") != std::string::npos &&
        prep.find("delete the solvent first") != std::string::npos,
        "the preparation note counts the waters and gives the order: " + prep);
  check(prep.find("The receptor has no hydrogens") != std::string::npos,
        "the preparation note says the receptor has no hydrogens: " + prep);
  //  Nothing to say about a ligand that has its hydrogens and no solvent:
  //  a note that appears anyway would be noise on every calculation.
  check(DockSetup::preparationNote(lig, 0).empty(),
        "a prepared structure gets no note");

  //  One structure holding both, judged per side: a ligand with its hydrogens
  //  must not speak for a receptor that has none (#1442).
  {
    int f0 = 0, c0 = 0;
    Fragment *mix = DockSetup::combine(rec, lig, f0, c0);
    std::vector<int> ligAtoms;
    for (int i = f0; i < f0 + c0; i++) ligAtoms.push_back(i);
    const std::string both = DockSetup::preparationNote(*mix, ligAtoms);
    check(both.find("The receptor has no hydrogens") != std::string::npos &&
          both.find("crystal water") != std::string::npos,
          "the combined structure is still judged per side: " + both);
    delete mix;
  }

  //  A copy that may be removed has to be a molecule of its own.  Matching
  //  by residue name and atom count alone offered an N-linked NAG -- bonded
  //  into the protein -- as "another copy" of a free NAG, and removing it
  //  would have cut the glycan off the receptor (#1444).
  {
    std::vector<DockSplitAtom> atoms;
    std::string err;
    check(DockSplit::readPdb(d + "glycan-copies.pdb", atoms, err),
          "the glycan fixture reads: " + err);
    std::vector<int> comp;
    const int n = DockSplit::components(atoms, comp);
    check(n == 2, "the fixture is two molecules, not " + std::to_string(n));
    //  Atoms 5-8 are the attached NAG, 9-12 the free one (1-based above).
    check(comp.size() == 12 && comp[0] == comp[4],
          "the attached NAG belongs to the protein's molecule");
    check(comp.size() == 12 && comp[8] != comp[0],
          "the free NAG is a molecule of its own");
  }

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
