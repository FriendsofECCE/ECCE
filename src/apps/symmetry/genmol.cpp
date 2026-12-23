#include "symmetry_cpp.h"

#include <cmath>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace {
bool same(const ecce_symmetry::Atom& a, const ecce_symmetry::Atom& b, double tol) {
  return a.charge == b.charge && std::abs(a.xyz[0] - b.xyz[0]) <= tol &&
         std::abs(a.xyz[1] - b.xyz[1]) <= tol && std::abs(a.xyz[2] - b.xyz[2]) <= tol;
}
}

// Expand a molecular asymmetric unit. Keep the caller's original coordinates
// first, followed by only the generated images, matching genmol.f's contract.
int main() {
  int count = 0;
  double tolerance = 0.0;
  std::string group;
  if (!(std::cin >> count >> tolerance >> group)) return 1;
  if (count < 0 || count > 2000) return 2;
  std::vector<ecce_symmetry::Atom> input(static_cast<std::size_t>(count));
  // Tags are read as lines of their own: they may be blank or hold spaces.
  std::string rest;
  std::getline(std::cin, rest);
  for (ecce_symmetry::Atom& atom : input) {
    if (!std::getline(std::cin, atom.tag)) return 1;
    if (!atom.tag.empty() && atom.tag.back() == '\r') atom.tag.pop_back();
    if (atom.tag.size() > 16) atom.tag.resize(16);
    if (!(std::cin >> atom.charge >> atom.xyz[0] >> atom.xyz[1] >> atom.xyz[2])) return 1;
    std::getline(std::cin, rest);
  }
  std::vector<ecce_symmetry::Matrix> operations;
  if (!ecce_symmetry::molecularGroupOperations(group, operations)) return 3;
  const ecce_symmetry::Point cell{{0.0, 0.0, 0.0}};
  std::vector<int> order;
  auto expanded = ecce_symmetry::applyOperations(input, operations, 0, tolerance, cell, &order);
  // As genmol.f after dosymops: a complete molecule comes back as it went in;
  // otherwise the first `unique` input atoms lead, where `unique` counts the
  // atoms that are not images of earlier ones, and each takes at most one
  // generated atom out of the list.
  const std::size_t unique = order.size();
  if (expanded.size() == input.size()) expanded = input;
  std::vector<ecce_symmetry::Atom> output = expanded;
  if (unique < expanded.size()) {
    output.assign(input.begin(), input.begin() + static_cast<std::ptrdiff_t>(unique));
    for (const auto& source : output)
      for (auto atom = expanded.begin(); atom != expanded.end(); ++atom)
        if (same(source, *atom, tolerance)) { expanded.erase(atom); break; }
    output.insert(output.end(), expanded.begin(), expanded.end());
  }
  std::cout << std::setw(8) << output.size() << "\n\n";
  for (const auto& atom : output) {
    std::cout << std::left << std::setw(16) << atom.tag << std::right;
    for (double value : atom.xyz)
      std::cout << std::uppercase << std::scientific << std::setprecision(14) << std::setw(24) << value;
    std::cout << '\n';
  }
  return 0;
}
