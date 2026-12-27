#include "d3_core.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <utility>
#ifdef _OPENMP
#include <omp.h>
#endif
#include "d3_data.inc"

namespace d3 {

namespace {

namespace d3data = qm::d3data;

constexpr double kCnSteepness = 16.0;  // k1 of the counting function
constexpr double kWeightExp = 4.0;     // k3 of the Gaussian reference weights

// mctc-lib's Bohr radius (CODATA 2018), the one its radii are converted with.
constexpr double kAngToBohrMctc = 1.0 / 0.529177210903;

int npair_index(int zi, int zj) {  // 0-based element-pair block, zi >= zj (1-based Z)
  return zj + zi * (zi - 1) / 2 - 1;
}

// Reference C6 of reference a of element zi with reference b of element zj.
double ref_c6(int zi, int a, int zj, int b) {
  const int R = d3data::max_ref;
  if (zi > zj) return d3data::reference_c6[a + R * b + R * R * npair_index(zi, zj)];
  return d3data::reference_c6[b + R * a + R * R * npair_index(zj, zi)];
}

double covalent_radius(int Z) {  // D3: 4/3 of Pyykko-Atsumi, bohr
  return 4.0 / 3.0 * d3data::covalent_rad_2009_angstrom[Z - 1] * kAngToBohrMctc;
}

double sqrt_zr4r2(int Z) {  // sqrt(0.5 * <r4>/<r2> * sqrt(Z)), as simple-dftd3
  return std::sqrt(0.5 * d3data::r4_over_r2[Z - 1] * std::sqrt(double(Z)));
}

using Vector = std::array<double, 3>;

double dot(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// 1 up to width before the cutoff, then smoothly to 0 at the cutoff; slope is
// its derivative.  Without a width it is 1 everywhere.
double switched(double r, double cutoff, double width, double& slope) {
  slope = 0;
  if (width <= 0 || r <= cutoff - width) return 1;
  const double t = (cutoff - r) / width;
  slope = -30 * t * t * (1 - t) * (1 - t) / width;
  return t * t * t * (10 - 15 * t + 6 * t * t);
}

// The translations by which one atom may be moved to come within cutoff of
// another, as rows along the third lattice vector; for a molecule one row with
// the zero vector alone.
struct Rows {
  std::vector<Vector> start;   // i a1 + j a2
  Vector along{0, 0, 0};       // a3
  int most = 0;                // k a3 with |k| up to this
};

Rows translations(const Lattice* lattice, const std::vector<double>& x, double cutoff) {
  Rows rows;
  if (!lattice) {
    rows.start.push_back({0, 0, 0});
    return rows;
  }
  std::array<Vector, 3> a, b;
  for (int k = 0; k < 3; ++k) a[k] = {lattice->a[k][0], lattice->a[k][1], lattice->a[k][2]};
  auto cross = [](const Vector& u, const Vector& v) {
    return Vector{u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
  };
  const double volume = dot(a[0], cross(a[1], a[2]));
  int most[3];
  for (int k = 0; k < 3; ++k) {
    b[k] = cross(a[(k + 1) % 3], a[(k + 2) % 3]);
    for (double& c : b[k]) c /= volume;
    double low = 1e300, high = -1e300;
    for (std::size_t i = 0; i + 2 < x.size(); i += 3) {
      const double f = dot(b[k], {x[i], x[i + 1], x[i + 2]});
      low = std::min(low, f);
      high = std::max(high, f);
    }
    most[k] = static_cast<int>(std::ceil(cutoff * std::sqrt(dot(b[k], b[k])) + high - low));
  }
  for (int i = -most[0]; i <= most[0]; ++i)
    for (int j = -most[1]; j <= most[1]; ++j) {
      Vector v;
      for (int c = 0; c < 3; ++c) v[c] = i * a[0][c] + j * a[1][c];
      rows.start.push_back(v);
    }
  rows.along = a[2];
  rows.most = most[2];
  return rows;
}

// What a sum over pairs of atoms gives.
struct Sums {
  explicit Sums(int n) : atom(n, 0.0), g(3 * static_cast<std::size_t>(n), 0.0) {}
  double E = 0;
  std::vector<double> atom, g;   // one number per atom; the gradient
  double strain[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};

  // s is dE/dr divided by r, times the separation vector
  void add(int i, int j, const double* d, double s) {
    for (int c = 0; c < 3; ++c) {
      g[3 * i + c] += s * d[c];
      g[3 * j + c] -= s * d[c];
      for (int e = 0; e < 3; ++e) strain[c][e] += s * d[c] * d[e];
    }
  }
  void operator+=(const Sums& o) {
    E += o.E;
    for (std::size_t i = 0; i < atom.size(); ++i) atom[i] += o.atom[i];
    for (std::size_t i = 0; i < g.size(); ++i) g[i] += o.g[i];
    for (int c = 0; c < 3; ++c)
      for (int e = 0; e < 3; ++e) strain[c][e] += o.strain[c][e];
  }
};

// Calls use(sums, i, j, d, r, share) for each pair of atoms no further apart
// than the cutoff, d from j to i, and returns the sums.  share is 1/2 for an
// atom with its own images, which come up twice, at d and at -d.  The threads
// have fixed shares of the work, so a repeated run gives the same digits.
template <class Use>
Sums for_pairs(const std::vector<double>& x, const Lattice* lattice, double cutoff, Use use) {
  const Rows rows = translations(lattice, x, cutoff);
  const int n = static_cast<int>(x.size() / 3);
  const double a2 = dot(rows.along, rows.along);
  int threads = 1;
#ifdef _OPENMP
  if (n >= (lattice ? 8 : 200)) threads = omp_get_max_threads();
#endif
  std::vector<Sums> part(threads, Sums(n));
#pragma omp parallel for schedule(static, 1) num_threads(threads)
  for (int t = 0; t < threads; ++t) {
    Sums sums(n);
    for (int i = t; i < n; i += threads)
      for (int j = 0; j < (lattice ? i + 1 : i); ++j)
        for (const Vector& v : rows.start) {
          const Vector p{x[3 * i] - x[3 * j] + v[0], x[3 * i + 1] - x[3 * j + 1] + v[1], x[3 * i + 2] - x[3 * j + 2] + v[2]};
          int first = 0, last = 0;
          if (lattice) {   // the k with |p + k a3| <= cutoff, with room for rounding
            const double middle = -dot(p, rows.along) / a2, square = (cutoff * cutoff - dot(p, p)) / a2 + middle * middle;
            if (square < -1e-9) continue;
            const double half = std::sqrt(std::max(square, 0.0)) + 1e-6;
            first = std::max(-rows.most, static_cast<int>(std::ceil(middle - half)));
            last = std::min(rows.most, static_cast<int>(std::floor(middle + half)));
          }
          for (int k = first; k <= last; ++k) {
            double d[3], r2 = 0;
            for (int c = 0; c < 3; ++c) {
              d[c] = p[c] + k * rows.along[c];
              r2 += d[c] * d[c];
            }
            if (lattice && (r2 > cutoff * cutoff || (i == j && r2 == 0))) continue;
            use(sums, i, j, d, std::sqrt(r2), i == j ? 0.5 : 1.0);
          }
        }
    part[t] = std::move(sums);
  }
  for (int t = 1; t < threads; ++t) part[0] += part[t];
  return part[0];
}

}  // namespace

int max_element() { return d3data::max_elem; }

bool bj_params(const std::string& method, Params& p) {
  // simple-dftd3 v1.7.0 src/dftd3/param.f90 (get_rational_damping), the
  // values of Grimme, Ehrlich, Goerigk, JCC 32, 1456 (2011); s6 = 1.
  if (method == "b3lyp") p = {1.0, 1.9889, 0.3981, 4.4211};
  else if (method == "pbe") p = {1.0, 0.7875, 0.4289, 4.4407};
  else if (method == "pbe0") p = {1.0, 1.2177, 0.4145, 4.8593};
  else if (method == "hf") p = {1.0, 0.9171, 0.3385, 2.8830};
  else if (method == "tpss") p = {1.0, 1.9435, 0.4535, 4.4752};
  // L. Goerigk and S. Grimme, PCCP 13, 6670 (2011).
  else if (method == "tpssh") p = {1.0, 2.2382, 0.4529, 4.6550};
  // S. Ehlert et al., J. Chem. Phys. 154, 061101 (2021), as in simple-dftd3.
  else if (method == "r2scan") p = {1.0, 0.78981345, 0.49484001, 5.73083694};
  else return false;
  return true;
}

double bj_energy(const std::vector<int>& Z, const std::vector<double>& x, const Params& p, const Lattice* lattice,
                 Derivatives* derivatives, std::vector<double>* cnOut) {
  const int n = static_cast<int>(Z.size());
  if (x.size() != 3 * Z.size()) throw std::invalid_argument("D3(BJ): three coordinates per atom expected");
  for (int z : Z)
    if (z < 1 || z > d3data::max_elem) throw std::invalid_argument("D3(BJ) has no reference data for element number " + std::to_string(z));

  const double cnCutoff = lattice ? lattice->cn_cutoff : 0, pairCutoff = lattice ? lattice->pair_cutoff : 0;
  const double width = lattice ? lattice->switch_width : 0;
  const std::vector<double> cn = for_pairs(x, lattice, cnCutoff, [&](Sums& sums, int i, int j, const double*, double r, double share) {
    const double rc = covalent_radius(Z[i]) + covalent_radius(Z[j]);
    double slope;
    const double f = share * switched(r, cnCutoff, width, slope) / (1.0 + std::exp(-kCnSteepness * (rc / r - 1.0)));
    sums.atom[i] += f;
    sums.atom[j] += f;
  }).atom;
  if (cnOut) *cnOut = cn;

  // Normalised Gaussian weights of each atom's reference systems and their
  // CN derivatives.  Shifting by the smallest exponent keeps far-off CNs from
  // underflowing every weight; the normalisation cancels the shift.
  const int R = d3data::max_ref;
  std::vector<double> w(size_t(n) * R, 0.0), dw(size_t(n) * R, 0.0);
  for (int i = 0; i < n; ++i) {
    const int nr = d3data::number_of_references[Z[i] - 1];
    const double* rcn = d3data::reference_cn + R * (Z[i] - 1);
    double dmin = 1e300;
    for (int a = 0; a < nr; ++a) dmin = std::min(dmin, (rcn[a] - cn[i]) * (rcn[a] - cn[i]));
    double norm = 0, mean = 0;
    for (int a = 0; a < nr; ++a) norm += (w[i * R + a] = std::exp(-kWeightExp * ((rcn[a] - cn[i]) * (rcn[a] - cn[i]) - dmin)));
    for (int a = 0; a < nr; ++a) {
      w[i * R + a] /= norm;
      mean += w[i * R + a] * 2 * kWeightExp * (rcn[a] - cn[i]);
    }
    for (int a = 0; a < nr; ++a) dw[i * R + a] = w[i * R + a] * (2 * kWeightExp * (rcn[a] - cn[i]) - mean);
  }

  // C6 of each pair of atoms, the same for all images.
  struct Pair { double c6, dc6i, dc6j, rr, r06, r08; };
  std::vector<Pair> pairs(size_t(n) * (n + 1) / 2);
  auto pair = [&](int i, int j) -> Pair& { return pairs[size_t(i) * (i + 1) / 2 + j]; };
  for (int i = 0; i < n; ++i)
    for (int j = 0; j <= i; ++j) {
      const int ni = d3data::number_of_references[Z[i] - 1], nj = d3data::number_of_references[Z[j] - 1];
      double c6 = 0, dc6i = 0, dc6j = 0;
      for (int a = 0; a < ni; ++a)
        for (int b = 0; b < nj; ++b) {
          const double c = ref_c6(Z[i], a, Z[j], b);
          c6 += w[i * R + a] * w[j * R + b] * c;
          dc6i += dw[i * R + a] * w[j * R + b] * c;
          dc6j += w[i * R + a] * dw[j * R + b] * c;
        }
      const double rr = 3.0 * sqrt_zr4r2(Z[i]) * sqrt_zr4r2(Z[j]);  // C8 / C6
      const double r0 = p.a1 * std::sqrt(rr) + p.a2;
      const double r06 = std::pow(r0, 6);
      pair(i, j) = {c6, dc6i, dc6j, rr, r06, r06 * r0 * r0};
    }

  Sums total = for_pairs(x, lattice, pairCutoff, [&](Sums& sums, int i, int j, const double* d, double r, double share) {
    const Pair& q = pair(i, j);
    const double r2 = r * r, r6 = r2 * r2 * r2, r8 = r6 * r2;
    const double t6 = 1.0 / (r6 + q.r06), t8 = 1.0 / (r8 + q.r08);
    double slope;
    const double on = switched(r, pairCutoff, width, slope), plain = p.s6 * t6 + p.s8 * q.rr * t8;
    const double dEdc6 = -share * on * plain;
    sums.E += q.c6 * dEdc6;
    if (!derivatives) return;
    sums.atom[i] += dEdc6 * q.dc6i;
    sums.atom[j] += dEdc6 * q.dc6j;
    sums.add(i, j, d, share * q.c6 * (on * (p.s6 * 6.0 * r6 * t6 * t6 + p.s8 * q.rr * 8.0 * r8 * t8 * t8) / r2 - slope * plain / r));
  });
  if (!derivatives) return total.E;
  const std::vector<double> dEdcn = total.atom;

  // Chain rule through the coordination numbers.
  total += for_pairs(x, lattice, cnCutoff, [&](Sums& sums, int i, int j, const double* d, double r, double share) {
    const double rc = covalent_radius(Z[i]) + covalent_radius(Z[j]);
    const double f = 1.0 / (1.0 + std::exp(-kCnSteepness * (rc / r - 1.0)));
    double slope;
    const double on = switched(r, cnCutoff, width, slope);
    const double dfdr = -on * f * (1.0 - f) * kCnSteepness * rc / (r * r) + slope * f;
    sums.add(i, j, d, share * (dEdcn[i] + dEdcn[j]) * dfdr / r);
  });
  derivatives->gradient = total.g;
  for (int c = 0; c < 3; ++c)
    for (int e = 0; e < 3; ++e) derivatives->strain[c][e] = total.strain[c][e];
  return total.E;
}

}  // namespace d3
