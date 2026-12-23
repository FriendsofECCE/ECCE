// Rotamers of small end groups (#643).  Without arguments: the starts, the
// ranking and the reading of an xtb result.  With --xtb PROGRAM also the whole
// of it for 2-methoxyphenol: the O-H...OCH3 rotamer comes first.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

#include "tdat/Rotamers.H"

using namespace rotamers;

static int failed = 0;
static void check(bool ok, const std::string& what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) failed++;
}

static double gap(const Coords& x, int i, int j)
{
  return sqrt(pow(x[i][0]-x[j][0], 2) + pow(x[i][1]-x[j][1], 2) + pow(x[i][2]-x[j][2], 2));
}

/// 2-methoxyphenol as SMILES gave it: O-H turned away from OCH3.
static Molecule guaiacol()
{
  Molecule m;
  auto add = [&](const char* s, double x, double y, double z, int to) {
    m.symbols.push_back(s);
    m.xyz.push_back(Vec{{x, y, z}});
    const int i = (int)m.xyz.size() - 1;
    if (to >= 0) m.bonds.push_back(std::make_pair(to, i));
    return i;
  };
  const double d = M_PI / 180;
  for (int i = 0; i < 6; i++)
    add("C", 1.395 * cos(60 * i * d), 1.395 * sin(60 * i * d), 0, i - 1);
  m.bonds.push_back(std::make_pair(5, 0));
  for (int i = 2; i < 6; i++)
    add("H", 2.48 * cos(60 * i * d), 2.48 * sin(60 * i * d), 0, i);
  const int o = add("O", 2.765, 0, 0, 0);
  add("H", 3.085, -0.905, 0, o);                       // away from C2
  const int q = add("O", 2.765 * 0.5, 2.765 * sin(60 * d), 0, 1);
  //  O-CH3 away from the O-H: towards H of C3.
  const double cx = 2.765 * 0.5 - 0.71, cy = 2.765 * sin(60 * d) + 1.235;
  const int c = add("C", cx, cy, 0, q);
  add("H", cx + 0.62, cy + 0.90, 0, c);
  add("H", cx - 0.63, cy + 0.10, 0.89, c);
  add("H", cx - 0.63, cy + 0.10, -0.89, c);
  return m;
}

int main(int argc, char** argv)
{
  const Molecule m = guaiacol();
  const std::vector<Group> groups = findGroups(m);
  check(groups.size() == 2, "two groups turn: OH and OCH3, not CH3");
  for (const Group& g : groups) printf("     %s\n", g.name.c_str());
  check(groups.size() == 2 && groups[0].name == "OH (O11 on C1)" &&
        groups[1].name == "OCH3 (O13 on C2)", "their names");
  Starts s = makeStarts(m, groups, 40);
  check(s.combinations == 4 && s.xyz.size() + s.clashing + s.duplicate == 4,
        "four combinations, all accounted for");
  check(!s.xyz.empty() && gap(s.xyz[0], 11, 12) > 3.0, "the drawn one is first");
  bool bridge = false;
  for (const Coords& x : s.xyz) if (gap(x, 11, 12) < 2.4) bridge = true;
  check(bridge, "O-H...O is among the starts");
  check(makeStarts(m, groups, 2).limited, "a limit is told");

  //  1,2-ethanediol: both OH on sp3 carbon, three torsions each.
  Molecule e;
  e.symbols = {"C", "C", "O", "O", "H", "H", "H", "H", "H", "H"};
  e.xyz = {{{0.76, 0, 0}}, {{-0.76, 0, 0}}, {{1.24, 1.34, 0}}, {{-1.24, -1.34, 0}},
           {{1.13, -0.52, 0.89}}, {{1.13, -0.52, -0.89}}, {{-1.13, 0.52, 0.89}},
           {{-1.13, 0.52, -0.89}}, {{2.2, 1.34, 0}}, {{-2.2, -1.34, 0}}};
  e.bonds = {{0,1},{0,2},{1,3},{0,4},{0,5},{1,6},{1,7},{2,8},{3,9}};
  s = makeStarts(e, findGroups(e), 40);
  check(s.combinations == 9 && s.duplicate == 5 && s.xyz.size() == 4,
        "glycol, O-C-C-O kept: 9 combinations, 4 different shapes");

  //  Ranking: relative energies, a duplicate and a broken bond dropped.
  std::vector<Rotamer> r(4);
  s = makeStarts(m, groups, 40);
  r[0].xyz = s.xyz[0]; r[0].energy = -100;
  r[1].xyz = s.xyz[1]; r[1].energy = -116;
  r[2].xyz = s.xyz[0]; r[2].energy = -100.1;
  r[3].xyz = s.xyz[0]; r[3].energy = -500; r[3].xyz[11][1] -= 2;
  r = rank(m, groups, r);
  check(r.size() == 2 && r[0].energy == 0 && fabs(r[1].energy - 15.9) < 1.e-6,
        "ranked, relative, without duplicate and broken molecule");

  if (argc == 3 && std::string(argv[1]) == "--xtb") {
    r.clear();
    for (const Coords& x : s.xyz) {
      std::ofstream("rotamer.xyz") << xyzText(m, x);
      remove("xtbopt.xyz");
      const std::string cmd = std::string("OMP_NUM_THREADS=1 '") + argv[2] +
          "' rotamer.xyz --gfn 2 --opt --chrg 0 --uhf 0 > rotamer.out 2>&1";
      Rotamer one;
      if (system(cmd.c_str()) == 0 &&
          readXtbopt("xtbopt.xyz", m.xyz.size(), one.xyz, one.energy)) r.push_back(one);
    }
    r = rank(m, groups, r);
    for (const Rotamer& x : r)
      printf("     %6.1f kJ/mol  H...O %.2f  %s\n", x.energy, gap(x.xyz, 11, 12),
             describe(groups, x).c_str());
    check(r.size() > 1 && gap(r[0].xyz, 11, 12) < 2.3 && r[1].energy > 5,
          "the O-H...OCH3 rotamer of 2-methoxyphenol comes first");
  }
  printf(failed ? "%d failed\n" : "all passed\n", failed);
  return failed ? 1 : 0;
}
