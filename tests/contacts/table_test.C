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
        t[1].partner == 4 && t[1].distance == 1.9 && t[1].angle == 180., "the hydrogen bond");

  const std::vector<Row> w = around(a, 0);
  check(w.size() == 4 && w[0].kind == Row::COVALENT && w[1].kind == Row::COVALENT &&
        w[2].kind == Row::HBOND && w[3].kind == Row::COORDINATION,
        "the water oxygen: two H, the hydrogen bond, the ion");
  check(around(a, 3).size() == 1 && around(a, 1).size() == 2, "the ion, and the H of the bond");
  check(around(a, -1).empty() && around(a, 7).empty() && table({}).empty(), "no atom");

  check(text(a, t, ',') ==
        "Centre,Partner,Distance (\xc3\x85),Kind,Angle D-H...A (degrees),Hydrogen,"
        "Distance D...A (\xc3\x85),Molecule of partner,Denticity\n"
        "Na4,O1,2.300,coordination,,,,H2O,1\n"
        "O1,O5,1.900,hydrogen bond,180.0,H2,2.860,H2O,\n", "the CSV text");
  check(csvField("a,\"b\"") == "\"a,\"\"b\"\"\"", "a quoted field");
  check(element("FE2+") == "Fe" && element("HW1") == "H", "element symbols");
  return fails ? 1 : 0;
}
