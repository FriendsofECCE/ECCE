#include "radial.hpp"

#include <algorithm>
#include <cmath>

namespace pw {

double integrate(const std::vector<double>& f, const std::vector<double>& rab, std::size_t n) {
  n = std::min({n, f.size(), rab.size()});
  if (n < 2) return 0;
  const std::size_t odd = n % 2 ? n : n - 1;
  double four = 0, two = 0;
  for (std::size_t i = 1; i + 1 < odd; i += 2) four += f[i] * rab[i];
  for (std::size_t i = 2; i + 1 < odd; i += 2) two += f[i] * rab[i];
  double sum = 0;
  if (odd > 1) sum = (f[0] * rab[0] + 4 * four + 2 * two + f[odd - 1] * rab[odd - 1]) / 3;
  if (odd < n) sum += 0.5 * (f[n - 2] * rab[n - 2] + f[n - 1] * rab[n - 1]);
  return sum;
}

double sphericalBessel(int l, double x) {
  // The closed forms cancel at small x (as x^-l), so the power series there.
  if (x < l + 1.0) {
    double term = 1;
    for (int k = 1; k <= l; ++k) term *= x / (2 * k + 1);
    double sum = term;
    for (int k = 1; k < 40 && std::fabs(term) > 1e-17 * std::fabs(sum); ++k) {
      term *= -0.5 * x * x / (k * (2 * l + 2 * k + 1));
      sum += term;
    }
    return sum;
  }
  double a = std::sin(x) / x;
  if (l == 0) return a;
  double b = (a - std::cos(x)) / x;
  for (int k = 1; k < l; ++k) {
    const double c = (2 * k + 1) / x * b - a;
    a = b;
    b = c;
  }
  return b;
}

}  // namespace pw
