#include "formfactor.hpp"

#include <cmath>

#include "radial.hpp"

namespace pw {

static constexpr double pi = 3.14159265358979323846;

FormFactors::FormFactors(const Pseudopotential& p, double localCutoff) : p_(p) {
  const std::size_t n = p_.r.size();
  std::size_t inside = 0;
  while (inside < n && p_.r[inside] <= localCutoff + 1e-9) ++inside;
  // An odd number of points, so that no trapezoid ends the integral.
  nLocal_ = inside % 2 ? inside : inside - (inside > 0);
  shortRange_.resize(n);
  for (std::size_t i = 0; i < n; ++i)
    shortRange_[i] = 4 * pi * p_.r[i] * (p_.r[i] * p_.vlocal[i] + p_.zValence * std::erf(p_.r[i]));
  coreRadial_.resize(p_.rhoCore.size());
  for (std::size_t i = 0; i < coreRadial_.size(); ++i)
    coreRadial_[i] = 4 * pi * p_.r[i] * p_.r[i] * p_.rhoCore[i];
}

double FormFactors::transform(const std::vector<double>& f, int l, double q, std::size_t n) const {
  std::vector<double> g(n);
  for (std::size_t i = 0; i < n; ++i) g[i] = f[i] == 0 ? 0 : f[i] * sphericalBessel(l, q * p_.r[i]);
  return integrate(g, p_.rab, n);
}

double FormFactors::slope(const std::vector<double>& f, double q, std::size_t n) const {
  std::vector<double> g(n);
  for (std::size_t i = 0; i < n; ++i) g[i] = f[i] == 0 ? 0 : -f[i] * p_.r[i] * sphericalBessel(1, q * p_.r[i]);   // j0' = -j1
  return integrate(g, p_.rab, n);
}

double FormFactors::transformR(const std::vector<double>& rf, int l, double q) const {
  std::vector<double> f(rf.size());
  for (std::size_t i = 0; i < f.size(); ++i) f[i] = 4 * pi * p_.r[i] * rf[i];
  return transform(f, l, q, f.size());
}

double FormFactors::localShort(double q) const { return transform(shortRange_, 0, q, nLocal_); }

double FormFactors::localLong(double q) const {
  if (!(q > 0)) throw Error("the long-range local potential has no value at q = 0; use localZero()");
  return -4 * pi * p_.zValence * std::exp(-0.25 * q * q) / (q * q);
}

double FormFactors::localZero() const { return localShort(0) + pi * p_.zValence; }

double FormFactors::projector(std::size_t i, double q) const {
  return transformR(p_.projectors.at(i).rbeta, p_.projectors.at(i).l, q);
}
double FormFactors::orbital(std::size_t i, double q) const {
  return transformR(p_.orbitals.at(i).rchi, p_.orbitals.at(i).l, q);
}
double FormFactors::rhoAtom(double q) const { return transform(p_.rhoAtom, 0, q, p_.rhoAtom.size()); }
double FormFactors::rhoCore(double q) const { return transform(coreRadial_, 0, q, coreRadial_.size()); }

double FormFactors::localSlope(double q) const {
  return slope(shortRange_, q, nLocal_) + 4 * pi * p_.zValence * std::exp(-0.25 * q * q) * (0.5 + 2 / (q * q)) / q;
}
double FormFactors::rhoAtomSlope(double q) const { return slope(p_.rhoAtom, q, p_.rhoAtom.size()); }
double FormFactors::rhoCoreSlope(double q) const { return slope(coreRadial_, q, coreRadial_.size()); }

}  // namespace pw
