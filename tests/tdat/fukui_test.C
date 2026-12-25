// Fukui functions (#802) of formaldehyde from three ECCE-QM runs at one
// geometry: f+ and f- integrate to one electron, the carbon takes up an
// electron, the oxygen gives one away, and wrong partners are refused.
//
//   fukui_test tests/tdat/fukui-fixtures
#include <algorithm>
#include <cmath>
#include "util/Filesystem.H"
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "dsm/EDSIFactory.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/IPropCalculation.H"
#include "dsm/Resource.H"
#include "tdat/Fukui.H"
#include "util/EcceURL.H"

using std::cout;
using std::string;

static int failures = 0;
static void check(bool ok, const string& what)
{
  cout << (ok ? "ok   " : "FAIL ") << what << "\n";
  if (!ok) failures++;
}

static IPropCalculation *calcAt(const string& path)
{
  return dynamic_cast<IPropCalculation*>(
      EDSIFactory::getResource(EcceURL("file://" + path)));
}

//  A copy of a calculation with its first two atoms and their charges exchanged.
static IPropCalculation *reordered(const string& from)
{
  namespace fs = ecce::fs;
  const fs::path to = fs::absolute("fukui_reordered");
  fs::remove_all(to);
  fs::copy(from, to, fs::copy_options::recursive);
  auto edit = [&to](const char *file, const string& old, const string& now) {
    std::ifstream in(to / file);
    string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    const size_t at = s.find(old);
    check(at != string::npos, string("the copy is changed in ") + file);
    if (at != string::npos) s.replace(at, old.size(), now);
    std::ofstream(to / file) << s;
  };
  const string c = "C 0.000000 0.000000 0.000000\n", o = "O 0.000000 0.000000 1.205000\n";
  edit("Parameters/chemsys.mvm", c + o, o + c);
  edit("Props/MULLIKEN", "-0.205472068619   -0.579778908764", "-0.579778908764   -0.205472068619");
  return calcAt(to.string());
}

int main(int argc, char **argv)
{
  if (argc < 2) return 2;
  const string root = argv[1];
  EDSIServerCentral central;
  IPropCalculation *n = calcAt(root + "/h2co"),
                   *more = calcAt(root + "/h2co_electron_added"),
                   *fewer = calcAt(root + "/h2co_electron_removed");
  check(n && more && fewer, "the three calculations open");
  if (failures) return 1;

  check(Fukui::ionMultiplicity(1) == 2 && Fukui::ionMultiplicity(2) == 1 &&
        Fukui::ionMultiplicity(3) == 2, "multiplicity of the ions");

  Fukui::Function f[5];
  for (const Fukui::Name& name : Fukui::names()) {
    check(f[name.kind].build(name.kind, n, more, fewer),
          string(name.field) + " " + f[name.kind].complaint);
    Fukui::Kind k;
    check(Fukui::kindOf(name.field, k) && k == name.kind &&
          Fukui::kindOf(name.option, k) && k == name.kind, "both names are known");
  }
  if (failures) return 1;
  check(f[Fukui::PLUS_LUMO].orbitalText() == "MO 9" &&
        f[Fukui::MINUS_HOMO].orbitalText() == "MO 8", "HOMO is MO 8, LUMO MO 9");

  //  The cores cancel in the differences, so a coarse grid integrates well.
  const double step = 0.15, ang = 0.52917721092;
  double sum[5] = {0, 0, 0, 0, 0}, worst = 0;
  for (double x = -5; x <= 5; x += step)
    for (double y = -5.5; y <= 5.5; y += step)
      for (double z = -5; z <= 6; z += step) {
        double v[5];
        for (int k = 0; k < 5; k++) sum[k] += v[k] = f[k].value(x, y, z);
        worst = std::max(worst, fabs(v[Fukui::DUAL] - v[Fukui::PLUS] + v[Fukui::MINUS]));
      }
  const double expected[5] = {1, 1, 1, 1, 0};
  for (const Fukui::Name& name : Fukui::names()) {
    sum[name.kind] *= pow(step/ang, 3);
    check(fabs(sum[name.kind] - expected[name.kind]) < 0.01,
          string(name.field) + " integrates to " + std::to_string(sum[name.kind]));
  }
  check(worst < 1e-10, "the dual descriptor is f+ - f-");

  //  0.5 A above the plane at C the pi* LUMO, beside O in the plane the lone pair.
  check(f[Fukui::DUAL].value(0.5, 0, 0) > 0, "dual descriptor positive above the carbon");
  check(f[Fukui::DUAL].value(0, 0.5, 1.205) < 0, "and negative beside the oxygen");

  const auto all = Fukui::condensed(n, more, fewer);
  check(all.size() == 1 && all[0].charges == "Mulliken", "condensed from the Mulliken charges");
  if (all.empty()) return 1;
  cout << Fukui::table(all[0]) << Fukui::summary(all[0]) << "\n";
  double p = 0, m = 0;
  size_t topP = 0, topM = 0;
  for (size_t a = 0; a < all[0].plus.size(); a++) {
    p += all[0].plus[a];
    m += all[0].minus[a];
    if (all[0].plus[a] > all[0].plus[topP]) topP = a;
    if (all[0].minus[a] > all[0].minus[topM]) topM = a;
  }
  check(fabs(p - 1) < 1e-3 && fabs(m - 1) < 1e-3, "the condensed values add up to 1");
  check(topP == 0 && topM == 1, "C takes up the electron, O gives one away");

  const string plusLine = Fukui::atomLine(all[0], Fukui::PLUS),
               minusLine = Fukui::atomLine(all[0], Fukui::MINUS, 2);
  check(plusLine.compare(0, 3, "C1 ") == 0, "the line of f+ starts with C1: " + plusLine);
  check(minusLine.compare(0, 3, "O2 ") == 0 &&
        minusLine.find(", 2 smaller") != string::npos,
        "that of f- with O2, two atoms left out: " + minusLine);

  //  The panel finds the ions by their names in the calculation's folder.
  check(Fukui::addedOf(n) == more && Fukui::removedOf(n) == fewer,
        "the ions are found beside the calculation");
  check(!Fukui::addedOf(more), "an ion has no ions of its own");

  const auto half = Fukui::condensed(n, more, 0);
  if (!half.empty())
    check(Fukui::atomLine(half[0], Fukui::DUAL).empty(), "no dual descriptor from one ion");
  check(half.size() == 1 && half[0].minus.empty() && !half[0].plus.empty(),
        "f+ alone when only one ion is there");

  check(Fukui::condensed(n, fewer, more).empty(), "no condensed values from swapped ions");
  if (IPropCalculation *turned = reordered(root + "/h2co_electron_added"))
    check(Fukui::condensed(n, turned, 0).empty(),
          "nor from an ion with its atoms in another order");

  Fukui::Function bad;
  bool built = bad.build(Fukui::PLUS, n, fewer, more);
  check(!built && !bad.complaint.empty(), "swapped ions are refused: " + bad.complaint);
  built = bad.build(Fukui::DUAL, n, more, 0);
  check(!built && !bad.complaint.empty(), "a missing ion: " + bad.complaint);
  if (IPropCalculation *other = argc > 2 ? calcAt(argv[2]) : 0) {
    built = bad.build(Fukui::PLUS, n, other, 0);
    check(!built && !bad.complaint.empty(), "another molecule: " + bad.complaint);
  }
  return failures ? 1 : 0;
}
