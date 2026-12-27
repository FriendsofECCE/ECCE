// Pocket detection (#1320).  Usage: pocketfinder_test [1iep.pdb]
//  - synthetic: a hollow shell of atoms must give one pocket at its centre; a
//    lone small molecule must give none (an enclosure measure has an exact oracle)
//  - 1iep (ABL kinase + imatinib): the ligand site is recovered once the
//    ligand is ignored.  Exit 77 when the fixture is absent.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "dock/PocketFinder.H"
#include "tdat/Fragment.H"
#include "tdat/Residue.H"
#include "tdat/TAtm.H"

using namespace std;
using namespace PocketFinder;

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { ++failures; \
  fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
  fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); } } while (0)

static double dist(const array<double,3>& a, const double *b)
{ return sqrt((a[0]-b[0])*(a[0]-b[0]) + (a[1]-b[1])*(a[1]-b[1]) + (a[2]-b[2])*(a[2]-b[2])); }

static void synthetic()
{
  // Carbon atoms on a sphere of radius 8 A, about 1.8 A apart: closed cavity.
  Fragment shell;
  const double R = 8.0;
  for (int i = -10; i <= 10; i++) for (int j = -10; j <= 10; j++) for (int k = -10; k <= 10; k++) {
    double x = i*1.5, y = j*1.5, z = k*1.5, r = sqrt(x*x + y*y + z*z);
    if (r < R - 0.75 || r > R + 0.75) continue;
    double c[3] = { x, y, z };
    shell.addAtom("C", c);
  }
  Result res = findPockets(shell);
  CHECK(res.pockets.size() == 1, "shell: %d pockets, expected 1", (int)res.pockets.size());
  if (!res.pockets.empty()) {
    const double o[3] = { 0, 0, 0 };
    CHECK(dist(res.pockets[0].centre, o) < 1.0, "shell: centre %.2f from origin",
          dist(res.pockets[0].centre, o));
    CHECK(res.pockets[0].volume > 300, "shell: volume %.0f", res.pockets[0].volume);
    CHECK(res.pockets[0].hi[0] < R, "shell: pocket extends outside the shell");
  }
  CHECK(res.radiusFromCovalent == 0 && res.radiusFromDefault == 0, "carbon needs no fallback");

  // Ethane-sized molecule: nothing encloses anything.
  Fragment small;
  const double a[3] = { 0, 0, 0 }, b[3] = { 1.5, 0, 0 }, c[3] = { 2.3, 1.2, 0 };
  small.addAtom("C", a); small.addAtom("C", b); small.addAtom("O", c);
  CHECK(findPockets(small).pockets.empty(), "small molecule gave a pocket");

  // An element with no vdW entry must still occupy space and be reported.
  Fragment odd;
  const double o0[3] = { 0, 0, 0 };
  odd.addAtom("X", o0);
  Result r2 = findPockets(odd);
  CHECK(r2.radiusFromCovalent + r2.radiusFromDefault == 1 && !r2.fallbackElements.empty(),
        "dummy atom: fallback not counted (%d,%d)", r2.radiusFromCovalent, r2.radiusFromDefault);
}

