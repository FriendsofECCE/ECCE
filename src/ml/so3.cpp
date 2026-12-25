// The harmonics and the sign rule of the 3j tensors follow e3nn (MIT, NOTICE.txt).
#include "so3.hpp"

#include <cmath>
#include <complex>
#include <cstdlib>
#include <utility>

namespace eccml {

void harmonics(int lmax, const double r[3], double* Y, double (*dY)[3]) {
  // A value and its three derivatives, so that each formula is written once.
  struct D {
    double v, g[3];
    D operator+(const D& o) const { return {v + o.v, {g[0] + o.g[0], g[1] + o.g[1], g[2] + o.g[2]}}; }
    D operator-(const D& o) const { return {v - o.v, {g[0] - o.g[0], g[1] - o.g[1], g[2] - o.g[2]}}; }
    D operator*(const D& o) const { return {v * o.v, {g[0] * o.v + v * o.g[0], g[1] * o.v + v * o.g[1], g[2] * o.v + v * o.g[2]}}; }
    D operator*(double a) const { return {v * a, {g[0] * a, g[1] * a, g[2] * a}}; }
  };
  const double len = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
  const double u[3] = {r[0] / len, r[1] / len, r[2] / len};
  D c[3];
  for (int a = 0; a < 3; ++a) {
    c[a].v = u[a];
    for (int b = 0; b < 3; ++b) c[a].g[b] = ((a == b) - u[a] * u[b]) / len;
  }
  const D &x = c[0], &y = c[1], &z = c[2];
  const auto put = [&](int k, const D& d, double s) {
    Y[k] = d.v * s;
    if (dY) for (int b = 0; b < 3; ++b) dY[k][b] = d.g[b] * s;
  };
  put(0, D{1, {0, 0, 0}}, 1);
  if (lmax < 1) return;
  const double s3 = std::sqrt(3.0), s5 = std::sqrt(5.0), s7 = std::sqrt(7.0);
  put(1, x, s3); put(2, y, s3); put(3, z, s3);
  if (lmax < 2) return;
  const D y2 = y * y, x2z2 = x * x + z * z;
  const D d0 = x * z * s3, d4 = (z * z - x * x) * (s3 / 2);
  put(4, d0, s5); put(5, x * y * s3, s5); put(6, y2 - x2z2 * 0.5, s5); put(7, y * z * s3, s5); put(8, d4, s5);
  if (lmax < 3) return;
  const double a = std::sqrt(5.0 / 6.0), b = std::sqrt(3.0 / 8.0);
  const D q = y2 * 4.0 - x2z2;
  put(9, (d0 * z + d4 * x) * a, s7);
  put(10, d0 * y * s5, s7);
  put(11, q * x * b, s7);
  put(12, y * (y2 * 2.0 - x2z2 * 3.0) * 0.5, s7);
  put(13, z * q * b, s7);
  put(14, d4 * y * s5, s7);
  put(15, (d4 * z - d0 * x) * a, s7);
}

namespace {

double factorial(int n) { double f = 1; for (int k = 2; k <= n; ++k) f *= k; return f; }

// Racah's formula, up to a factor that does not depend on the m's.
double complex3j(int j1, int j2, int j3, int m1, int m2, int m3) {
  if (m1 + m2 + m3 != 0) return 0;
  double sum = 0;
  for (int t = 0; t <= j1 + j2 + j3; ++t) {
    const int d[5] = {j3 - j2 + t + m1, j3 - j1 + t - m2, j1 + j2 - j3 - t, j1 - t - m1, j2 - t + m2};
    bool ok = true;
    for (int q : d) ok = ok && q >= 0;
    if (!ok) continue;
    double f = factorial(t);
    for (int q : d) f *= factorial(q);
    sum += (t % 2 ? -1 : 1) / f;
  }
  const double w = factorial(j1 + m1) * factorial(j1 - m1) * factorial(j2 + m2) * factorial(j2 - m2) * factorial(j3 + m3) * factorial(j3 - m3);
  return (std::abs(j1 - j2 - m3) % 2 ? -1 : 1) * std::sqrt(w) * sum;
}

// Row m (real), column mu (complex) of the change of basis.
std::complex<double> realFromComplex(int m, int mu) {
  if (std::abs(m) != std::abs(mu)) return 0;
  const double h = std::sqrt(0.5), sign = std::abs(m) % 2 ? -1 : 1;
  if (m == 0) return 1;
  if (m > 0) return mu > 0 ? sign * h : h;
  return mu > 0 ? std::complex<double>(0, -sign * h) : std::complex<double>(0, h);
}

}  // namespace

std::vector<double> wigner3j(int l1, int l2, int l3) {
  // e3nn stores the tensors for l1 <= l2 <= l3 and permutes; an odd
  // permutation brings (-1)^(l1+l2+l3).
  int l[3] = {l1, l2, l3}, p[3] = {0, 1, 2}, odd = 0;
  for (int pass = 0; pass < 2; ++pass)
    for (int k = 0; k < 2; ++k)
      if (l[p[k]] > l[p[k + 1]]) { std::swap(p[k], p[k + 1]); odd ^= 1; }
  const int a = l[p[0]], b = l[p[1]], c = l[p[2]], na = 2 * a + 1, nb = 2 * b + 1, nc = 2 * c + 1;
  std::vector<std::complex<double>> q(static_cast<size_t>(na * nb * nc));
  double re = 0, im = 0;
  for (int i = 0; i < na; ++i) for (int j = 0; j < nb; ++j) for (int k = 0; k < nc; ++k) {
    std::complex<double> s = 0;
    for (int x = -a; x <= a; ++x) for (int y = -b; y <= b; ++y) {
      const int z = -x - y;
      if (std::abs(z) > c) continue;
      s += realFromComplex(i - a, x) * realFromComplex(j - b, y) * realFromComplex(k - c, z) * complex3j(a, b, c, x, y, z);
    }
    q[static_cast<size_t>((i * nb + j) * nc + k)] = s;
    re += s.real() * s.real(); im += s.imag() * s.imag();
  }
  // The tensor is purely real or purely imaginary.
  std::vector<double> t(q.size());
  const double norm = std::sqrt(re > im ? re : im);
  for (size_t k = 0; k < q.size(); ++k) t[k] = (re > im ? q[k].real() : q[k].imag()) / norm;
  double lead = t[static_cast<size_t>((a * nb + b) * nc + c)];
  for (size_t k = 0; k < t.size() && std::abs(lead) < 1e-12; ++k) lead = t[k];
  double sign = lead < 0 ? -1 : 1;
  if (odd && (l1 + l2 + l3) % 2) sign = -sign;
  std::vector<double> out(t.size());
  int m[3];
  for (m[0] = 0; m[0] < 2 * l1 + 1; ++m[0]) for (m[1] = 0; m[1] < 2 * l2 + 1; ++m[1]) for (m[2] = 0; m[2] < 2 * l3 + 1; ++m[2]) {
    const double v = t[static_cast<size_t>((m[p[0]] * nb + m[p[1]]) * nc + m[p[2]])];
    out[static_cast<size_t>((m[0] * (2 * l2 + 1) + m[1]) * (2 * l3 + 1) + m[2])] = std::abs(v) < 1e-14 ? 0 : sign * v;
  }
  return out;
}

}  // namespace eccml
