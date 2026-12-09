// PDBx/mmCIF import (#1415).  The RCSB offers the same entry as mmCIF and, when
// it is small enough, as PDB; the two must give the same structure, so the
// entry's own PDB file is the oracle for the records MmcifIO writes.
//
//   mmcif <tests dir>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "tdat/Fragment.H"
#include "tdat/MmcifIO.H"
#include "tdat/TAtm.H"

static int fails = 0;

static void check(bool ok, const std::string& what)
{
  printf("  %s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) fails++;
}

// The coordinate part of a structure record: the serial and everything through
// the element, with the columns a PDB file pads with blanks made equal.
static bool keep(const std::string& l)
{
  return l.compare(0, 6, "ATOM  ") == 0 || l.compare(0, 6, "HETATM") == 0 ||
         l.compare(0, 3, "TER") == 0 || l.compare(0, 5, "MODEL") == 0 ||
         l.compare(0, 6, "ENDMDL") == 0;
}

static std::string trimmed(std::string l)
{
  l.resize(80, ' ');
  // 67-76 are blank in an ATOM record; 79-80 (the formal charge) is written by
  // neither the RCSB nor us for these entries.
  return l.substr(0, 66) + l.substr(76, 2);
}

static std::vector<std::string> records(std::istream& in)
{
  std::vector<std::string> v;
  std::string l;
  while (std::getline(in, l)) {
    if (!l.empty() && l[l.size() - 1] == '\r') l.erase(l.size() - 1);
    if (keep(l)) v.push_back(trimmed(l));
  }
  return v;
}

static void sameAsPdb(const std::string& cif, const std::string& pdb,
                      const std::string& name)
{
  std::ifstream cs(cif.c_str()), ps(pdb.c_str());
  if (!cs || !ps) { check(false, name + ": fixtures missing"); return; }
  check(MmcifIO::isMmcif(cs), name + ": recognised as PDBx/mmCIF");
  std::ostringstream out;
  std::string why;
  if (!MmcifIO::toPdb(cs, out, why)) { check(false, name + ": " + why); return; }
  std::istringstream os(out.str());
  const std::vector<std::string> got = records(os), want = records(ps);
  check(got.size() == want.size(),
        name + ": " + std::to_string(got.size()) + " records, the entry's PDB has " +
        std::to_string(want.size()));
  size_t bad = 0;
  std::string first;
  for (size_t i = 0; i < got.size() && i < want.size(); i++)
    if (got[i] != want[i]) {
      if (bad++ == 0) first = "\n       mmCIF: " + got[i] + "\n       PDB:   " + want[i];
    }
  check(bad == 0, name + ": every record matches the entry's own PDB file" +
                  (bad ? " (" + std::to_string(bad) + " differ)" + first : ""));
}

static bool load(const std::string& path, Fragment& f, bool pdb, int model = 1)
{
  std::ifstream in(path.c_str());
  if (!in) return false;
  return pdb ? f.restorePDB(in, 1.0, false, model, " ", true, false, " ", false)
             : f.restoreCIF(in, false, model);
}

int main(int argc, char** argv)
{
  const std::string tests = argc > 1 ? argv[1] : "tests";
  const std::string fix = tests + "/fixtures/mmcif/";

  sameAsPdb(fix + "1iep.cif", tests + "/dock/fixtures/1iep.pdb", "1iep (protein, ligand, ions, waters)");
  sameAsPdb(fix + "1bna.cif", fix + "1bna.pdb", "1bna (DNA, quoted atom names)");
  sameAsPdb(fix + "1ejg.cif", fix + "1ejg.pdb", "1ejg (alternate locations)");

  // The dialogs and the Builder go through Fragment, not MmcifIO: the mmCIF of
  // an entry must build the same fragment its PDB does.
  {
    Fragment a, b;
    const bool okA = load(fix + "1iep.cif", a, false);
    const bool okB = load(tests + "/dock/fixtures/1iep.pdb", b, true);
    check(okA && okB, "1iep: restoreCIF and restorePDB both read the entry");
    check(a.numAtoms() == b.numAtoms(),
          "1iep: " + std::to_string(a.numAtoms()) + " atoms from the mmCIF, " +
          std::to_string(b.numAtoms()) + " from the PDB");
    size_t diff = 0;
    for (int i = 0; i < a.numAtoms() && i < b.numAtoms(); i++)
      if (a.atomRef(i)->atomicSymbol() != b.atomRef(i)->atomicSymbol()) diff++;
    check(diff == 0, "1iep: the same elements in the same order");
  }

  // An ensemble: restorePDB's model choice has to reach the mmCIF reader.
  {
    Fragment m1, m2;
    check(load(fix + "two_models.cif", m1, false, 1) && m1.numAtoms() == 5,
          "two models: model 1 has its 5 atoms");
    check(load(fix + "two_models.cif", m2, false, 2) && m2.numAtoms() == 5,
          "two models: model 2 has its 5 atoms");
    double z1 = 0, z2 = 0;
    if (m1.numAtoms() && m2.numAtoms()) {
      z1 = m1.atomRef(0)->coordinates()[2];
      z2 = m2.atomRef(0)->coordinates()[2];
    }
    check(z1 == 0.0 && z2 == 9.0, "two models: each model has its own coordinates");
  }

  // A loop is a stream of values: blank lines, comments and a row wrapped over
  // two lines are all legal, and must not cost atoms.
  {
    Fragment f;
    check(load(fix + "loop_gaps.cif", f, false, 2) && f.numAtoms() == 5,
          "blank lines, a comment and a wrapped row inside the loop cost no atoms");
  }

  // A row with values missing: an error, never a short structure.
  {
    std::ifstream in((fix + "short_row.cif").c_str());
    std::ostringstream out;
    std::string why;
    const bool read = in && MmcifIO::toPdb(in, out, why);
    check(!read && !why.empty(),
          "a row with values missing is refused, not read short: " + why);
  }

  // The other CIF under the same extension still goes to CifIO.
  {
    const std::string nacl = tests + "/fixtures/cif/nacl.cif";
    std::ifstream in(nacl.c_str());
    check(in && !MmcifIO::isMmcif(in), "a small-molecule CIF is not taken for mmCIF");
    Fragment f;
    check(load(nacl, f, false) && f.numAtoms() > 0,
          "a small-molecule CIF still builds its unit cell");
  }

  printf("%s\n", fails ? "FAILED" : "PASS");
  return fails ? 1 : 0;
}
