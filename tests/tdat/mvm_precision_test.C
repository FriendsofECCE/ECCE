//  Fragment::dumpMVM writes fixed 10-decimal coordinates so stored structures
//  and generated input decks keep full coordinate precision (#1116).
#include <cmath>
#include <cstdio>
#include <ios>
#include <sstream>
#include <string>

#include "tdat/Fragment.H"
#include "tdat/TAtm.H"

static int failures = 0;

static void check(bool ok, const std::string& what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++failures;
}

int main()
{
  Fragment frag;
  const char* symbols[] = {"F", "C", "H"};
  const double xyz[][3] = {
    {-0.1424508249, -0.3920677660, 1.9715694506},
    {12.3456789012, -0.0001234567, 100.9876543210},
    {1.23e-16, 0.0, -0.0689570287},
  };
  for (int i = 0; i < 3; ++i) frag.addAtom(symbols[i], xyz[i]);
  frag.addBond(0, 1, 1.0);

  for (int pass = 0; pass < 2; ++pass) {
    const bool dumpAll = pass == 1;
    const std::string tag = dumpAll ? "dumpAll=true" : "dumpAll=false";

    std::ostringstream out;
    const std::streamsize precBefore = out.precision();
    const std::ios_base::fmtflags floatBefore = out.flags() & std::ios_base::floatfield;
    check(frag.dumpMVM(out, dumpAll), tag + ": dumpMVM succeeds");
    const std::string text = out.str();

    check(text.find("F -0.1424508249 -0.3920677660 1.9715694506\n") != std::string::npos,
          tag + ": TS coordinate kept to 10 decimals");
    check(text.find("C 12.3456789012 -0.0001234567 100.9876543210\n") != std::string::npos,
          tag + ": large and small coordinates kept to 10 decimals");
    check(text.find("H 0.0000000000 0.0000000000 -0.0689570287\n") != std::string::npos,
          tag + ": near-zero value written fixed without scientific notation");
    check(text.find("1 2 1.00000") != std::string::npos,
          tag + ": bond_list keeps default precision after atom_list");
    check(out.precision() == precBefore &&
          (out.flags() & std::ios_base::floatfield) == floatBefore,
          tag + ": stream precision and floatfield restored");

    std::istringstream in(text);
    Fragment restored;
    check(restored.restoreMVM(in, 1.0, false) && restored.numAtoms() == 3,
          tag + ": restoreMVM reads all three atoms");
    double maxErr = 0.0;
    for (int i = 0; i < 3 && restored.numAtoms() == 3; ++i) {
      const double* got = restored.atomRef(i)->coordinates();
      for (int k = 0; k < 3; ++k) {
        const double err = std::fabs(got[k] - xyz[i][k]);
        if (err > maxErr) maxErr = err;
      }
    }
    char msg[128];
    std::snprintf(msg, sizeof msg, "%s: round-trip max error %.2e < 1e-10 A",
                  tag.c_str(), maxErr);
    check(maxErr < 1e-10, msg);
  }

  return failures ? 1 : 0;
}
