// The Geometry Constraints against an optimisation's final structure (#1514).
#include <cstdio>
#include <iostream>

#include "comm/HeldValues.H"

using namespace HeldValues;

static int failures = 0;

static void check(bool ok, const std::string& what, const std::string& got = "")
{
  if (ok) return;
  failures++;
  std::cerr << "FAIL " << what << (got.empty() ? "" : ": " + got) << std::endl;
}

static Held held(std::vector<int> rows, const std::string& label, double value)
{
  Held h = {rows, label, value};
  return h;
}

// First and last orientation table of a Gaussian output.
static void structures(const std::string& path, Xyz& first, Xyz& last)
{
  std::ifstream in(path.c_str());
  std::string line;
  while (std::getline(in, line)) {
    if (line.find("Input orientation:") == std::string::npos) continue;
    for (int i = 0; i < 4; i++) std::getline(in, line);
    last.clear();
    int a, b, c;
    double x, y, z;
    while (std::getline(in, line) &&
           sscanf(line.c_str(), "%d %d %d %lf %lf %lf", &a, &b, &c, &x, &y, &z) == 6) {
      last.push_back(x); last.push_back(y); last.push_back(z);
    }
    if (first.empty()) first = last;
  }
}

static Xyz dihedral(double degrees)
{
  const double t = degrees * M_PI / 180;
  return Xyz{1, 0, 0,  0, 0, 0,  0, 0, 1.5,  std::cos(t), std::sin(t), 1.5};
}

