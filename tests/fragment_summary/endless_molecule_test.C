// Which structures get GROMACS' periodic molecules by default (#564): only
// those with a molecule that runs through the cell wall and meets itself.
//   endless_molecule_test            made structures, and with ECCE_HOME set
//                                    the unit cells and GROMACS boxes of the tree
//   endless_molecule_test FILE.pdb   prints 1 or 0 for that file
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "tdat/FragmentSummary.H"
#include "tdat/InteractionModel.H"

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

static string slurp(const string& path)
{
  std::ifstream in(path.c_str());
  std::ostringstream os;
  os << in.rdbuf();
  return os.str();
}

/** A .gro file as the PDB the GROMACS editor makes of it: a box in nm, or the
 *  three vectors, and waters named SOL or as given. */
static string groPdb(const string& path, const string& residue, char hydrogen)
{
  std::istringstream in(slurp(path));
  string line, atoms;
  std::getline(in, line);
  std::getline(in, line);
  const int n = atoi(line.c_str());
  for (int i = 0; i < n && std::getline(in, line); i++) {
    string name = line.substr(10, 5);
    name.erase(0, name.find_first_not_of(' '));
    if (name[0] == 'H') name[0] = hydrogen;
    char buf[120];
    snprintf(buf, sizeof buf,
             "ATOM  %5d  %-3.3s %-4.4s %4d    %8.3f%8.3f%8.3f  1.00  0.00          %2c\n",
             i + 1, name.c_str(), residue.c_str(), atoi(line.substr(0, 5).c_str()),
             10 * atof(line.substr(20, 8).c_str()), 10 * atof(line.substr(28, 8).c_str()),
             10 * atof(line.substr(36, 8).c_str()), name[0]);
    atoms += buf;
  }
  double v[9] = {0};
  std::getline(in, line);
  sscanf(line.c_str(), "%lf %lf %lf %lf %lf %lf %lf %lf %lf", v, v + 1, v + 2,
         v + 3, v + 4, v + 5, v + 6, v + 7, v + 8);
  const double deg = 180 / acos(-1.0), a = v[0], b = hypot(v[5], v[1]),
               c = sqrt(v[7] * v[7] + v[8] * v[8] + v[2] * v[2]);
  return cell(10 * a, 10 * b, 10 * c,
              deg * acos((v[5] * v[7] + v[1] * v[8]) / (b * c)),
              deg * acos(v[7] / c), deg * acos(v[5] / b)) + atoms;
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

static void that(bool ok, const char *what)
{
  printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) failures++;
}

/** The setting that follows from the structure, and the warning. */
static void setting()
{
  const int unset = InteractionModel::PERIODICMOL;
  InteractionModel m;
  that(m.followStructure(false) && m.getPeriodicMolecules() == unset,
       "a liquid leaves periodic molecules unchosen");
  that(m.followStructure(true) && m.getPeriodicMolecules() == 1 &&
       m.periodicMoleculesByProgram(), "a mineral turns it on");
  that(m.followStructure(false) && m.getPeriodicMolecules() == unset,
       "a liquid put in the mineral's place turns it off");
  m.setPeriodicMolecules(1);
  that(!m.followStructure(false) && m.getPeriodicMolecules() == 1,
       "on by the user stays on");
  m.setPeriodicMolecules(0);
  that(!m.followStructure(true) && m.getPeriodicMolecules() == 0,
       "off by the user stays off");
  that(InteractionModel::periodicMoleculesInMdp("nsteps = 5\nPeriodic_Molecules=yes ; x\n") &&
       !InteractionModel::periodicMoleculesInMdp("; periodic-molecules = yes\nperiodic-molecules = no\n"),
       "the setting is read from an input file");
  that(!InteractionModel::periodicMoleculesWarning(true, false, false).empty() &&
       !InteractionModel::periodicMoleculesWarning(true, false, true).empty() &&
       InteractionModel::periodicMoleculesWarning(true, true, false).empty() &&
       InteractionModel::periodicMoleculesWarning(false, false, false).empty(),
       "a warning only when it is on without an endless molecule");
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
  setting();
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

  // Two models, each a chain that ends; together they would close the ring.
  string first, second, both;
  for (int i = 0; i < 10; i++) {
    first += atom(i + 1, " C", i * 1.5, 5, 5);
    second += atom(i + 1, " C", 15 + i * 1.5, 5, 5);
  }
  check(cell(30, 20, 20) + "MODEL        1\n" + first + "ENDMDL\nMODEL        2\n" +
        second + "ENDMDL\n", false, "two models of a chain that ends");
  check(cell(30, 20, 20) + "MODEL        1\n" + chain + "ENDMDL\nMODEL        2\n" +
        first + "ENDMDL\n", true, "an endless chain in the first of two models");
  both = first + second;
  for (size_t at = first.size(); at < both.size(); at += first.size() / 10)
    both[at + 16] = 'B';
  for (size_t at = 0; at < first.size(); at += first.size() / 10) both[at + 16] = 'A';
  check(cell(30, 20, 20) + both, false, "two alternate locations of a chain that ends");

  // Lithium between the oxygens of separate molecules, and in its own salt.
  string salt;
  for (int i = 0; i < 12; i++) salt += atom(i + 1, i % 2 ? " F" : "Li", 2.0 * i, 5, 5);
  check(cell(24, 20, 20) + salt, true, "lithium fluoride alone");
  check(cell(24, 20, 20) + salt + atom(13, " C", 12, 12, 12), false,
        "lithium ions in an organic liquid");

  if (const char *home = getenv("ECCE_HOME")) {
    const string cells = string(home) + "/third_party/minff/unit_cells/",
                 boxes = string(home) + "/tests/gromacs_md/fixtures/";
    static const char *minerals[] = {"Quartz-alpha_GII_0.124", "Kaolinite_GII_0.0487",
        "Boehmite_GII_0.0325", "Brucite_GII_0.0027", "Goethite_GII_0.17",
        "Li2O_GII_0.0786", "Periclase_GII_0.0109", "Rutile_GII_0.0546",
        "Wustite_GII_0.09", 0};
    for (int i = 0; minerals[i]; i++) {
      const string pdb = slurp(cells + minerals[i] + ".pdb");
      check(pdb, true, minerals[i]);
    }
    check(groPdb(boxes + "conf.gro", "SOL", 'H'), false, "a box of water");
    check(groPdb(boxes + "conf.gro", "SOL", 'D'), false, "a box of heavy water");
    check(groPdb(boxes + "conf.gro", "LIG", 'D'), false,
          "a deuterated liquid that is not named water");
    check(groPdb(boxes + "dodeca_water.gro", "SOL", 'D'), false,
          "heavy water in a dodecahedron");
    check(groPdb(boxes + "dodeca_water.gro", "LIG", 'H'), false,
          "a liquid in a dodecahedron");
    if (groPdb(boxes + "conf.gro", "SOL", 'H').size() < 50000) {
      printf("FAIL the box of water could not be read\n");
      failures++;
    }
  }
  printf("%d failure(s)\n", failures);
  return failures ? 1 : 0;
}
