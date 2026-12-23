//  BandPlot (#1188): silicon from ECCE-PW's stored output, and small models of
//  the cases it does not have.
//    bandplot_test tests/pw/ecce_golden/si-bands.epwout
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "util/BandPlot.H"

static int bad = 0;
static void check(bool ok, const std::string& what)
{
  std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) bad++;
}
static bool near(double a, double b, double e = 1e-5) { return std::fabs(a - b) < e; }

static BandPlotInput silicon(const char *file)
{
  BandPlotInput in;
  std::ifstream f(file);
  std::string line, word;
  while (std::getline(f, line) && line.compare(0, 15, "Band structure:")) {}
  std::istringstream head(line);
  while (head >> word) if (word == "points,") head >> in.bands >> word >> in.filled;
  std::getline(f, line);
  while (std::getline(f, line) && line.compare(0, 3, "End")) {
    std::istringstream s(line);
    double v;
    if (line.compare(0, 4, "path")) { while (s >> v) in.energies.push_back(v); continue; }
    int n;
    double d, k[3];
    s >> word >> n >> d >> k[0] >> k[1] >> k[2] >> word;
    in.distance.push_back(d);
    in.k.push_back({k[0], k[1], k[2]});
    in.labels.push_back(word);
  }
  return in;
}

//  Points 0..4 from A to B, one filled and one empty band.
static BandPlotInput model(std::vector<double> lower, std::vector<double> upper)
{
  BandPlotInput in;
  in.bands = 2;
  for (size_t i = 0; i < lower.size(); i++) {
    in.distance.push_back(0.1 * i);
    in.labels.push_back(i == 0 ? "A" : i + 1 == lower.size() ? "B" : "-");
    in.energies.push_back(lower[i]);
    in.energies.push_back(upper[i]);
  }
  return in;
}

int main(int argc, char **argv)
{
  const std::string G = "\xCE\x93";
  if (argc < 2) return 2;
  const BandPlotInput raw = silicon(argv[1]);
  const BandPlot si(raw);
  check(si.problem().empty() && si.points() == 51 && si.bands() == 8, "Si: 51 points, 8 bands");
  //  The program's own summary of the same path.
  check(near(si.gap(), 0.59632) && near(si.directGap(), 2.53010) && !si.isDirect(), "Si: the gaps the program prints");
  check(near(si.zeroEnergy(), 6.07064) && si.zero() == BandPlot::VALENCE_TOP, "Si: zero at the valence top");
  check(si.words() == "Indirect band gap of 0.596 eV: top of the valence band at " + G +
        ", bottom of the conduction band at 80 % of the way from " + G +
        " to X. Smallest direct gap 2.530 eV at " + G + ".", si.words());
  std::string path;
  for (const auto& c : si.corners()) path += c.label + " ";
  check(si.corners().size() >= 3 && path.find("L " + G + " X") == 0, "Si: corners " + path);
  check(si.filled() == 4 && near(si.energy(si.topAt(), 3), 0), "Si: band 4 ends at zero");
  double lo, hi;
  si.defaultRange(&lo, &hi);
  check(lo < -11.9 && lo > -13 && hi <= 10 && hi > 5, "Si: opens with all valence bands");
  const std::string csv = si.csv();
  int lines = 0;
  for (char c : csv) lines += c == '\n';
  check(lines == 54 && csv.find("\n1,L,0.000000,0.500000,0.500000,0.500000,-9.55544,") != std::string::npos,
        "Si: CSV has a row per point, relative energies");

  BandPlotInput m = model({-1, -0.5, 0, -0.5, -1}, {3, 2, 1, 2, 3});
  m.filled = 1;
  const BandPlot direct(m);
  check(direct.isDirect() && direct.words() == "Direct band gap of 1.000 eV at 50 % of the way from A to B.", direct.words());

  m = model({1, 1, 1, 1, 1}, {4, 3, 2, 3, 2});
  m.filled = 1;
  check(BandPlot(m).place(BandPlot(m).bottomAt()) == "B", "of equal minima the corner is named");
  check(BandPlot(m).isDirect(), "a flat band: equal gaps are direct");

  m = model({-1, 0, 1, 2, 3}, {4, 5, 6, 7, 8});
  m.fermi = 1.5;
  const BandPlot metal(m);
  check(!metal.hasGap() && metal.zero() == BandPlot::FERMI && metal.words() == "Metal: band 1 crosses the Fermi level.", metal.words());
  check(near(metal.energy(0, 0), -2.5), "metal: energies from the Fermi level");

  m.fermi = 3.5;
  check(!BandPlot(m).hasGap() && BandPlot(m).words().find("reports no band gap") != std::string::npos,
        "no crossing and no gap from the program: none claimed");
  m.reportedGap = 1.0;
  check(near(BandPlot(m).gap(), 1.0) && BandPlot(m).zero() == BandPlot::FERMI, "smeared crystal with a gap keeps the Fermi zero");

  m = model({0, 1, 2, 1, 0}, {3, 2.5, 2.2, 1.8, 1.5});
  m.filled = 1;
  check(!BandPlot(m).hasGap() && BandPlot(m).words().find("No band gap") == 0, "overlapping bands: no gap");

  m = model({0, 0, 0, 0, 0, 0}, {1, 1, 1, 1, 1, 1});
  m.distance = {0, 1, 2, 2, 3, 4};
  m.labels = {"\\Gamma", "-", "U", "K", "-", "GAMMA"};
  m.filled = 1;
  const BandPlot jump(m);
  check(jump.segments().size() == 2 && jump.segments()[0].to == 2 && jump.segments()[1].from == 3 &&
        jump.corners().size() == 3 && jump.corners()[1].label == "U|K" && jump.corners()[2].label == G,
        "a jump in the path breaks the lines and shares one label");

  m.filled = 2;
  check(BandPlot(m).words().find("No empty bands") == 0, "filled bands only");
  m.filled = 0;
  check(BandPlot(m).zero() == BandPlot::AS_STORED && BandPlot(m).axisLabel() == "Energy (eV)", "no reference: energies as stored");
  m.energies.pop_back();
  check(!BandPlot(m).problem().empty() && BandPlot(m).points() == 0 && !BandPlot(m).csv().empty(), "tables that do not match are refused");
  check(!BandPlot(BandPlotInput()).problem().empty(), "nothing stored");
  std::printf(bad ? "%d FAILED\n" : "PASSED\n", bad);
  return bad != 0;
}
