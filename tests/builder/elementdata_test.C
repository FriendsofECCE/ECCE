// The element data file (#988): 118 elements, every configuration adds up to
// the atomic number, radii in range. Run as: elementdata_test [path].
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include "tdat/ElementData.H"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

// Electrons in a configuration such as "[Ar] 3d5 4s1".
static int electrons(const std::string& c)
{
  static const int core[][2] = {{2,0},{10,1},{18,2},{36,3},{54,4},{86,5}};
  static const char* names[] = {"He","Ne","Ar","Kr","Xe","Rn"};
  int n = 0;
  size_t i = 0;
  if (c[0] == '[') {
    std::string sym = c.substr(1, c.find(']') - 1);
    for (int k = 0; k < 6; k++) if (sym == names[k]) n = core[k][0];
    i = c.find(']') + 1;
  }
  for (; i < c.size(); i++)
    if (c[i] == 's' || c[i] == 'p' || c[i] == 'd' || c[i] == 'f') n += atoi(c.c_str() + i + 1);
  return n;
}

// Rules every measured or estimated value has to obey; needs the data files.
static void checkLevels(const ElementData& d)
{
  int terms = 0;
  for (int z = 1; z <= d.count(); z++) {
    const ElementRecord* r = d.get(z);
    double last = r->ie1;
    for (const IonisationStep& s : r->further) {
      if (s.ev <= last) { printf("FAIL: %s ionisation energies do not rise at %g eV\n", r->symbol.c_str(), s.ev); failures++; }
      last = s.ev;
    }
    if (!r->term.empty()) terms++;
    // Hund's rules for the main groups; Pb is given in jj coupling
    static const char* hund[] = {"2S1/2", "1S0", "2P\xC2\xB0" "1/2", "3P0", "4S\xC2\xB0" "3/2", "3P2", "2P\xC2\xB0" "3/2", "1S0"};
    const int g = r->group, k = z == 2 ? 1 : g == 1 || g == 2 ? g - 1 : g >= 13 ? g - 11 : -1;
    if (k >= 0 && z != 82 && !r->term.empty() && r->term != hund[k]) {
      printf("FAIL: %s has the term %s, Hund's rules give %s\n", r->symbol.c_str(), r->term.c_str(), hund[k]); failures++;
    }
    // the largest rise in eV (not the ratio: a filled d shell blurs that) comes when the shell below the valence electrons opens
    const int valence = g == 1 || g == 2 ? g : g >= 13 && g <= 14 ? g - 10 : 0;
    if (z > 2 && z < 55 && valence && (int)r->further.size() == 4) {
      double prev = r->ie1, best = 0; int at = 0;
      for (int i = 0; i < 4; i++) {
        if (r->further[i].ev - prev > best) { best = r->further[i].ev - prev; at = i + 1; }
        prev = r->further[i].ev;
      }
      if (at != valence) { printf("FAIL: %s largest step after %d electrons, not %d\n", r->symbol.c_str(), at, valence); failures++; }
    }
  }
  if (!terms) { printf("no IonisationLevels file: its values are NOT checked\n"); return; }
  CHECK(d.get(24)->term == "7S3");
  CHECK(d.get(29)->term == "2S1/2");
  CHECK(d.get(46)->term == "1S0");
  CHECK(d.get(26)->term == "5D4");
}

// Reading and layout, with made-up numbers in a folder of their own.
static void checkLayout(const std::string& dir)
{
  const std::string el = dir + "/ElementData", lev = dir + "/IonisationLevels", den = dir + "/Densities";
  std::ofstream(el) << "1|H|Hydrogen|1.008|1|1|1s1|-|2.20|13.6|-|0.31|1.20|-\n"
                                  "2|He|Helium|4.0026|18|1|1s2|-|-|24.59|-|0.28|1.43|-\n";
  std::remove(lev.c_str()); std::remove(den.c_str());
  const std::string bare = ElementData(el).describe(1);
  CHECK(bare.find("Ground-state term") == std::string::npos);
  CHECK(bare.find("Further") == std::string::npos && bare.find("Density") == std::string::npos);
  std::ofstream(lev) << "# made up\nH|2P\xC2\xB0" "3/2|20.1234,e30.5,c40\n";
  std::ofstream(den) << "H|0.5|gas, 20 \xC2\xB0" "C, 1 atm\nHe|2.5|\n";
  ElementData d(el);
  const std::string h = d.describe(1), he = d.describe(2);
  CHECK(h.find("Ground-state term: \xC2\xB2P\xC2\xB0\xE2\x82\x83/\xE2\x82\x82\n") != std::string::npos);
  CHECK(h.find("\n  2nd   1942 kJ/mol (20.12 eV)\n  3rd   2943 kJ/mol (30.5 eV, estimated)\n"
               "  4th   3859 kJ/mol (40 eV, calculated)\n") != std::string::npos);
  CHECK(h.find("Density: 0.5 g/L (gas, 20 \xC2\xB0" "C, 1 atm)\n") != std::string::npos);
  CHECK(he.find("Density: 2.5 g/cm\xC2\xB3\n") != std::string::npos);
  CHECK(he.find("Ground-state term: \xE2\x80\x93\nCommon") != std::string::npos);
  CHECK(ElementData::prettyTerm("(1/2,1/2)0") == "(1/2,1/2)\xE2\x82\x80");
  std::remove(el.c_str()); std::remove(lev.c_str()); std::remove(den.c_str());
}