static int real(const string& path)
{
  ifstream in(path);
  if (!in) { printf("SKIP: %s not found\n", path.c_str()); return 77; }
  Fragment f;
  if (!f.restorePDB(in, 1.0, false, 1, " ", true, false, " ", false)) {
    fprintf(stderr, "FAIL: cannot read %s\n", path.c_str()); return 1;
  }
  // Ligand heavy atoms: imatinib (STI) in chain A.  Residue names come padded to 4.
  vector<const double*> lig;
  double cen[3] = { 0, 0, 0 };
  for (size_t i = 0; i < f.numAtoms(); i++) {
    TAtm *t = f.atomRef((int)i);
    if (t->getResidue() && t->getResidue()->name().compare(0, 3, "STI") == 0 &&
        t->getResidue()->chain() == 'A' && t->atomicNumber() > 1) {
      lig.push_back(t->coordinates());
      for (int k = 0; k < 3; k++) cen[k] += t->coordinates()[k];
    }
  }
  CHECK(lig.size() > 25, "STI atoms found: %d", (int)lig.size());
  for (int k = 0; k < 3; k++) cen[k] /= lig.size();

  Result res = findPockets(f);
  printf("1iep: %d pockets, ignored %d ligand atoms, %d water\n", (int)res.pockets.size(),
         res.atomsIgnoredLigand, res.atomsIgnoredWater);
  for (size_t i = 0; i < res.pockets.size() && i < 3; i++) {
    const Pocket& p = res.pockets[i];
    printf("  #%d score %.1f volume %.0f centre-to-ligand %.1f A, %d lining residues\n",
           (int)i + 1, p.score, p.volume, dist(p.centre, cen), (int)p.lining.size());
    // Open question on kFacingMax: a flat cap of the most-contacting residues,
    // or a cut relative to the best one, which would follow the pocket's size.
    // Measured rather than argued; this changes nothing, it only reports.
    int best = 0, flat = 0, half = 0;
    for (const LiningResidue& l : p.lining) {
      if (l.contacts > best) best = l.contacts;
      if (l.facing) flat++;
    }
    for (const LiningResidue& l : p.lining)
      if (best > 0 && l.contacts * 2 >= best) half++;
    // The flat cap takes the most-contacting residues; the polar keep-rule adds any
    // residue in N/O contact with the ligand, which is what `facing` now holds.
    int cap = (int)std::min(p.lining.size(), kFacingMax);
    printf("     facing: flat cap %d, at least half of the best (%d points) %d,"
           " with keep-rule %d (+%d)\n", cap, best, half, flat, flat - cap);
  }
  CHECK(res.atomsIgnoredLigand >= (int)lig.size(), "ligand not ignored (%d)", res.atomsIgnoredLigand);
  CHECK(!res.pockets.empty(), "no pockets in 1iep");
  if (res.pockets.empty()) return 1;
  // Ranking is not reliable (see PocketFinder.H): require the ligand site among the top five.
  int rank = 0;
  for (size_t i = 0; i < res.pockets.size() && i < 5; i++)
    if (dist(res.pockets[i].centre, cen) < 8.0) { rank = (int)i + 1; break; }
  CHECK(rank > 0, "no pocket within 8 A of the ligand in the top five");
  if (!rank) return 1;
  const Pocket& site = res.pockets[rank - 1];
  // Fraction of ligand heavy atoms with a site-pocket point within 2 A.
  int covered = 0;
  for (const double *q : lig)
    for (const auto& pt : site.pointCoords)
      if (dist(pt, q) < 2.0) { covered++; break; }
  printf("  ligand site is pocket #%d, covers %d of %d ligand atoms within 2 A\n", rank, covered,
         (int)lig.size());
  CHECK(covered >= (int)lig.size() / 2, "ligand-site pocket covers only %d of %d ligand atoms",
        covered, (int)lig.size());
  CHECK(site.lining.size() >= 8, "lining residues: %d", (int)site.lining.size());
  // The hinge methionine touches too few pocket points to make the flat cap; it is
  // drawn only because of the polar keep-rule, so this is the thing to pin.
  bool met318 = false;
  for (const LiningResidue& l : site.lining)
    if (l.name == "MET" && l.number == 318 && l.facing) met318 = true;
  CHECK(met318, "MET318 is not among the facing residues of the ligand pocket");
  return 0;
}

