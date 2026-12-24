// The element data file (#988): 118 elements, every configuration adds up to
// the atomic number, radii in range. Run as: elementdata_test [path].
#include <cmath>
#include <cstdio>
#include <cstdlib>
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
  if (failures) { printf("%d failures\n", failures); return 1; }
  printf("elementdata ok\n");
  return 0;
}
