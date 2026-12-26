//  Fragment::dumpMVM writes fixed 10-decimal coordinates so stored structures
//  and generated input decks keep full coordinate precision (#1116), and the
//  other writers on the same paths keep them too (#1412): lattice vectors,
//  the symmetry helpers' input (Clean, Generate Full Molecule, the lattice
//  Generate) and the QST/NEB-TS structure files.
//
//  The symmetry part needs ECCE_HOME/bin with cleansym, genmol and
//  genmollat (CMakeLists links them into the test's ECCE_HOME).
#include <cmath>
#include <cstdio>
#include <ios>
#include <sstream>
#include <string>
#include <vector>

#include "dsm/QstStructures.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/SymmetryOps.H"
#include "tdat/TAtm.H"

static int failures = 0;

static void check(bool ok, const std::string& what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++failures;
}

static bool near(const double* got, const double* want, double sign = 1.0)
{
  for (int k = 0; k < 3; ++k)
    if (std::fabs(got[k] - sign * want[k]) >= 1e-10) return false;
  return true;
}

static double maxDiff(const double* got, const double* want, double sign)
{
  double m = 0.0;
  for (int k = 0; k < 3; ++k)
    m = std::fmax(m, std::fabs(got[k] - sign * want[k]));
  return m;
}

static void checkNear(const double* got, const double* want, double sign,
                      const std::string& what)
{
  char msg[64];
  std::snprintf(msg, sizeof msg, " (max error %.1e)", maxDiff(got, want, sign));
  check(near(got, want, sign), what + msg);
}

static const double V[3] = {1.2345678901, 0.9876543210, -0.5432109876};

static void latticeAndStream()
{
  Fragment frag;
  frag.addAtom("H", V);
  const double he[3] = {-0.0, -1e-12, 2.0};
  frag.addAtom("He", he);
  frag.setLattice(new LatticeDef(1, 1, 1, 90, 90, 90));
  frag.getLattice()->assign(MPoint(4.1234567891, 0.0, 0.0),
                            MPoint(1.2345678901, 3.9876543210, -0.0),
                            MPoint(0.1111111111, 0.2222222222, 5.5555555555));

  std::ostringstream out;
  const std::ios_base::fmtflags before = out.flags();
  const std::streamsize precBefore = out.precision();
  check(frag.dumpMVM(out, false), "lattice: dumpMVM succeeds");
  const std::string text = out.str();
  check(text.find("lattice_vectors: \n4.1234567891 0.0000000000 0.0000000000\n"
                  "1.2345678901 3.9876543210 0.0000000000\n"
                  "0.1111111111 0.2222222222 5.5555555555\n") != std::string::npos,
        "lattice: vectors written with 10 decimals, -0.0 as 0.0000000000");
  check(text.find("He 0.0000000000 0.0000000000 2.0000000000\n") != std::string::npos,
        "atoms: -0.0 and -1e-12 written as 0.0000000000");
  check(text.find("-0.0000000000") == std::string::npos,
        "no -0.0000000000 anywhere");
  check(out.flags() == before && out.precision() == precBefore,
        "caller's stream flags (showpoint too) and precision unchanged");

  std::istringstream in(text);
  Fragment restored;
  check(restored.restoreMVM(in, 1.0, false) && restored.getLattice() != 0,
        "lattice: restoreMVM reads the cell back");
  if (restored.getLattice()) {
    std::vector<MPoint>* v = restored.getLattice()->toVectors();
    const double want[3] = {1.2345678901, 3.9876543210, 0.0};
    const double got[3] = {(*v)[1].x(), (*v)[1].y(), (*v)[1].z()};
    checkNear(got, want, 1.0, "lattice: round trip keeps 10 decimals");
    delete v;
  }
}

