//  Beads in the data model (#1202): the bead type of an atom, chemsys.mvm, and
//  that nothing which acts on dummy atoms, nubs or elements takes a bead for
//  one.  Arguments: chemsys.mvm files, which must be written without a word
//  about beads.
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>

#include "melt.H"
#include "tdat/BeadTypes.H"
#include "tdat/LigandSelect.H"
#include "tdat/SymmetryOps.H"
#include "tdat/TTCPair.H"
#include "util/InvalidException.H"

using std::string;

static string mvm(Fragment& f, bool all = false)
{
  std::ostringstream os;
  f.dumpMVM(os, all);
  return os.str();
}

static bool read(Fragment& f, const string& text)
{
  std::istringstream is(text);
  return f.restoreMVM(is, 1.0, false);
}

template <class F> static bool refused(F f)
{
  try { f(); } catch (InvalidException&) { return true; }
  return false;
}

static void types()
{
  const BeadType a = { "SX4eh", 2.35, "#ffa040", 72.0 };
  BeadType b = a;
  const int n = BeadTypes::add(a);
  check(n > 0 && BeadTypes::add(a) == n, "one type has one number");
  b.radius = 2.0;
  check(BeadTypes::add(b) != n && BeadTypes::get(n).radius == 2.35,
        "the same name with another radius is another type");
  bool none = BeadTypes::add(BeadType()) == 0;
  for (const char* name : { "", "a b", "a:b", "a#b", "a\nb" }) {
    b.name = name;
    none = none && BeadTypes::add(b) == 0;
  }
  b = a; b.radius = 0; none = none && BeadTypes::add(b) == 0;
  b = a; b.radius = NAN; none = none && BeadTypes::add(b) == 0;
  b = a; b.color = "red"; none = none && BeadTypes::add(b) == 0;
  check(none && BeadTypes::get(0).name.empty() && BeadTypes::get(99999).name.empty(),
        "values a file could not hold are refused");
}

static void atoms()
{
  const BeadType w = { "W", 2.35, "#4060ff", 72.0 };
  const int type = BeadTypes::add(w);
  TAtm atom("O");
  atom.bead(type);
  check(atom.isBead() && atom.atomicSymbol() == "X" && atom.atomicNumber() == 0 &&
        atom.getMass() == 72.0, "a bead is X, number 0, with its type's mass");
  check(!atom.isDummy() && !atom.isNub(), "a bead is no dummy atom and no nub");
  TAtm x("X"), nub("Nub");
  check(x.isDummy() && !x.isBead() && nub.isNub() && !nub.isDummy() && !nub.isBead() &&
        nub.atomicNumber() != 0, "a dummy atom and a nub are what they were");
  TAtm copied(atom), assigned;
  assigned = atom;
  std::unique_ptr<TAtm> cloned(atom.clone());
  check(copied.bead() == type && assigned.bead() == type && cloned->bead() == type,
        "copy, assignment and clone keep the type");
  copied.atomicSymbol("C");
  copied.atomicNumber(6);
  check(!copied.isBead() && copied.getMass() > 11 && copied.getMass() < 13,
        "changed to an element it is an atom again");
}

static void files()
{
  Fragment melt;
  fillMelt(melt, 4, 6);
  melt.generateShapes();
  for (bool all : { false, true }) {
    const string text = mvm(melt, all);
    Fragment back;
    check(read(back, text) && intact(back, 4, 6) &&
          back.lengthUnit() == Fragment::REDUCED && back.getLattice() != 0,
          all ? "written in full and read" : "written and read: beads, bonds, unit, cell");
    check(mvm(back, all) == text, "written again: the same text");
    const BeadType& t = BeadTypes::get(back.atomRef(0)->bead());
    check(t.name == "chain-end" && t.radius == 0.55 && t.color == "#c03020" && t.mass == 1.5,
          "the type's values");
    check(text.find("atom_mass_list") == string::npos, "no second place for the mass");
    //  An older ECCE skips lines whose key it does not know.
    string old = text;
    for (const char* key : { "bead_types:", "bead_list:", "length_unit:" })
      old.replace(old.find(key), strlen(key), "zzz:");
    Fragment dummies;
    check(read(dummies, old) && dummies.numAtoms() == 24 && dummies.numBeads() == 0 &&
          dummies.numBonds() == 20 && dummies.atomRef(3)->isDummy(),
          "without the bead sections: dummy atoms at the same places");
  }
  Fragment two;
  const string text = mvm(melt);
  check(read(two, text) && read(two, text) && intact(two, 4, 6, 2),
        "read twice into one structure (paste)");
  Fragment water;
  const double o[3] = { 0, 0, 0 };
  water.addAtom("O", o);
  check(!read(water, text) && water.numAtoms() == 1, "sigma is not pasted onto Angstrom");
  Fragment melt2;
  read(melt2, text);
  check(!read(melt2, mvm(water)) && melt2.numAtoms() == 24, "nor Angstrom onto sigma");
  check(refused([&] { melt2.merge(water); }) && melt2.numAtoms() == 24, "nor merged");
  for (const string& bad : { string("bead_types: 1\n0 1 #ffffff A\n"),
                             string("bead_types: 1\n0.5 1 blue A\n"),
                             string("bead_types: 1\n0.5 1 #ffffff A\nbead_list:\n2\n") }) {
    Fragment f;
    check(!read(f, "num_atoms: 1\natom_info: symbol cart\natom_list:\nX 0 0 0\n" + bad),
          "a broken bead section is an error");
  }
}

