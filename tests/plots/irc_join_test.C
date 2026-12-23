// Joining IRC steps into one path (#1147), without wx.
#include <cstdio>
#include <cmath>
#include "IRCJoin.H"

using namespace ircjoin;
static int fails = 0;
static void check(bool ok, const char *what)
{
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) fails++;
}

static Frame molecule(double s)           // a bent chain; s stretches the first bond
{
  return Frame{{0, 0, 0}, {1.0 + s, 0, 0}, {1.6, 1.1, 0.1}, {-0.5, 0.9, 0.3}, {-0.4, -0.7, 0.8}};
}
static Frame moved(const Frame& f, double a, double b, const P& t)
{
  Frame o;
  for (const P& p : f) {
    const double x = std::cos(a) * p[0] - std::sin(a) * p[1], y = std::sin(a) * p[0] + std::cos(a) * p[1];
    const double yy = std::cos(b) * y - std::sin(b) * p[2], zz = std::sin(b) * y + std::cos(b) * p[2];
    o.push_back({x + t[0], yy + t[1], zz + t[2]});
  }
  return o;
}
static Step makeStep(const char *name, double s0, double s1, double e0, double e1, int n)
{
  Step s;
  s.name = name;
  s.symbols = {"C", "O", "H", "H", "H"};
  for (int i = 0; i < n; i++) {
    const double u = double(i) / (n - 1);
    s.coord.push_back(-1.0 + 2.0 * u);
    s.hartree.push_back(e0 + (e1 - e0) * u - 0.02 * std::sin(3.14159 * u));
    s.frames.push_back(moved(molecule(s0 + (s1 - s0) * u), 0.3 * i, 0.1 * i, {0.1 * i, 0, 0}));
  }
  return s;
}
static double jump(const Joined& j)
{
  double worst = 0;
  for (size_t i = 1; i < j.frames.size(); i++) {
    double d = 0;
    for (size_t k = 0; k < j.frames[i].size(); k++)
      for (int c = 0; c < 3; c++) d = std::max(d, std::fabs(j.frames[i][k][c] - j.frames[i - 1][k][c]));
    worst = std::max(worst, d);
  }
  return worst;
}

int main()
{
  // The fit itself.
  const Frame m = molecule(0), r = moved(m, 1.1, -0.7, {3, -2, 5});
  check(fit(m, r).rmsd < 1e-9, "a rotated and moved copy fits with rmsd 0");
  check(fit(r, molecule(0.3)).rmsd > 0.01, "a stretched molecule does not");

  const Step a = makeStep("a", 0.0, 0.6, -10.0, -10.05, 9);
  Step b = makeStep("b", 0.6, 1.2, -10.05, -10.02, 9);
  b.frames[0] = moved(a.frames.back(), 0.9, 0.4, {2, 2, 2});       // b starts where a ends
  Joined j;
  Link l;
  check(start(j, a), "the first step starts a path");
  check(add(j, b, Options(), l) && l.matched && !l.reversed, "the next step joins at its start");
  check(j.hartree.size() == 17, "the shared point is kept once");
  check(j.stepOf.front() == 0 && j.stepOf.back() == 1, "points know their step");
  check(jump(j) < 0.6, "no structure jumps from point to point");
  const std::vector<std::string> n = names(j);
  check(n.front() == "Reactant" && n.back() == "Product" && n[8] == "Intermediate", "ends and junction named");
  check(n[4] == "TS 1" && n[12] == "TS 2", "two TS are numbered");
  bool mono = true;
  for (size_t i = 1; i < j.x.size(); i++) mono = mono && j.x[i] >= j.x[i - 1];
  check(mono && j.x.front() == 0 && j.x.back() > 3.9 && j.x.back() < 4.1, "the path length runs on");

  // A step given product first is turned round; atom order differs.
  Step c = detail::reversedStep(b);
  c.name = "c";
  std::vector<int> perm = {0, 1, 4, 2, 3};
  Step cp = c;
  for (size_t i = 0; i < c.frames.size(); i++)
    for (size_t k = 0; k < 5; k++) cp.frames[i][k] = c.frames[i][perm[k]];
  for (size_t k = 0; k < 5; k++) cp.symbols[k] = c.symbols[perm[k]];
  Joined j2;
  start(j2, a);
  check(add(j2, cp, Options(), l) && l.matched && l.reversed, "a step from the product side is turned round");
  check(j2.hartree.size() == 17 && std::fabs(j2.hartree.back() - b.hartree.back()) < 1e-12, "the last point is b's product end");
  check(jump(j2) < 0.6, "atom order and direction fixed, no jump");

  // A gap.
  Step g = makeStep("g", 2.0, 3.0, -9.9, -9.8, 6);
  Joined j3;
  start(j3, a);
  check(!add(j3, g, Options(), l) && !l.matched && l.text.find("Gap") == 0 && j3.hartree.size() == 9,
        "a step that does not meet the end is said to leave a gap and is not added");
  Options acc;
  acc.acceptGap = true;
  check(add(j3, g, acc, l) && !l.matched && j3.hartree.size() == 15, "an accepted gap joins all points");
  // Remove the last step again.
  check(removeLast(j3) && j3.hartree.size() == 9 && j3.stepNames.size() == 1 && j3.links.empty() &&
        j3.x.size() == 9 && j3.stepOf.back() == 0 && j3.mark.size() == 9, "the last step comes off again");
  check(names(j3).back() == "Product" && !removeLast(j3), "its end is the product again; one step is not removed");
  check(add(j3, g, acc, l) && j3.hartree.size() == 15, "and it can be added anew");
  // Other atoms.
  Step h = a;
  h.symbols[0] = "N";
  check(!add(j3, h, acc, l), "other elements are refused");
  // Same ends on both: nearest by structure wins.
  std::printf("%s\n", fails ? "FAILED" : "all passed");
  return fails ? 1 : 0;
}
