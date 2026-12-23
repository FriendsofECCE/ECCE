// What a CIF leaves open (#595): disorder groups, deuterium, and ordered cells
// for partly occupied sites.
// Usage: cif_choices <tests/fixtures/cif/partial>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "util/Ecce.H"
#include "tdat/CifIO.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/TAtm.H"

using namespace std;

static int failures = 0;
static void check(bool ok, const string& what)
{
  cout << (ok ? "ok   " : "FAIL ") << what << endl;
  if (!ok) failures++;
}

static string dir;
static string notes;     // the warnings of the last load, one line

static string formula(const string& file, const string& options, bool& ok)
{
  ifstream in((dir + "/" + file).c_str());
  Fragment f;
  ok = in.good() && f.restoreCIF(in, true, 1, options, " ");
  notes.clear();
  for (const string& w : CifIO::takeWarnings()) notes += w + " ";
  map<string, int> n;
  for (int i = 0; i < f.numAtoms(); i++) n[f.atomRef(i)->atomicSymbol()]++;
  ostringstream os;
  for (auto& e : n) os << e.first << e.second << " ";
  return ok ? os.str() : CifIO::lastError();
}

static bool has(const string& s, const char *t) { return s.find(t) != string::npos; }

static void disorder()
{
  bool ok;
  string f = formula("disorder.cif", " ", ok);
  check(ok && f == "C4 F2 H2 O2 ", "default: one group of each assembly (" + f + ")");
  check(has(notes, "assembly A: kept group 2 (occupancy 0.60), left out group 1 (0.40)") &&
        has(notes, "assembly B: kept group 1 (occupancy 0.70)"),
        "the message names the groups: " + notes);
  check(!has(notes, "Partially"), "a kept group is not reported as partial");

  // The choice moves F3 from y = 1.2 to 3.2 A.
  for (int k = 0; k < 2; k++) {
    ifstream in((dir + "/disorder.cif").c_str());
    Fragment fr;
    CifIO::read(fr, in, false, k ? "disorder=A:1" : "");
    double y = -1;
    for (int i = 0; i < fr.numAtoms(); i++)
      if (string(fr.atomRef(i)->atomicSymbol()) == "F" &&
          fr.atomRef(i)->coordinates()[0] < 5) y = fr.atomRef(i)->coordinates()[1];
    check(fabs(y - (k ? 3.2 : 1.2)) < 1e-6, k ? "disorder=A:1 is group 1" : "default is group 2");
  }
  CifIO::takeWarnings();

  f = formula("disorder.cif", "disorder=C:1", ok);
  check(!ok && has(f, "no disorder group 'C:1'"), "an unknown assembly is refused: " + f);
  f = formula("disorder.cif", "colour=red", ok);
  check(!ok && has(f, "Unknown CIF import option"), "an unknown option is refused");

  ifstream in((dir + "/disorder.cif").c_str());
  CifIO::Choices c;
  check(CifIO::choices(in, c) && c.assemblies.size() == 2 &&
        c.assemblies[0].best == 1 && c.assemblies[1].best == 0 &&
        c.assemblies[0].groups[0].labels.size() == 2, "choices() lists the assemblies");

  f = formula("about_centre.cif", " ", ok);
  check(ok && f == "C1 N1 Na2 " && has(notes, "symmetry element"),
        "a group about a centre is placed once (" + f + ")");
}

static void deuterium()
{
  bool ok;
  string f = formula("d2o.cif", " ", ok);
  check(ok && f == "Dy1 H2 O1 Ti1 ", "D is H, Dy and Ti stay (" + f + ")");
  check(has(notes, "read as hydrogen (D1, D2)") && has(notes, "Isotopes are not kept"),
        "the message names the sites: " + notes);
  check(!has(notes, "Partially") && !has(notes, "no hydrogen"),
        "H and D sharing a position fill it");
}

static void ordering()
{
  bool ok;
  string f = formula("mixed_site.cif", " ", ok);
  check(ok && has(notes, "Partially occupied"), "default: majority species, as before (" + f + ")");
  ifstream in((dir + "/mixed_site.cif").c_str());
  CifIO::Choices c;
  check(CifIO::choices(in, c) && c.orderings.size() == 1 &&
        has(c.orderings[0].c_str(), "1 x 1 x 2 cell, arrangement 1, +0.00 eV (2 equivalent)") &&
        has(c.orderNote.c_str(), "point charges"), "choices() lists the ordered cell: " +
        (c.orderings.empty() ? c.orderNote : c.orderings[0]));
  f = formula("mixed_site.cif", "arrangement=1", ok);
  check(ok && f == "Cl2 Mg1 Na1 " && has(notes, "Partly occupied sites ordered") &&
        has(notes, "Na +1") && !has(notes, "Partially"), "arrangement=1 builds the cell (" + f + ")");
  f = formula("mixed_site.cif", "arrangement=3", ok);
  check(ok && has(notes, "does not exist"), "a number past the list warns: " + notes);
}

int main(int argc, char **argv)
{
  if (argc != 2) { cerr << "usage: cif_choices <fixture dir>" << endl; return 2; }
  dir = argv[1];
  Ecce::initialize();
  disorder();
  deuterium();
  ordering();
  cout << (failures ? "FAILED" : "PASSED") << endl;
  return failures ? 1 : 0;
}
