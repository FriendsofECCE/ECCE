// Runs the helper programs behind the Rate box, Fit Morse, the Isotope Pattern
// panel and the Fragment orbitals box through the panels' own functions, and
// prints "name value" lines for tests/helpers/run_tests.py.
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "util/FragOrbRun.H"
#include "util/RateRun.H"

using std::string;

static int failed(const char *what, const string& error)
{
  printf("%s failed: %s\n", what, error.c_str());
  return 1;
}

int main(int argc, char **argv)
{
  if (argc != 8) {
    fprintf(stderr, "usage: helper_run REACTANT TS PRODUCT SCAN COMPLEX FRAGMENT FRAGMENT\n"
                    "REACTANT to SCAN are file:// addresses of stored calculations.\n");
    return 2;
  }
  int bad = 0;

  RateRequest q;
  q.reactants.push_back(rateLocalPath(argv[1]));
  q.ts = rateLocalPath(argv[2]);
  q.products.push_back(rateLocalPath(argv[3]));
  q.temperatures = "298.15";
  q.treatment = "qrrho-grimme:100";
  q.standardState = "1M";
  const RateResult r = runRate(q);
  if (!r.ok) bad += failed("rate", r.error);
  else {
    printf("rate.barrier_kJ_per_mol %.6g\n", r.barrier);
    printf("rate.k_eckart %.6g\n", r.rows[0].kEckart);
  }
  q.ts += "-missing";
  const RateResult none = runRate(q);
  printf("rate.refusal %s\n", none.ok ? "none" : none.error.c_str());

  const MorseResult m = runMorse(rateLocalPath(argv[4]), 0);
  if (!m.ok) bad += failed("morse", m.error);
  else {
    printf("morse.De_eV %.6g\n", m.De_eV);
    printf("morse.omega_e %.6g\n", m.omega);
    printf("morse.bond %s\n", m.bond.c_str());
  }

  const IsotopeResult i = runIsotopes("C6H5Cl", 0, "", 10000, 0.1);
  if (!i.ok) bad += failed("isotopes", i.error);
  else {
    printf("isotopes.monoisotopic %.8g\n", i.monoMz);
    printf("isotopes.average %.8g\n", i.averageMass);
    printf("isotopes.peaks %d\n", (int)i.mz.size());
  }

  const FragOrbResult f = runFragOrb(argv[5], {argv[6], argv[7]});
  if (!f.ok) bad += failed("fragorb", f.error);
  else {
    const FragOrbChannel& c = f.channels[0];
    const FragOrbMo *homo = 0;
    for (const FragOrbMo& o : c.mo) if (o.occupation > 0.1) homo = &o;
    if (homo) {
      printf("fragorb.homo_eV %.6g\n", homo->energy);
      printf("fragorb.homo_largest_share %.6g\n",
             *std::max_element(homo->share.begin(), homo->share.end()));
    }
    printf("fragorb.levels %d\n", (int)c.mo.size());
    printf("fragorb.fragment_levels %d\n", (int)c.fo.size());
  }
  return bad ? 1 : 0;
}
