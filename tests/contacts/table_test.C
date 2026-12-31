// The rows of the Contacts panel (#693): order, a chosen atom seen from both
// sides, and the exported text.  The rules themselves: parity_test.py.
#include "util/Contacts.H"

#include <cstdio>

using namespace Contacts;

static int fails = 0;
static void check(bool ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) fails++;
}

int main()
{
  // Na+ with a water at 2.30 Å; its H points at a second water's O, 1.90 Å on.
  const std::vector<Atom> a = {
    {"O", 2.30, 0, 0}, {"H", 2.30, 0.96, 0}, {"H", 2.60, -0.91, 0}, {"Na", 0, 0, 0},
    {"O", 2.30, 2.86, 0}, {"H", 2.90, 3.60, 0}, {"H", 1.70, 3.60, 0}};
  const std::vector<Row> t = table(a);
  check(t.size() == 2 && t[0].kind == Row::COORDINATION && t[0].centre == 3 &&
        t[0].partner == 0 && t[0].distance == 2.3 && t[0].molecule == "H2O" &&
        t[0].denticity == 1, "the ion and its water");
  check(t.size() == 2 && t[1].kind == Row::HBOND && t[1].centre == 0 && t[1].h == 1 &&
        t[1].partner == 4 && t[1].distance == 2.86 && t[1].distHA == 1.9 && t[1].angle == 0.,
        "the hydrogen bond, D...A first");

  const std::vector<Row> w = around(a, 0);
  check(w.size() == 4 && w[0].kind == Row::COVALENT && w[1].kind == Row::COVALENT &&
        w[2].kind == Row::COORDINATION && w[3].kind == Row::HBOND,
        "the water oxygen: two H, the ion, the hydrogen bond (by D...A)");
  check(around(a, 3).size() == 1 && around(a, 1).size() == 2, "the ion, and the H of the bond");
  check(around(a, -1).empty() && around(a, 7).empty() && table({}).empty(), "no atom");

  check(text(a, t, ',') ==
        "Centre,Partner,Distance (\xc3\x85; D...A of a hydrogen bond),Kind,"
        "Angle H-D...A (degrees),Hydrogen,Distance H...A (\xc3\x85),Molecule of partner,"
        "Denticity\n"
        "Na4,O1,2.300,coordination,,,,H2O,1\n"
        "O1,O5,2.860,hydrogen bond,0.0,H2,1.900,H2O,\n", "the CSV text");
  check(csvField("a,\"b\"") == "\"a,\"\"b\"\"\"", "a quoted field");
  check(element("FE2+") == "Fe" && element("HW1") == "H", "element symbols");

  // The one rule (util/HBondRule.H, #693): H...A beyond 2.01 Å, sulfur, a
  // chloride ion, the nearest image in a cell, the view's bonds and hidden atoms.
  const std::vector<Atom> b = {
    {"O", 0, 0, 0}, {"H", 0.96, 0, 0}, {"H", -0.24, 0.93, 0},      // donor water
    {"O", 3.2, 0, 0}, {"H", 3.79, 0.76, 0}, {"H", 3.79, -0.76, 0}, // acceptor 3.2 Å
    {"N", 0, 6, 0}, {"H", 1.01, 6, 0}, {"H", -0.34, 6.48, 0.83}, {"H", -0.34, 6.48, -0.83},
    {"S", 3.4, 6, 0}, {"H", 3.73, 7.3, 0}, {"H", 3.73, 6, 1.3},     // N-H...S, 3.4 Å
    {"Cl", 0, 12.1, 0}, {"O", -3.0, 12.1, 0}, {"H", -2.04, 12.1, 0}, {"H", -3.24, 13.03, 0}};
  std::vector<HBond> hb = hbonds(b);
  auto has = [&](const std::vector<HBond>& v, int d, int a) {
    for (const HBond& x : v) if (x.donor == d && x.acceptor == a) return true;
    return false;
  };
  check(hb.size() == 3 && has(hb, 0, 3) && has(hb, 6, 10) && has(hb, 14, 13),
        "O-H...O at H...A 2.24, N-H...S, O-H...Cl-");
  check(hb.size() == 3 && hb[0].distDA == 3.2 && hb[0].distHA == 2.24 && hb[0].angle == 0.,
        "D...A, H...A and the angle H-D...A");
  HBondOptions tight;
  tight.maxDistance = 3.3;
  check(hbonds(b, tight).size() == 2, "D...A at most 3.3 Å drops N-H...S");
  HBondOptions noIons;
  noIons.halides = false;
  check(hbonds(b, noIons).size() == 2, "no ions: no O-H...Cl-");
  HBondOptions hide;
  hide.hidden.assign(b.size(), 0);
  hide.hidden[3] = 1;
  check(hbonds(b, hide).size() == 2 && !has(hbonds(b, hide), 0, 3), "a hidden acceptor");
  // Across the face x = 12 of a 12 Å cube: donor at x 11, acceptor at x 1.9.
  const std::vector<Atom> c = {
    {"O", 11.0, 2, 2}, {"H", 11.96, 2, 2}, {"H", 10.76, 2.93, 2},
    {"O", 1.9, 2, 2}, {"H", 2.49, 2.76, 2}, {"H", 2.49, 1.24, 2}};
  HBondOptions cell;
  cell.lattice = {12, 0, 0, 0, 12, 0, 0, 0, 12};
  hb = hbonds(c, cell);
  check(hbonds(c).empty() && hb.size() == 1 && hb[0].donor == 0 && hb[0].acceptor == 3 &&
        hb[0].distDA == 2.9 && hb[0].image[0] > 2.89 && hb[0].image[0] < 2.91,
        "across a face of the cell, to the nearest image");
  // The view's bonds: H1 drawn on nothing is no donor's hydrogen.
  HBondOptions drawn;
  drawn.bonds = {{2}, {}, {0}, {4, 5}, {3}, {3}};
  check(hbonds(c, drawn).empty(), "a hydrogen without a drawn bond donates nothing");
  return fails ? 1 : 0;
}