int main(int argc, char** argv)
{
  const std::string dir = argc > 1 ? argv[1] : "fixtures";
  const std::vector<Fixed> none;
  const std::vector<Held> nothing;
  std::string t;

  // Gaussian 16: value and hold on one line are not held, on two they are.
  const std::vector<Held> oo(1, held({0, 1}, "O1-O2", 1.6));
  Xyz first, last;
  structures(dir + "/hooh_held_free.log", first, last);
  t = text(oo, none, first, last);
  check(t == "Geometry Constraints not held:\nO1-O2 was to be held at 1.600 \xc3\x85; "
             "the final structure has 1.396 \xc3\x85", "a hold that failed is said", t);
  first.clear(); last.clear();
  structures(dir + "/hooh_held_kept.log", first, last);
  check(last.size() == 12, "the kept output has a structure");
  t = text(oo, none, first, last);
  check(t.empty(), "a hold that was kept is silent", t);
  check(endedNormally(dir + "/hooh_held_kept.log", "Gaussian-16"), "a normal end");
  check(!endedNormally(dir + "/hooh_held_kept.log", "NWChem"), "no normal end");
  check(endedNormally(dir + "/no-such-file", "Gaussian-16"), "unreadable is not judged");

  // NWChem 7.2.3, linear HCN: AUTOZ fails and the hold is dropped.
  const Xyz hcn{0, 0, -0.50127824, 0, 0, 0.65174355, 0, 0, -1.57117960};
  t = text({held({0, 1}, "C1-N2", 1.25), held({2, 0, 1}, "H3-C1-N2", 180)}, none, hcn, hcn);
  check(t.find("C1-N2 was to be held at 1.250") != std::string::npos &&
        t.find("1.153") != std::string::npos && t.find("H3") == std::string::npos,
        "linear molecule: the distance, not the angle", t);

  // Dihedrals: 180 is -180; the sign counts; none over a straight angle.
  double v = 0;
  check(measure(dihedral(40), {0, 1, 2, 3}, v) && std::fabs(v - 40) < 1e-9, "dihedral of 40");
  check(measure(dihedral(-60), {0, 1, 2, 3}, v) && std::fabs(v + 60) < 1e-9, "dihedral of -60");
  const std::vector<Held> flat(1, held({0, 1, 2, 3}, "H1-O2-O3-H4", 180));
  check(text(flat, none, first, dihedral(-179.8)).empty(), "180 held, -179.8 found");
  t = text(flat, none, first, dihedral(-179));
  check(t.find("180.0\xc2\xb0; the final structure has -179.0\xc2\xb0") != std::string::npos,
        "180 held, -179 found", t);
  check(!text({held({0, 1, 2, 3}, "d", 60)}, none, first, dihedral(-60)).empty(), "the other sign");
  check(!measure(Xyz{0, 0, 0, 0, 0, 1, 0, 0, 2, 1, 0, 3}, {0, 1, 2, 3}, v), "over a straight angle");
  // Angles and distances at the edge.
  const Xyz right{1, 0, 0, 0, 0, 0, 0, 1.009, 0};
  check(text({held({0, 1, 2}, "a", 90.4), held({1, 2}, "b", 1.0)}, none, first, right).empty(),
        "within the tolerances");
  check(!text({held({0, 1, 2}, "a", 90.6)}, none, first, right).empty(), "0.6 degrees off");
  check(!text({held({1, 2}, "b", 0.998)}, none, first, right).empty(), "0.011 off");
  check(text({held({1, 7}, "b", 5)}, none, first, right).empty(), "a row that is not there");

  // Fixed atoms, the molecule turned and shifted.
  const Xyz four{0, 0, 0, 1, 0, 0, 0, 1.2, 0, 0, 0, 1.4};
  Xyz turned;
  for (int i = 0; i < 4; i++) {
    turned.push_back(-four[3 * i + 1] + 3);
    turned.push_back(four[3 * i] - 2);
    turned.push_back(four[3 * i + 2] + 1);
  }
  std::vector<Fixed> all;
  for (int i = 0; i < 4; i++) { Fixed f = {i, "C" + std::to_string(i + 1)}; all.push_back(f); }
  check(text(nothing, all, four, turned).empty(), "turned is not moved",
        text(nothing, all, four, turned));
  Xyz mirror = four;
  for (int i = 0; i < 4; i++) mirror[3 * i] *= -1;
  check(!text(nothing, all, four, mirror).empty(), "a mirror image is not a turn");
  turned[11] += 0.5;
  t = text(nothing, all, four, turned);
  check(t.find("4 atoms were to stay fixed") != std::string::npos &&
        t.find("C4 the most, by 0.") != std::string::npos, "one moved", t);
  // A free atom may go where it likes.
  std::vector<Fixed> three(all.begin(), all.begin() + 3);
  check(text(nothing, three, four, turned).empty(), "only the fixed ones are asked");

  // In a cell: wrapped to the other side is not moved, and nothing is turned.
  const std::vector<double> cell{10, 0, 0, 0, 10, 0, 2, 0, 10};
  const std::vector<Fixed> one(1, all[0]);
  check(text(nothing, one, Xyz{0.1, 0.1, 0.1}, Xyz{2.1, 10.1, 10.1}, cell).empty(), "wrapped");
  t = text(nothing, one, Xyz{0.1, 0.1, 0.1}, Xyz{2.1, 10.4, 10.1}, cell);
  check(t.find("C1 was to stay fixed; in the final structure it has moved by 0.300")
        != std::string::npos, "moved in the cell", t);

  // Beside other warnings, replaced at a second reading.
  const std::string a = std::string(heading()) + "\nold", b = std::string(heading()) + "\nnew";
  check(with("Other.", a) == "Other.\n" + a, "after the other warning");
  check(with(with("Other.", a), b) == "Other.\n" + b, "replaced");
  check(with(with("Other.", a), "") == "Other.", "taken away");
  check(with(a, "").empty() && with("", b) == b, "alone");

  // Many lines are cut.
  t = text(std::vector<Held>(15, oo[0]), none, first, dihedral(0));
  check(t.find("\nand 5 more") != std::string::npos, "cut after ten", t);

  if (failures == 0) std::cout << "HeldValues: all passed" << std::endl;
  return failures ? 1 : 0;
}
