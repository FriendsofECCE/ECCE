//  An MVM model read into a fragment that already holds atoms (#1320 review).
//
//  restoreMVM appends: the atoms it makes start at the fragment's old atom
//  count.  Every per-atom block of the format -- residues, atom names, masses,
//  partial charges, types, behaviour -- used to be read from atom 0 instead,
//  so a second model overwrote the first model's atoms and left its own
//  without any of it.  The residues are the visible half: contacts, PDB
//  output and the Builder's labels all read them.
#include <cstdio>
#include <sstream>
#include <string>

#include "tdat/Fragment.H"
#include "tdat/Residue.H"
#include "tdat/TAtm.H"

static int fails = 0;

static void check(bool ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) fails++;
}

//  A fragment of `n` atoms, one residue named `name`, atoms named C1, C2, ...
static void build(Fragment& f, const char *name, int number, int n, double z)
{
  Residue *res = new Residue(name, number);
  res->chain('A');
  res->insertCode(' ');
  res->segID("    ");
  res->couplingInfo(Residue::MONOMER);
  for (int i = 0; i < n; i++) {
    double xyz[3] = {(double)i, 0.0, z};
    f.addAtom("C", xyz);
    char an[8];
    snprintf(an, sizeof an, " C%d ", i + 1);
    f.atomRef(i)->atomName(an);
    f.atomRef(i)->setMass(12.0 + i);
    if (i == 0) res->firstAtomPtr(f.atomRef(i));
  }
  f.addResidue(res);
  for (int i = 0; i < n; i++) f.atomRef(i)->atomResidue(res);
}

static std::string residueOf(Fragment& f, int i)
{
  const Residue *r = f.atomRef(i)->getResidue();
  if (!r) return "<none>";
  std::string name = r->name();
  while (!name.empty() && name.back() == ' ') name.pop_back();
  return name;
}

int main()
{
  Fragment host, guest;
  build(host, "AAA", 1, 2, 0.0);
  build(guest, "BBB", 7, 3, 5.0);

  std::ostringstream out;
  check(guest.dumpMVM(out), "the guest model is written");

  std::istringstream in(out.str());
  check(host.restoreMVM(in, 1.0, false), "and read into a fragment that is not empty");
  check(host.numAtoms() == 5, "the atoms are appended, not replaced");
  if (host.numAtoms() != 5) return 1;

  check(residueOf(host, 0) == "AAA" && residueOf(host, 1) == "AAA",
        "the atoms that were there keep their own residue");
  check(residueOf(host, 2) == "BBB" && residueOf(host, 3) == "BBB" &&
        residueOf(host, 4) == "BBB",
        "and the model's atoms get the model's residue");
  check(host.atomRef(2)->getResidue() &&
        host.atomRef(2)->getResidue()->number() == 7,
        "with the model's residue number");

  //  The other per-atom blocks travel in the same records.
  check(host.atomRef(0)->atomName().find("C1") != std::string::npos &&
        host.atomRef(1)->atomName().find("C2") != std::string::npos,
        "the old atoms keep their atom names");
  check(host.atomRef(2)->atomName().find("C1") != std::string::npos &&
        host.atomRef(4)->atomName().find("C3") != std::string::npos,
        "the new atoms carry the model's atom names");
  check(host.atomRef(0)->getMass() == 12.0 && host.atomRef(1)->getMass() == 13.0,
        "the old atoms keep their masses");
  check(host.atomRef(2)->getMass() == 12.0 && host.atomRef(4)->getMass() == 14.0,
        "and the new atoms take the model's masses");

  //  A third model in the same fragment lands behind both.
  Fragment third;
  build(third, "CCC", 9, 1, -5.0);
  std::ostringstream third_out;
  third.dumpMVM(third_out);
  std::istringstream third_in(third_out.str());
  check(host.restoreMVM(third_in, 1.0, false), "a third model is read");
  check(host.numAtoms() == 6 && residueOf(host, 5) == "CCC" &&
        residueOf(host, 2) == "BBB" && residueOf(host, 0) == "AAA",
        "every model keeps the residues of its own atoms");

  printf("%s\n", fails ? "FAILED" : "all checks passed");
  return fails ? 1 : 0;
}
