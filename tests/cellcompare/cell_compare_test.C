// The Unit Cell panel's numbers against a hand calculation, with the stored
// silicon and sodium chloride examples and CIF files of the same crystals (#702).
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>

#include "tdat/CellCompare.H"
#include "tdat/CifIO.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/TAtm.H"

using namespace CellCompare;

static int bad = 0;
static void near(const char *what, double got, double want, double tol)
{
  if (std::fabs(got - want) > tol) { printf("FAIL %s: %.6f, expected %.6f\n", what, got, want); bad++; }
}
static void check(const char *what, bool ok) { if (!ok) { printf("FAIL %s\n", what); bad++; } }

static const Row *row(const Result& r, const std::string& name)
{
  for (const Row& x : r.rows) if (x.name.compare(0, name.size(), name) == 0) return &x;
  static const Row none = {"", NAN, NAN, 0};
  return &none;
}

static Side cif(const std::string& path)
{
  Side s;
  Fragment f;
  std::ifstream in(path.c_str());
  if (!CifIO::read(f, in, false) || !f.getLattice()) { check(path.c_str(), false); return s; }
  double a, b, c, al, be, ga;
  f.getLattice()->getLattice(a, b, c, al, be, ga);
  fromLengths(a, b, c, al, be, ga, s.cell);
  for (size_t i = 0; i < f.numAtoms(); i++) {
    const double w = f.atomRef(i)->occupancy() > 0 ? f.atomRef(i)->occupancy() : 1;
    s.atoms.push_back({f.atomRef(i)->atomicSymbol(), w});
    s.mass += w * f.atomRef(i)->getMass();
  }
  return s;
}

