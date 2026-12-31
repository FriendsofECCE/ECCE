//  BandPlot (#1188): silicon and aluminium from ECCE-PW's stored outputs, and
//  small models of the cases they do not have.
//    bandplot_test tests/pw/ecce_golden/si-bands.epwout [aluminium_bands.epwout]
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "util/BandPlot.H"

static int bad = 0;
static bool check(bool ok, const std::string& what)
{
  std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) bad++;
  return ok;
}
static bool near(double a, double b, double e = 1e-5) { return std::fabs(a - b) < e; }

//  "Band structure: 51 points, 8 bands, 4 filled" or, for a metal,
//  "Band structure: 101 points, 6 bands, Fermi level 7.89685 eV".
static BandPlotInput silicon(const char *file)
{
  BandPlotInput in;
  std::ifstream f(file);
  std::string line, word;
  while (std::getline(f, line) && line.compare(0, 15, "Band structure:")) {}
  std::istringstream head(line);
  std::vector<std::string> w;
  while (head >> word) w.push_back(word);
  for (size_t i = 0; i + 1 < w.size(); i++) {
    if (w[i + 1] == "bands,") in.bands = std::atoi(w[i].c_str());
    if (w[i + 1] == "filled") in.filled = std::atoi(w[i].c_str());
    if (w[i] == "level") in.fermi = std::atof(w[i + 1].c_str());
  }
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

//  The pieces drawBands() makes of every band, segment by segment.
struct Drawn { int band, segment; BandPlot::Piece piece; };
static std::vector<Drawn> drawn(const BandPlot& p)
{
  std::vector<Drawn> out;
  for (int b = 0; b < p.bands(); b++)
    for (size_t s = 0; s < p.segments().size(); s++) {
      std::vector<double> x, y;
      for (int i = p.segments()[s].from; i <= p.segments()[s].to; i++) {
        x.push_back(p.x(i));
        y.push_back(p.energy(i, b));
      }
      for (const BandPlot::Piece& piece : BandPlot::split(x, y, p.fillLevel(b) - p.zeroEnergy()))
        out.push_back({b, (int)s, piece});
    }
  return out;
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
  check(lo == -15 && hi <= 10 && hi > 5, "Si: opens with all valence bands");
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

  //  Filled and empty (#1524).
  check(si.fillLevel(3) == HUGE_VAL && si.fillLevel(4) == -HUGE_VAL &&
        near(si.fillLevel(), si.zeroEnergy() + si.gap() / 2), "Si: whole bands filled or empty, the level in mid gap");
  m = model({0, 1, 2, 1, 0}, {3, 2, 1, 3, 4});
  m.fermi = 1.5;
  const BandPlot halfFull(m);
  check(halfFull.fillLevel() == 1.5 && halfFull.fillLevel(0) == 1.5, "metal: filled to the Fermi level");
  m.fermi = NAN;
  check(std::isnan(BandPlot(m).fillLevel()) && BandPlot(m).fillLevel(1) == HUGE_VAL, "nothing known: one colour");
  typedef std::vector<double> V;
  auto cut = BandPlot::split({0, 1, 2, 3, 4}, {0, 1, 2, 1, 0}, 1.25);
  check(cut.size() == 3 && cut[0].filled && !cut[1].filled && cut[2].filled, "over the level and back: three pieces");
  check(cut.size() == 3 && cut[0].x == V({0, 1, 1.25}) && cut[1].x == V({1.25, 2, 2.75}) && cut[2].x == V({2.75, 3, 4}) &&
        cut[1].y == V({1.25, 2, 1.25}), "the pieces meet at the interpolated crossing");
  cut = BandPlot::split({0, 1, 2}, {0, 1, 2}, 1);
  check(cut.size() == 2 && cut[0].x == V({0, 1}) && cut[1].x == V({1, 2}), "a point on the level is where it is cut");
  cut = BandPlot::split({0, 1, 2}, {1, 2, 0}, 1);
  check(cut.size() == 2 && !cut[0].filled && cut[0].x == V({0, 1, 1.5}) && cut[1].filled, "a curve that starts on the level");
  cut = BandPlot::split({0, 1, 2}, {1, 1, 1}, 1);
  check(cut.size() == 1 && cut[0].filled, "a flat band on the level is filled");
  check(BandPlot::split({0, 1}, {0, 1}, HUGE_VAL).size() == 1 && !BandPlot::split({0, 1}, {0, 1}, -HUGE_VAL)[0].filled &&
        BandPlot::split({}, {}, 0).empty(), "wholly filled, wholly empty, nothing");

  //  What the panel draws: silicon one colour per band, as before #1524.
  bool whole = true;
  for (const Drawn& d : drawn(si)) whole = whole && d.piece.filled == (d.band < 4);
  check(whole && drawn(si).size() == (size_t)si.bands() * si.segments().size(), "Si: every band drawn whole, 4 blue and 4 orange");

  //  Aluminium, the stored example (#1524): bands 2 and 3 cross the Fermi level.
  if (argc > 2) {
    const BandPlot al(silicon(argv[2]));
    check(al.problem().empty() && al.points() == 101 && al.bands() == 6 && al.zero() == BandPlot::FERMI &&
          near(al.zeroEnergy(), 7.89685) && al.crossing() == std::vector<int>({1, 2}), "Al: 101 points, 6 bands, 2 and 3 cross E_F");
    check(near(al.fillLevel(), 7.89685) && al.fillLevel(1) == al.fillLevel(), "Al: filled up to the Fermi level, band by band");
    int pieces[6][2] = {};
    bool sides = true, meet = true;
    const std::vector<Drawn> d = drawn(al);
    for (size_t i = 0; i < d.size(); i++) {
      const BandPlot::Piece& p = d[i].piece;
      pieces[d[i].band][p.filled]++;
      for (double y : p.y) sides = sides && (p.filled ? y <= 1e-12 : y >= -1e-12);
      //  A change of colour inside one band sits on E_F, and the two pieces share the point.
      if (i + 1 < d.size() && d[i + 1].band == d[i].band && d[i + 1].segment == d[i].segment && d[i + 1].piece.filled != p.filled)
        meet = meet && p.y.back() == 0 && d[i + 1].piece.y.front() == 0 && p.x.back() == d[i + 1].piece.x.front();
    }
    check(sides, "Al: blue never above E_F, orange never below");
    check(meet, "Al: each change of colour is at the interpolated crossing, on E_F");
    check(pieces[0][1] > 0 && pieces[0][0] == 0, "Al: band 1 all blue");
    check(pieces[1][1] > 0 && pieces[1][0] > 0 && pieces[2][1] > 0 && pieces[2][0] > 0,
          "Al: bands 2 and 3 blue below E_F and orange above (" + std::to_string(pieces[1][1]) + "/" +
          std::to_string(pieces[1][0]) + ", " + std::to_string(pieces[2][1]) + "/" + std::to_string(pieces[2][0]) + " pieces)");
    check(pieces[3][1] + pieces[4][1] + pieces[5][1] == 0 && pieces[3][0] > 0, "Al: bands 4-6 all orange");
  }
  std::printf(bad ? "%d FAILED\n" : "PASSED\n", bad);
  return bad != 0;
}
