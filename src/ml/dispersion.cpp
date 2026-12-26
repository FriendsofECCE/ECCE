#include "dispersion.hpp"

#include <cmath>
#include <stdexcept>

#include "d3_core.hpp"
#include "published.hpp"

namespace eccml {

namespace {

constexpr double kHartree = 27.211386245988, kBohr = 0.529177210903;   // eV, Angstrom (CODATA 2018)

double compute(const std::string& functional, const Structure& s, d3::Derivatives* derivatives) {
  d3::Params p;
  d3::bj_params(functional, p);
  std::vector<double> x;
  for (const auto& r : s.x)
    for (double c : r) x.push_back(c / kBohr);
  const int directions = s.periodic[0] + s.periodic[1] + s.periodic[2];
  if (directions == 0) return d3::bj_energy(s.z, x, p, nullptr, derivatives) * kHartree;
  if (directions != 3) throw std::runtime_error("D3 dispersion needs a molecule or a crystal that is periodic in three directions");
  d3::Lattice lattice{};
  for (int i = 0; i < 3; ++i)
    for (int c = 0; c < 3; ++c) lattice.a[i][c] = s.cell[i][c] / kBohr;
  lattice.switch_width = 4;
  lattice.pair_cutoff = lattice.cn_cutoff = Dispersion::kCutoff + lattice.switch_width / 2;
  return d3::bj_energy(s.z, x, p, &lattice, derivatives) * kHartree;
}

}  // namespace

Dispersion::Dispersion(const std::string& functional, const std::vector<int>& elements) : functional_(functional) {
  if (functional != "pbe" && functional != "r2scan")
    throw std::runtime_error("D3 dispersion: the functional must be pbe or r2scan, not \"" + functional + "\"");
  for (int z : elements)
    if (z < 1 || z > d3::max_element())
      throw std::runtime_error(std::string("D3 dispersion has no reference data for the element ") + symbolOf(z));
}

std::string Dispersion::describe() const {
  return std::string("D3(BJ), parameters of ") + (functional_ == "pbe" ? "PBE" : "r2SCAN");
}

double Dispersion::energy(const Structure& s) const { return compute(functional_, s, nullptr); }

void Dispersion::add(const Structure& s, Result& r) const {
  d3::Derivatives d;
  r.energy += compute(functional_, s, &d);
  for (std::size_t a = 0; a < r.forces.size(); ++a)
    for (int c = 0; c < 3; ++c) r.forces[a][c] -= d.gradient[3 * a + c] * kHartree / kBohr;
  if (!s.periodic[0]) return;
  const auto& h = s.cell;
  const double volume = std::fabs(h[0][0] * (h[1][1] * h[2][2] - h[1][2] * h[2][1]) - h[0][1] * (h[1][0] * h[2][2] - h[1][2] * h[2][0]) +
                                  h[0][2] * (h[1][0] * h[2][1] - h[1][1] * h[2][0]));
  for (int i = 0; i < 3; ++i)
    for (int c = 0; c < 3; ++c) r.stress[i][c] += d.strain[i][c] * kHartree / volume;
}

}  // namespace eccml
