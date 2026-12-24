// Numbers on the bonds (#576): reading "C1-O2", whether a structure is the
// one the numbers belong to, and which numbers fit on the screen.
#include <iostream>
#include "apps/builder/BondNumbers.H"

using namespace BondNumbers;

static int failures = 0;
static void check(bool good, const std::string& what)
{
  std::cout << (good ? "ok   " : "FAIL ") << what << "\n";
  if (!good) failures++;
}

int main()
{
  Pair p;
  check(parsePair("C1-O12", p) && p.i == 0 && p.j == 11 && p.a == "C" && p.b == "O",
        "C1-O12 is atoms 0 and 11");
  check(!parsePair("C1", p) && !parsePair("C-O2", p) && !parsePair("C0-O2", p) &&
        !parsePair("C1-O2x", p) && !parsePair("C1-C1", p), "other labels are refused");

  Pair co;
  parsePair("C1-O2", co);
  co.distance = 1.2;
  const double same[] = {0, 0, 0, 0, 1.2, 0}, moved[] = {0, 0, 0, 0, 1.25, 0};
  check(belongTo({co}, same, 2), "the structure of the table");
  check(!belongTo({co}, moved, 2), "another step of the geometry is not");
  check(!belongTo({co}, same, 1), "nor one with too few atoms");
  check(!belongTo({}, same, 2), "nor any structure without a table");

  auto label = [](int i, int j) { Label l; l.i = i; l.j = j; return l; };
  auto at = [](double x, double y, double z) { Point q; q.x = x; q.y = y; q.depth = z; return q; };
  std::vector<Label> l = {label(0, 1)};
  place(l, {at(0, 0, 0), at(100, 0, 0)}, 40, 14, 9);
  check(l[0].shown && l[0].x == 50 && l[0].y == 0, "on the middle of the bond");
  place(l, {at(0, 0, 0), at(20, 5, 1)}, 40, 14, 9);
  check(!l[0].shown, "a bond seen from its end has none");
  place(l, {at(0, 0, 0), at(100, 0, 0), at(52, 3, 5)}, 40, 14, 9);
  check(!l[0].shown, "nor one with an atom in front of or behind its middle");
  l = {label(0, 1), label(2, 3)};
  std::vector<Point> two = {at(0, 0, 9), at(100, 0, 9), at(0, 5, 1), at(100, 5, 1)};
  place(l, two, 40, 14, 9);
  check(!l[0].shown && l[1].shown, "of two that overlap the nearer is written");
  two[2].inView = false;
  place(l, two, 40, 14, 9);
  check(l[0].shown && !l[1].shown, "a bond behind the camera has none");
  return failures ? 1 : 0;
}