static void beadsAreNoDummies()
{
  Fragment f;
  fillMelt(f, 2, 5);
  std::unique_ptr<std::vector<TTagCountPair> > tags(f.tagCounts());
  check(tags->empty() && f.formula().empty(), "no element in the formula");
  check(f.generateEmpiricalFormula() == "10 beads", "shown as 10 beads: " +
        f.generateEmpiricalFormula());
  const double x[3] = { 1, 1, 9 };
  f.addAtom("X", x);
  f.addAtom("Nub", x);
  check(f.numNubs() == 1 && f.numBeads() == 10, "nubs are counted without the beads");
  SymmetryOps::removeGhosts(f);
  check(f.numAtoms() == 11 && f.numBeads() == 10, "Remove Ghosts takes the dummy atom only");
  f.deleteAtom(10);
  double cx, cy, cz;
  f.centerOfMass(cx, cy, cz);
  check(std::fabs(cy - 1.65) < 1e-9, "centre of mass by the beads' masses");
  const string before = mvm(f);
  check(SymmetryOps::find(f, 0.01) == "C1" &&
        refused([&] { SymmetryOps::clean(f, 0.01, "C2v"); }) &&
        refused([&] { SymmetryOps::findIrreducible(f, 0.01, "C2v"); }) &&
        refused([&] { SymmetryOps::generateFragment(f, 0.01); }) &&
        refused([&] { SymmetryOps::generateLatticeFragment(f, 0.01); }) &&
        refused([&] { SymmetryOps::addGhosts(f); }) && mvm(f) == before,
        "symmetry tools refuse and change nothing");
}

static void bonds()
{
  Fragment f;
  fillMelt(f, 6, 8);
  f.deleteAllBonds();
  f.addCovalentBonds(true);
  check(intact(f, 6, 8), "found again by distance: the same bonds");
  Fragment copy(f);
  check(intact(copy, 6, 8) && copy.lengthUnit() == Fragment::REDUCED, "copied");
  //  Each bead into the cell on its own, as a simulation writes them.
  for (size_t i = 0; i < copy.numAtoms(); i++) {
    const double* x = copy.atomRef(i)->coordinates();
    copy.atomRef(i)->coordinates(x[0] - BOX*floor(x[0]/BOX), x[1], x[2]);
  }
  check(longest(copy) > BOX / 2 && copy.makeMoleculesWhole(true) && intact(copy, 6, 8),
        "chains cut by the cell are put together");
  Fragment wrapped(f);
  check(wrapped.wrapIntoCompactCell(true) && intact(wrapped, 6, 8), "compact cell");
  std::unique_ptr<Fragment> part(f.createSubFragment({ 0, 1, 2, 9, 10 })),
      rest(f.createSubFragment({ 0, 1 }, true)), clip(f.clipFragment({ 0, 1, 2 }));
  check(part->numBeads() == 5 && part->numBonds() == 3 &&
        part->lengthUnit() == Fragment::REDUCED, "part of a melt keeps its bonds");
  check(rest->numBeads() == 46 && rest->numBonds() == 40, "so does the rest");
  check(clip->numAtoms() == 3 && clip->numBonds() == 2 && clip->lengthUnit() == Fragment::REDUCED,
        "and a copy of a selection, without an open site at its end");
  f.resize(16);
  check(intact(f, 2, 8), "cut to the first beads");
  //  Large: no pair search, so no limit on the number of beads.
  Fragment big;
  fillMelt(big, 100, 80);
  check(big.makeMoleculesWhole(true) && intact(big, 100, 80), "8000 beads");
}

void water()
{
  Fragment f;
  for (int i = 0; i < 6; i++) {
    const double r[3] = {2.0 * i, 0, 0};
    f.addAtom("X", r);
  }
  const int w = BeadTypes::add({"W", 0.6, "#3070c0", 72}), c = BeadTypes::add({"C1", 0.6, "#c0c0c0", 72});
  for (int i = 0; i < 6; i++) f.atomRef(i)->bead(i == 2 ? c : w);
  f.addBond(0, 1, 1.0);
  const std::vector<bool> is = LigandSelect::waterAtoms(f);
  check(is == std::vector<bool>({false, false, false, true, true, true}),
        "water: single beads named W, not those of a chain");
  check(!LigandSelect::isWaterName("W"), "a residue W is tungsten");
  Fragment dry;
  const double r[3] = {0, 0, 0};
  dry.addAtom("O", r);
  check(LigandSelect::waterAtoms(dry).empty(), "no water: empty");
}

int main(int argc, char** argv)
{
  types();
  atoms();
  files();
  beadsAreNoDummies();
  bonds();
  water();
  int same = 0;
  for (int i = 1; i < argc; i++) {
    std::ifstream in(argv[i]);
    Fragment f, again;
    if (!f.restoreMVM(in, 1.0, false)) { check(false, string("read ") + argv[i]); continue; }
    const string text = mvm(f, true);
    if (text.find("bead") != string::npos || text.find("length_unit") != string::npos ||
        !read(again, text) || mvm(again, true) != text)
      check(false, string("unchanged: ") + argv[i]);
    else same++;
  }
  if (argc > 1) check(same == argc - 1, std::to_string(same) + " stored structures without beads");
  printf("%d failure(s)\n", failures);
  return failures ? 1 : 0;
}
