// What MD Summary averages over (#1483).
//   g++ -std=c++17 -I src/apps/builder tests/builder/mdaverage_test.C
#include <iostream>
#include "MdAverage.H"

static int failed = 0;
static void check(bool ok, const char *what)
{
  std::cout << (ok ? "ok    " : "FAIL  ") << what << "\n";
  if (!ok) failed = 1;
}

int main()
{
  using namespace mdaverage;
  //  Heating to 10 ps, then production; the row at the border is there twice.
  const std::vector<double> t = {0, 5, 10, 10, 15, 20};
  const std::vector<double> temp = {10, 150, 290, 290, 300, 310};
  const double start = 10, late = 30, zero = 0;
  double mean, sd;

  Range r = over(t, t.size(), &start);
  meanSd(temp, r.first, mean, sd);
  check(r.first == 3 && r.title == "Averages over production, 10-20 ps", "production only, and it says so");
  check(std::fabs(mean - 300) < 1e-12 && std::fabs(sd - 10) < 1e-12, "mean and s.d. of production");

  r = over(t, t.size(), nullptr);
  meanSd(temp, r.first, mean, sd);
  check(!r.stages && r.first == 0 && r.title == "Average over run" && std::fabs(mean - 225) < 1e-12,
        "a run without stages is averaged whole");

  r = over(t, t.size(), &late);
  check(r.stages && r.first == t.size() && r.title == "Production from 30 ps: no steps to average",
        "stopped before production: no average");
  check(over({}, 6, &start).first == 6, "no times: no average");
  check(over(t, t.size(), &zero).first == 0, "production from the start");
  const std::vector<double> between = {0, 4, 8, 12, 16};
  check(over(between, 5, &start).first == 3, "a start between two logged steps");
  //  0.1 ps from 500 x 0.0002 has rounding in the log's time column.
  const std::vector<double> rounded = {0.0999999999, 0.2};
  const double tenth = 0.1;
  check(over(rounded, 2, &tenth).first == 0, "rounded times");
  return failed;
}
