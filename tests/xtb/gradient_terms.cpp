// gradient_terms FILE.xyz [CHARGE]: each part of the gradient against central
// differences of the same part of the energy, at a fixed density.
#include "gradient.hpp"

#include <cstdio>
#include <functional>

using namespace eccextb;

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  Molecule mol = readXyz(argv[1]);
  if (argc > 2) mol.charge = std::stoi(argv[2]);
  const int n = mol.size();
  const Options opt;
  const Model m0(mol, opt);

  struct Term {
    const char* name;
    std::function<double(const Model&)> energy;
    std::function<void(Matrix3Xd&)> gradient;
  };
  VectorXd weights(n);  // any numbers, all different
  for (int a = 0; a < n; ++a) weights[a] = std::sin(1.0 + 2.3 * a);
  const std::vector<Term> terms = {
      {"repulsion", [](const Model& m) { return m.repulsion(); },
       [&](Matrix3Xd& g) { addRepulsion(m0, g); }},
      {"coordination", [&](const Model& m) { return weights.dot(m.cn); },
       [&](Matrix3Xd& g) { addCoordination(m0, weights, g); }},
  };

  std::vector<Matrix3Xd> numeric(terms.size(), Matrix3Xd::Zero(3, n));
  const double h = 2e-4;
  for (int i = 0; i < 3 * n; ++i)
    for (const int sign : {1, -1}) {
      Molecule moved = mol;
      moved.xyz(i % 3, i / 3) += sign * h;
      const Model m(moved, opt);
      for (size_t t = 0; t < terms.size(); ++t)
        numeric[t](i % 3, i / 3) += sign * terms[t].energy(m) / (2 * h);
    }
  bool good = true;
  for (size_t t = 0; t < terms.size(); ++t) {
    Matrix3Xd g = Matrix3Xd::Zero(3, n);
    terms[t].gradient(g);
    const double diff = (g - numeric[t]).cwiseAbs().maxCoeff();
    const bool ok = diff < 1e-7;
    good = good && ok;
    std::printf("%-4s %-14s largest %.1e, difference %.1e\n", ok ? "ok" : "FAIL", terms[t].name,
                g.cwiseAbs().maxCoeff(), diff);
  }
  return !good;
}