int main(int argc, char** argv)
{
  ElementData d(argc > 1 ? argv[1] : "data/client/config/ElementData");
  CHECK(d.loaded());
  CHECK(d.count() == 118);
  for (int z = 1; z <= d.count(); z++) {
    const ElementRecord* r = d.get(z);
    if (!r) { printf("FAIL: no element %d\n", z); failures++; continue; }
    if (electrons(r->config) != z) { printf("FAIL: %s configuration %s has %d electrons\n", r->symbol.c_str(), r->config.c_str(), electrons(r->config)); failures++; }
    CHECK(r->covalent < 0 || (r->covalent > 0.2 && r->covalent < 2.7));
    CHECK(r->vdw < 0 || (r->vdw > 1.0 && r->vdw < 3.5));
    CHECK(r->ionic < 0 || (r->ionic > 0.1 && r->ionic < 2.5));
    CHECK(r->en < 0 || (r->en > 0.5 && r->en < 4.0));
    CHECK(r->ie1 < 0 || (r->ie1 > 3.0 && r->ie1 < 25.0));
    CHECK(r->ea < 0 || (r->ea >= 0 && r->ea < 4.0));
    CHECK(r->period >= 1 && r->period <= 7 && r->group >= 0 && r->group <= 18);
    CHECK(r->mass > 1.0 && r->mass < 300.0);
  }
  // natural isotopes: abundances add up to 100 %, masses give the atomic mass
  for (int z = 1; z <= d.count(); z++) {
    double sum = 0, mean = 0;
    for (const IsotopeRecord& i : d.get(z)->isotopes) { sum += i.percent; mean += i.percent * i.mass / 100; }
    if (d.get(z)->isotopes.empty()) continue;
    if (sum < 99.9 || sum > 100.1 || (d.get(z)->massText[0] != '[' && (mean / d.get(z)->mass < 0.998 || mean / d.get(z)->mass > 1.002))) {
      printf("FAIL: %s isotopes: sum %.3f %%, mean mass %.4f u\n", d.get(z)->symbol.c_str(), sum, mean);
      failures++;
    }
  }
  // reduction potentials: Cu2+/Cu follows from the two one-electron steps
  CHECK(d.get(29)->couples.size() == 3);
  if (d.get(29)->couples.size() == 3)
    CHECK(fabs(atof(d.get(29)->couples[0].second.c_str()) - (atof(d.get(29)->couples[1].second.c_str()) +
               atof(d.get(29)->couples[2].second.c_str())) / 2) < 0.002);
  CHECK(d.describe(30).find("\n  Zn\xC2\xB2\xE2\x81\xBA + 2 e\xE2\x81\xBB \xE2\x86\x92 Zn   \xE2\x88\x92" "0.7618 V\n") != std::string::npos);
  CHECK(d.describe(2).find("(25 \xC2\xB0" "C, water): \xE2\x80\x93\n") != std::string::npos);
  CHECK(d.get(17)->isotopes.size() == 2);
  CHECK(d.get(43)->isotopes.empty());                // Tc: none in nature
  CHECK(d.describe(9).find("Natural isotopes: F-19 100 %") != std::string::npos);
  CHECK(d.describe(17).find("Natural isotopes: Cl-35 75.") != std::string::npos);
  CHECK(d.describe(17).find(", Cl-37 24.") != std::string::npos);
  // the listed exceptions to the filling order
  CHECK(d.get(24)->config == "[Ar] 3d5 4s1");
  CHECK(d.get(29)->config == "[Ar] 3d10 4s1");
  CHECK(d.get(46)->config == "[Kr] 4d10");
  CHECK(d.get(79)->config == "[Xe] 4f14 5d10 6s1");
  CHECK(d.get(92)->config == "[Rn] 5f3 6d1 7s2");
  CHECK(d.get(103)->config == "[Rn] 5f14 7s2 7p1");
  CHECK(d.get(26)->config == "[Ar] 3d6 4s2");
  CHECK(ElementData::prettyConfig("[Ar] 3d5 4s1") == "[Ar] 3d\xE2\x81\xB5 4s\xC2\xB9");
  CHECK(d.describe(26).find("Iron (Fe)") == 0);
  CHECK(d.describe(0).empty());
  checkLevels(d);
  if (argc > 2) checkLayout(argv[2]);
  if (failures) { printf("%d failures\n", failures); return 1; }
  printf("elementdata ok\n");
  return 0;
}
