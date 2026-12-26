// #704: columns of the split density of states, atoms of two cells matched by position.
#include "util/PeriodicParts.H"
#include <cmath>
#include <cstdio>
using namespace periodicparts;
static int bad = 0;
static void check(bool ok, const char *what) { printf("  %s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }

int main()
{
  const std::vector<std::string> labels = {"Mg/Mg1/s", "Mg/Mg1/p", "O/O1/s", "O/O1/p", "O/O2/p"};
  auto g = groups(labels, ELEMENT, "");
  check(g.size() == 2 && g[1].name == "O" && g[1].columns.size() == 3, "one curve per element");
  g = groups(labels, SITE, "O");
  check(g.size() == 2 && g[0].name == "O1" && g[1].columns == std::vector<int>{4}, "sites of one element");
  g = groups(labels, SHELL, "");
  check(g.size() == 2 && g[1].name == "p" && g[1].columns.size() == 3, "shells of all");
  check(groups({"Fe1", "Fe2"}, SITE, "Fe").size() == 2 && groups({"Fe1"}, SHELL, "").empty(), "labels without a shell");
  check(heldWords(held({0, 1, 2}, {1, 1, 5}, {0.9, 0.9, 0}, 1)).find("90 %") != std::string::npos && heldWords(1).empty(),
        "what the parts hold of the filled states");

  // MgO against the same cell 1 % longer, in another order, across the border, with one Na.
  Cell a, b;
  a.rows = {{{{4.21, 0, 0}}, {{0, 4.21, 0}}, {{0, 0, 4.21}}}};
  b.rows = {{{{4.25, 0, 0}}, {{0, 4.25, 0}}, {{0, 0, 4.25}}}};
  a.atoms = {{"Mg", "Mg1", {{0, 0, 0}}, 1.0}, {"O", "O1", {{2.105, 0, 0}}, -1.0}, {"O", "O2", {{0, 2.105, 0}}, -1.0}};
  b.atoms = {{"Na", "Na1", {{1, 1, 1}}, 0.8}, {"O", "x", {{0, 2.125, 4.24}}, -1.3}, {"O", "y", {{2.125, 0, 0}}, -1.1}, {"Mg", "z", {{4.2, 0, 0}}, 0.6}};
  Difference d = chargeDifference(a, b, 0.5);
  check(d.pairs.size() == 3 && d.pairs[0].b == 3 && d.pairs[1].b == 2 && d.pairs[2].b == 1 && d.pairs[0].distance < 0.06, "matched through the border");
  check(d.onlyA.empty() && d.onlyB == std::vector<int>{0}, "the added ion apart");
  check(d.elements.size() == 2 && std::fabs(d.elements[1].change + 0.4) < 1e-9 && d.sites.size() == 3, "sums by element and site");
  check(json(d, a, b).find("\"only_b\": [{\"element\": \"Na\"") != std::string::npos, "JSON");
  b.rows[0][0] = 8.5;
  check(!chargeDifference(a, b, 0.5).problem.empty(), "a supercell is refused");
  return bad;
}
