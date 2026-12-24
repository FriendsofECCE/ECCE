// Which structures get GROMACS' periodic molecules by default (#564): only
// those with a molecule that runs through the cell wall and meets itself.
//   endless_molecule_test            made structures
//   endless_molecule_test FILE.pdb   prints 1 or 0 for that file
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "tdat/FragmentSummary.H"

using std::string;

static int failures = 0;

static string cell(double a, double b, double c, double al = 90,
                   double be = 90, double ga = 90)
{
  char buf[100];
  snprintf(buf, sizeof buf, "CRYST1%9.3f%9.3f%9.3f%7.2f%7.2f%7.2f P 1           1\n",
           a, b, c, al, be, ga);
  return buf;
}

static string atom(int n, const char *name, double x, double y, double z)
{
  char buf[100];
  snprintf(buf, sizeof buf, "ATOM  %5d %-4s MOL A   1    %8.3f%8.3f%8.3f  1.00  0.00\n",
           n, name, x, y, z);
  return buf;
}

static void check(const string& pdb, bool expected, const char *what)
{
  std::istringstream is(pdb);
  FragmentSummary s;
  s.scanPDB(is);
  const bool ok = s.bondedAcrossCell() == expected;
  printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) failures++;
}

int main(int argc, char **argv)
{
  if (argc > 1) {
    std::ifstream in(argv[1]);
    FragmentSummary s;
    if (!in || !s.scanPDB(in)) return 2;
    printf("%d\n", s.bondedAcrossCell() ? 1 : 0);
    return 0;
  }
  string chain, half, bent;
  for (int i = 0; i < 20; i++) {
    chain += atom(i + 1, " C", i * 1.5, 5, 5 + (i % 2) * 0.5);
    if (i < 14) half += atom(i + 1, " C", fmod(20 + i * 1.5, 30), 5, 5);
  }
  check(cell(30, 20, 20) + chain, true, "a polymer that joins its own image");
  check(chain, false, "the same chain without a cell");
  check(cell(40, 20, 20) + chain, false, "the same chain in a longer cell");
  check(cell(30, 20, 20) + half, false, "a chain cut by the wall that ends");

  // A hydrogen bond O-H...O chain round the cell is no molecule.
  string water;
  for (int i = 0; i < 10; i++) {
    water += atom(2 * i + 1, " O", i * 2.8, 5, 5);
    water += atom(2 * i + 2, " H", i * 2.8 + 1.0, 5, 5);
  }
  check(cell(28, 20, 20) + water, false, "a chain of hydrogen bonds");

  // A square sheet of oxygen-bridged atoms in a triclinic cell, 2.0 A apart.
  string sheet;
  const double g = 60 * acos(-1.0) / 180;
  for (int i = 0; i < 6; i++)
    for (int j = 0; j < 6; j++)
      sheet += atom(6 * i + j + 1, i + j & 1 ? " O" : "Si",
                    2.0 * i + 2.0 * j * cos(g), 2.0 * j * sin(g), 10);
  check(cell(12, 12, 20, 90, 90, 60) + sheet, true, "a sheet in an oblique cell");
  check(cell(18, 18, 20, 90, 90, 60) + sheet, false, "the same sheet with free edges");
  printf("%d failure(s)\n", failures);
  return failures ? 1 : 0;
}