static void symmetryPaths()
{
  try {
    // Symmetry > Clean: an exact Ci pair comes back unchanged.
    Fragment frag;
    frag.addAtom("C", V);
    const double m[3] = {-V[0], -V[1], -V[2]};
    frag.addAtom("C", m);
    SymmetryOps::clean(frag, 0.01, "Ci");
    check(frag.numAtoms() == 2, "cleansym: two atoms");
    if (frag.numAtoms() == 2) {
      checkNear(frag.atomRef(0)->coordinates(), V, 1.0, "cleansym: atom 1 keeps 10 decimals");
      checkNear(frag.atomRef(1)->coordinates(), V, -1.0, "cleansym: atom 2 keeps 10 decimals");
    }
  } catch (...) {
    check(false, "cleansym: no exception");
  }
  for (int pass = 0; pass < 2; ++pass) {
    const std::string tag = pass ? "genmol (SymmetryOps::generateFragment)"
                                 : "genmol (Fragment::generateFullMolecule)";
    try {
      Fragment frag;
      frag.addAtom("C", V);
      frag.pointGroup("CI");
      frag.drawn(Fragment::Drawn::UNIQUE_PART);
      if (pass) SymmetryOps::generateFragment(frag, 0.01);
      else check(frag.generateFullMolecule(), tag + ": succeeds");
      check(frag.numAtoms() == 2, tag + ": the inversion image is added");
      if (frag.numAtoms() == 2) {
        checkNear(frag.atomRef(0)->coordinates(), V, 1.0, tag + ": original keeps 10 decimals");
        checkNear(frag.atomRef(1)->coordinates(), V, -1.0, tag + ": image keeps 10 decimals");
      }
    } catch (...) {
      check(false, tag + ": no exception");
    }
  }
  try {
    // The Builder's lattice Generate: fractional coordinates through genmollat.
    Fragment frag;
    frag.setLattice(new LatticeDef(1, 1, 1, 90, 90, 90));
    frag.getLattice()->assign(MPoint(10.1234567891, 0.0, 0.0),
                              MPoint(0.0, 9.8765432109, 0.0),
                              MPoint(0.0, 0.0, 8.7654321098));
    const double c[3] = {V[0], V[1], -V[2]};
    frag.addAtom("C", c);
    frag.pointGroup("P1");
    SymmetryOps::generateLatticeFragment(frag, 0.1);
    check(frag.numAtoms() == 1, "genmollat: one atom in P1");
    if (frag.numAtoms() == 1)
      checkNear(frag.atomRef(0)->coordinates(), c, 1.0, "genmollat: keeps 10 decimals");
  } catch (...) {
    check(false, "genmollat: no exception");
  }
}

static void qstFiles()
{
  const std::vector<std::string> el = {"C", "H"};
  const std::vector<double> xyz = {V[0], V[1], V[2], -0.0, -1e-12, 12.3456789012};
  std::ostringstream frag, xyzText;
  qstWriteFragText(frag, "Product", el, xyz);
  qstWriteXyzText(xyzText, "Product", el, xyz);
  const std::string rows = "C 1.2345678901 0.9876543210 -0.5432109876\n"
                           "H 0.0000000000 0.0000000000 12.3456789012\n";
  check(frag.str() == "ecce\nnum_atoms: 2\ntitle: Product\n"
                      "atom_info: symbol x y z\natom_list:\n" + rows,
        "QST .frag: 10 decimals, as the reactant");
  check(xyzText.str() == "2\nProduct\n" + rows,
        "NEB-TS .xyz: 10 decimals, as the reactant");
}

// A box of argon has no bonds; Launch stores it from such a file (ECCE-MD).
static void checkNoBonds()
{
  const std::string head = "title: filled box\ntype: molecule\nnum_atoms: 2\n"
      "atom_info: symbol cart\natom_list:\nAr 1 1 1\nAr 5 5 5\n";
  const char* sound[] = {"", "num_bonds: 0\n", "num_bonds: 0\nbond_list:\n"};
  for (const char* tail : sound) {
    std::istringstream in(head + tail);
    Fragment box;
    check(box.restoreMVM(in, 1.0, false) && box.numAtoms() == 2,
          "no bonds: two atoms are read with '" + std::string(tail) + "'");
  }
  std::istringstream in(head + "bond_list:\n1 2 1\n");
  Fragment box;
  check(!box.restoreMVM(in, 1.0, false), "a bond list without its count is refused");
}


int main()
{
  checkNoBonds();
  latticeAndStream();
  symmetryPaths();
  qstFiles();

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