int main(int argc, char **argv)
{
  if (argc < 2) return 2;
  const std::string cifs = argv[1];

  // The last cell of tests/parsers/fixtures/qe/si_vcrelax.pwout: primitive,
  // 2 atoms, 41.36388 A^3.  Conventional edge: (4 * 41.36388)^(1/3).
  Side si;
  const double h = std::cbrt(4 * 41.36388) / 2;
  const Matrix v = {{-h, 0, h}, {0, h, h}, {-h, h, 0}};
  si.cell = fromVectors(v);
  si.atoms = {{"Si", 1}, {"Si", 1}};
  si.mass = 2 * 28.0855;
  si.hasEnergy = true;
  si.energy = -22.82437805 / 2;
  near("primitive volume", si.cell.volume, 41.36388, 1e-6);
  near("primitive angle", si.cell.alpha, 60, 1e-9);

  const Side siCif = cif(cifs + "/si.cif");          // a = 5.4309, 8 atoms
  Result r = compare(si, siCif, 2, 0);
  check("Si not refused", !r.refused && !r.note.empty());
  near("Si a, turned to the cubic cell", row(r, "a ")->value, std::cbrt(165.45552), 1e-6);
  near("Si a of the CIF", row(r, "a ")->ref, 5.4309, 1e-6);
  near("Si angle", row(r, "α")->value, 90, 1e-6);
  near("Si volume", row(r, "Volume (")->value, 165.45552, 1e-4);
  near("Si volume per atom", row(r, "Volume per")->value, 20.68194, 1e-5);
  near("Si volume per atom, CIF", row(r, "Volume per")->ref, 5.4309*5.4309*5.4309 / 8, 1e-5);
  near("Si density", row(r, "Density")->value, 56.171 * 1.6605390666 / 41.36388, 1e-3);
  // (5.48985 - 5.4309) / 5.4309 = 1.09 %
  check("Si per cent", format(r).find("+1.09") != std::string::npos);

  // The other way round the reference is the one that is turned.
  r = compare(siCif, si, 8, 0);
  near("Si, primitive reference", row(r, "a ")->ref, std::cbrt(165.45552), 1e-6);

  // sodium chloride: primitive cell against the CIF (a = 5.6402, 4 NaCl).
  const Side nacl = cif(cifs + "/nacl.cif");
  near("NaCl atoms", atomCount(nacl), 8, 1e-6);
  Side prim = nacl;
  const double a = nacl.cell.a, g = 1.02 * a / 2;
  const Matrix p = {{0, g, g}, {g, 0, g}, {g, g, 0}};
  prim.cell = fromVectors(p);
  prim.atoms = {{"Cl", 1}, {"Na", 1}};
  prim.mass = nacl.mass / 4;
  r = compare(prim, nacl, 1, 0);
  near("NaCl a", row(r, "a ")->value, 1.02 * a, 1e-6);
  near("NaCl volume per NaCl", row(r, "Volume per")->value, 1.061208 * a*a*a / 4, 1e-6);
  near("NaCl density ratio", row(r, "Density")->ref / row(r, "Density")->value, 1.061208, 1e-6);
  // energy per formula unit does not depend on the size of the cell
  prim.hasEnergy = true; prim.energy = -10;
  Side four = nacl; four.hasEnergy = true; four.energy = -40.004;
  check("NaCl energy", energyText(prim, four, 1, EnergyUnitChoice::KJ).find("+2.625 kJ/mol") != std::string::npos);

  // Another substance is refused with a sentence.
  r = compare(si, nacl, 2, 0);
  check("Si against NaCl", r.refused && r.rows.empty() && r.note.find("another substance") != std::string::npos);

  // A host with and without its guest, by hand: 4 CoO2 in 130 A^3 (32.5 each)
  // against 1 LiCoO2 in 32 A^3 is a change of 100 * (32 - 32.5) / 32.5 %.
  Side full, empty;
  fromLengths(4, 4, 2, 90, 90, 90, full.cell);
  full.atoms = {{"Li", 1}, {"Co", 1}, {"O", 1}, {"O", 1}};
  fromLengths(5, 5, 5.2, 90, 90, 90, empty.cell);
  for (int i = 0; i < 12; i++) empty.atoms.push_back({i % 3 ? "O" : "Co", 1});
  r = compare(full, empty, 1, 0);
  check("one row", !r.refused && r.rows.size() == 1);
  near("volume per CoO2 with Li", row(r, "Volume per CoO2")->value, 32, 1e-9);
  near("volume per CoO2 without", row(r, "Volume per CoO2")->ref, 32.5, 1e-9);
  check("in per cent", format(r).find("-1.54") != std::string::npos);
  // Lithium metal and an oxide share no host; nor do two oxides of titanium.
  Side li = full, tio2 = full, ti2o3 = full;
  li.atoms = {{"Li", 1}};
  ti2o3.atoms = {{"Ti", 1}, {"Ti", 1}, {"O", 1}, {"O", 1}, {"O", 1}};
  tio2.atoms = {{"Ti", 1}, {"O", 1}, {"O", 1}};
  check("metal against oxide", compare(li, full, 1, 0).refused);
  check("two oxides", compare(tio2, ti2o3, 1, 0).refused);

  // Same contents in a cell of another shape: only values per formula unit.
  Side slab = si;
  fromLengths(3.0, 3.0, 41.36388 / 9, 90, 90, 90, slab.cell);
  r = compare(si, slab, 2, 0);
  check("other shape", !r.refused && r.rows.size() == 2 && r.note.find("do not match") != std::string::npos);

  // Typed values.
  Side typed;
  check("one length", parse("5.43", typed.cell) && std::fabs(typed.cell.volume - 160.103007) < 1e-6);
  r = compare(si, typed, 2, 8);
  near("typed a", row(r, "a ")->value - row(r, "a ")->ref, std::cbrt(165.45552) - 5.43, 1e-6);
  near("typed density", row(r, "Density")->ref, 8 * 28.0855 * 1.6605390666 / 160.103007, 1e-6);
  Cell c;
  check("six numbers", parse("4.9, 4.9, 5.4, 90, 90, 120", c) && std::fabs(c.gamma - 120) < 1e-9);
  check("words", !parse("5.43 abc", c));
  check("two numbers", !parse("5.43 5.43", c));
  check("no cell", !parse("5 5 5 10 10 170", c));

  printf(bad ? "%d failures\n" : "PASS cell comparison\n", bad);
  return bad != 0;
}