//  PDB SITE records (#1320): read, kept through the MVM round trip, and used to
//  name a pocket.  1IEP names eight sites; AC7 and AC8 are the imatinib sites of
//  the two chains, 20 and 19 residues.
static int sites(const string& path)
{
  ifstream in(path);
  if (!in) { printf("SKIP: %s not found\n", path.c_str()); return 77; }
  Fragment f;
  if (!f.restorePDB(in, 1.0, false, 1, " ", true, false, " ", false)) {
    fprintf(stderr, "FAIL: cannot read %s\n", path.c_str()); return 1;
  }
  CHECK(f.sites().size() == 8, "1iep: %d SITE records, expected 8", (int)f.sites().size());
  const Fragment::Site *ac7 = 0;
  for (const Fragment::Site& st : f.sites()) if (st.name == "AC7") ac7 = &st;
  CHECK(ac7 != 0, "1iep: no site named AC7");
  if (ac7) {
    //  AC7 runs over five SITE lines: the continuations must join the first, not
    //  start sites of their own.
    CHECK(ac7->residues.size() == 20, "AC7: %d residues, expected 20",
          (int)ac7->residues.size());
    bool leu248 = false, cl2 = false;
    for (const Fragment::SiteResidue& r : ac7->residues) {
      if (r.name == "LEU" && r.number == 248 && r.chain == 'A') leu248 = true;
      if (r.name == "CL" && r.number == 2 && r.chain == 'A') cl2 = true;
    }
    CHECK(leu248, "AC7: LEU 248 A missing");
    CHECK(cl2, "AC7: CL 2 A missing (a two-letter name is right-justified in the field)");
  }

  //  A stored structure must still know its sites: they go through MVM, which is
  //  what a calculation keeps, not the PDB file.
  {
    std::ostringstream out;
    Fragment copy(f);
    CHECK(copy.sites().size() == f.sites().size(), "copy lost the sites (%d)",
          (int)copy.sites().size());
    CHECK(f.dumpMVM(out), "dumpMVM failed");
    Fragment back;
    std::istringstream again(out.str());
    CHECK(back.restoreMVM(again, 1.0, false), "restoreMVM failed");
    CHECK(back.sites().size() == f.sites().size(), "round trip: %d sites, expected %d",
          (int)back.sites().size(), (int)f.sites().size());
    bool same = back.sites().size() == f.sites().size();
    for (size_t i = 0; same && i < f.sites().size(); i++) {
      same = back.sites()[i].name == f.sites()[i].name &&
             back.sites()[i].residues.size() == f.sites()[i].residues.size();
      for (size_t j = 0; same && j < f.sites()[i].residues.size(); j++) {
        const Fragment::SiteResidue& a = f.sites()[i].residues[j];
        const Fragment::SiteResidue& b = back.sites()[i].residues[j];
        same = a.name == b.name && a.number == b.number && a.chain == b.chain &&
               a.insertCode == b.insertCode;
      }
    }
    CHECK(same, "round trip changed the sites");
  }

  //  Lines as a PDB written on Windows has them (CR LF), with the entry name in
  //  columns 73-80 that an unbounded parser reads as a fifth residue, and the
  //  same file read twice to see that a site is not listed twice over.
  {
    const char *pdb =
      "SITE     1 BS1  2 ALA A  10  GLY A  11                        XYZ C  99\r\n"
      "SITE     2 BS1  2 SER B  12                                                 \r\n"
      "ATOM      1  N   ALA A  10      11.000  12.000  13.000  1.00  0.00           N\r\n"
      "ATOM      2  CA  ALA A  10      12.000  12.000  13.000  1.00  0.00           C\r\n"
      "END\r\n";
    Fragment w;
    std::istringstream in1(pdb);
    CHECK(w.restorePDB(in1, 1.0, false, 1, " ", true, false, " ", false),
          "CRLF fixture: restorePDB failed");
    CHECK(w.sites().size() == 1, "CRLF fixture: %d sites, expected 1", (int)w.sites().size());
    if (w.sites().size() == 1) {
      const Fragment::Site& st = w.sites()[0];
      CHECK(st.name == "BS1", "CRLF fixture: site named '%s'", st.name.c_str());
      //  Two on the first line -- the count says two, and only four residues fit
      //  a SITE record, so the XYZ past them is not one -- and one on the
      //  continuation line.
      CHECK(st.residues.size() == 3, "CRLF fixture: %d residues, expected 3",
            (int)st.residues.size());
      bool clean = true;
      for (const Fragment::SiteResidue& r : st.residues)
        if (r.insertCode == '\r' || r.chain == '\r' || r.name == "XYZ") clean = false;
      CHECK(clean, "CRLF fixture: a CR or the entry name was read as a field");
    }
    //  The same file again into the same fragment: the site must not grow.
    std::istringstream in2(pdb);
    w.restorePDB(in2, 1.0, false, 1, " ", true, false, " ", false);
    CHECK(w.sites().size() == 1 && w.sites()[0].residues.size() == 3,
          "read twice: %d sites, %d residues", (int)w.sites().size(),
          w.sites().empty() ? 0 : (int)w.sites()[0].residues.size());
  }

  //  The detector ranks the real site first only about 40% of the time; a SITE
  //  record says which it is, so a pocket covering one must come first.
  Result res = findPockets(f);
  CHECK(!res.pockets.empty(), "no pockets in 1iep");
  if (res.pockets.empty()) return 1;
  CHECK(!res.pockets[0].site.empty(), "the first pocket is not one of the file's sites");
  int named = 0;
  for (const Pocket& p : res.pockets) if (!p.site.empty()) named++;
  printf("1iep: %d of %d pockets carry a SITE name; first is %s (%.0f%%)\n", named,
         (int)res.pockets.size(), res.pockets[0].site.c_str(),
         100 * res.pockets[0].siteFraction);
  //  AC1 names one water and AC2/AC3 two residues, one of them the ligand that the
  //  finder removes: too little to claim a pocket.  Only the real sites may match.
  for (const Pocket& p : res.pockets)
    CHECK(p.site != "AC1", "AC1 (one water) was matched to a pocket");
  //  With the sites off, the same run must still work -- and need not rank the
  //  site first, which is the whole reason the records are worth reading.
  Options bare;
  bare.useSites = false;
  Result plain = findPockets(f, bare);
  CHECK(plain.pockets.size() == res.pockets.size(), "useSites changed how many pockets");
  for (const Pocket& p : plain.pockets)
    CHECK(p.site.empty(), "useSites=false still named a pocket %s", p.site.c_str());
  return 0;
}

int main(int argc, char **argv)
{
  synthetic();
  const string path = argc > 1 ? argv[1] : "tests/dock/fixtures/1iep.pdb";
  int rc = real(path);
  const int rc2 = sites(path);
  if (rc == 0) rc = rc2;
  if (failures) return 1;
  return rc;
}
