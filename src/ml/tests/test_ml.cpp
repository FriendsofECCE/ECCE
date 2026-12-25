// ECCE-ML against the numbers mace-torch gave (tests/make_reference.py).
//   test_ml 3j FILE          3j tensors of e3nn
//   test_ml MODEL FILE       a model: every stored intermediate, energies
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

#include "evaluator.hpp"
#include "so3.hpp"

using namespace eccml;
using Arrays = std::map<std::string, std::vector<double>>;

static int failed = 0;

static void compare(const std::string& what, const std::vector<double>& a, const std::vector<double>& b, double tol) {
  double d = a.size() == b.size() ? 0 : 1e300;
  for (size_t k = 0; k < a.size() && d < 1e300; ++k) { const double q = std::abs(a[k] - b[k]); if (!(q <= d)) d = q; }
  const bool ok = d <= tol;
  if (!ok) ++failed;
  std::printf("%-28s %6zu values, largest difference %.2e  %s\n", what.c_str(), a.size(), d, ok ? "ok" : "WRONG");
}

static void check(const Model&, Evaluator& e, Evaluator& single, const std::string& name, const std::array<bool, 3>& pbc, Arrays& a) {
  Structure s;
  for (double z : a["z"]) s.z.push_back(static_cast<int>(z));
  for (size_t k = 0; k < s.z.size(); ++k) s.x.push_back({{a["x"][3 * k], a["x"][3 * k + 1], a["x"][3 * k + 2]}});
  for (size_t k = 0; k < 9; ++k) s.cell[k / 3][k % 3] = a["cell"][k];
  s.periodic = pbc;
  const Result r = e.compute(s, false, [&](const std::string& n, const std::vector<double>& v) {
    if (a.count(n)) compare(name + " " + n, v, a[n], 1e-9);
  });
  compare(name + " atomEnergy", r.atomEnergy, a["atomEnergy"], 1e-9);
  compare(name + " energy", {r.energy}, a["energy"], 1e-9);
  compare(name + " energy, float32", {single.compute(s, false).energy}, a["energy"], 1e-5 * double(s.z.size()));
}

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  std::ifstream in(argv[2]);
  if (!in) { std::printf("cannot open %s\n", argv[2]); return 2; }
  if (std::string(argv[1]) == "3j") {
    int l[3];
    for (std::string line; std::getline(in, line);) {
      std::istringstream f(line);
      f >> l[0] >> l[1] >> l[2];
      std::vector<double> v;
      for (double q; f >> q;) v.push_back(q);
      compare("3j " + std::to_string(l[0]) + std::to_string(l[1]) + std::to_string(l[2]), wigner3j(l[0], l[1], l[2]), v, 1e-12);
    }
    return failed ? 1 : 0;
  }
  const auto m = std::make_shared<const Model>(argv[1]);
  const auto e = Evaluator::create(m, false), single = Evaluator::create(m, true);
  std::string word, name;
  std::array<bool, 3> pbc{};
  Arrays a;
  const auto flush = [&] {
    if (!name.empty()) check(*m, *e, *single, name, pbc, a);
    else if (a.count("radial")) {
      std::vector<double> b(size_t(m->numBasis) * 3), d(b.size());
      const int z[3][2] = {{1, 14}, {1, 1}, {14, 14}};
      const double r[3] = {0.8, 1.9, 4.2};
      for (size_t k = 0; k < 3; ++k) radialBasis(*m, z[k][0], z[k][1], r[k], &b[k * size_t(m->numBasis)], &d[k * size_t(m->numBasis)]);
      compare("radial basis", b, a["radial"], 1e-12);
    }
    a.clear();
  };
  while (in >> word) {
    if (word == "structure") { flush(); int n; in >> name >> n; for (bool& p : pbc) in >> p; continue; }
    size_t n = 0;
    std::string key;
    in >> key >> n;
    auto& v = a[key];
    v.resize(n);
    for (double& q : v) in >> q;
  }
  flush();
  return failed ? 1 : 0;
}
