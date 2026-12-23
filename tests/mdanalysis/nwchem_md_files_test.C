// nwchem_md_files_test <fixtures/nwchem> <scratch folder>
#include "util/NwchemMdFiles.H"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <numeric>
#include <sstream>

using namespace NwchemMdFiles;

static int failures = 0;

static void check(bool ok, const char *what)
{
  if (!ok) ++failures;
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static bool near(double a, double b) { return std::fabs(a - b) <= 1e-9 * (1 + std::fabs(b)); }

int main(int argc, char **argv)
{
  if (argc < 3) return 2;
  const std::string dir = argv[1], scratch = argv[2];
  const std::string prp = dir + "/md_dynamics.prp";

  Properties p;
  check(readPrp(prp, p), "the property file is read");
  check(p.list.size() == 100 && p.frames() == 5, "100 properties, 5 frames");
  const int press = p.find("Pressure"), dens = p.find("Mass density");
  check(press >= 0 && dens >= 0, "properties by name");
  if (press < 0 || dens < 0) return 1;
  check(p.list[press].label() == "Pressure (Pa)", "a unit in the label");
  check(p.list[dens].label() == "Mass density (kg/m^3)", "a power in the unit");
  check(p.list[p.find("Step")].label() == "Step", "no unit, no brackets");
  check(near(p.list[dens].values[0], 1012.03) &&
        near(p.list[press].values[0], -4.40906e8), "numbers that touch");
  check(p.notes.empty(), "nothing to report");

  // The same file cut in its last frame, with one overflowed field.
  std::ifstream in(prp.c_str());
  std::stringstream all;
  all << in.rdbuf();
  std::string text = all.str();
  text.replace(text.find("-4.40906E+08"), 12, "************");
  const std::string cut = scratch + "/nwchem_md_files_cut.prp";
  std::ofstream(cut.c_str()) << text.substr(0, text.rfind("frame") + 80);
  Properties q;
  check(readPrp(cut, q) && q.frames() == 4 && q.notes.size() == 1,
        "a half-written frame is left out and reported");
  check(std::isnan(q.list[press].values[0]) &&
        near(q.list[press + 1].values[0], 1.0), "an overflow keeps its place");
  check(readPrp(prp, q) && q.frames() == 9, "a second file adds its frames");
  remove(cut.c_str());
  Properties none;
  check(!readPrp(dir + "/md_pmf-001.pmf.missing", none) && none.notes.size() == 1,
        "a missing file is reported");

  Column x, y;
  check(usable(q.list[1].values, q.list[press].values, false, false, x, y) == 8,
        "a frame without the number is not drawn");
  check(usable(Column{-1, 0, 2}, Column{1, 1, 1}, true, false, x, y) == 1,
        "a logarithmic axis takes positive values only");

  std::vector<PmfFrame> f(2);
  std::string error;
  check(readPmf(dir + "/md_pmf-001.pmf", f[0], error) &&
        readPmf(dir + "/md_pmf-002.pmf", f[1], error), "the PMF files are read");
  check(f[1].name == "002", "the frame's number is from the file name");
  check(directives(f) == std::vector<int>({1, 2}), "two directives");
  const Column c = pmfColumn(f[0], 1, COORDINATE);
  check(c.size() == 40 && pmfColumn(f[0], 2, ENERGY).size() == 40,
        "the record before the first step is skipped");

  const Histogram h = histogram(c);
  check(h.centres.size() == 20 &&
        near(std::accumulate(h.counts.begin(), h.counts.end(), 0.0), 40),
        "20 bins count every value, the highest too");
  h.outline(x, y);
  check(x.size() == 42 && y.front() == 0 && y.back() == 0, "the outline is closed");
  check(histogram(Column(7, 0.25)).counts == Column(1, 7), "one value, one bin");
  check(histogram(Column()).counts.empty(), "no values, no bins");

  check(csv({{"a (nm)", {1, 2}}, {"b", {3}}}) == "\"a (nm)\",\"b\"\n1,3\n2,\n", "CSV");
  printf("%d failures\n", failures);
  return failures != 0;
}
