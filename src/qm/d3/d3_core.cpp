#include "d3_core.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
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

// The lattice vectors by which one atom may be moved to come within cutoff of
// another; for a molecule the zero vector alone.
std::vector<Vector> translations(const Lattice* lattice, const std::vector<double>& x, double cutoff) {
  if (!lattice) return {Vector{0, 0, 0}};
  std::array<Vector, 3> a, b;
  for (int k = 0; k < 3; ++k) a[k] = {lattice->a[k][0], lattice->a[k][1], lattice->a[k][2]};
  auto cross = [](const Vector& u, const Vector& v) {
    return Vector{u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
  };
  const double volume = dot(a[0], cross(a[1], a[2]));
  int most[3];
  double reach = 0;   // the longest separation inside the list of atoms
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
    reach += (high - low) * std::sqrt(dot(a[k], a[k]));
  }
  std::vector<Vector> t;
  for (int i = -most[0]; i <= most[0]; ++i)
    for (int j = -most[1]; j <= most[1]; ++j)
      for (int k = -most[2]; k <= most[2]; ++k) {
        Vector v;
        for (int c = 0; c < 3; ++c) v[c] = i * a[0][c] + j * a[1][c] + k * a[2][c];
        if (dot(v, v) <= (cutoff + reach) * (cutoff + reach)) t.push_back(v);
      }
  return t;
}

// Calls use(i, j, d, r, share) for each pair of atoms no further apart than the
// cutoff, d from j to i.  share is 1/2 for an atom with its own images, which
// come up twice, at d and at -d.
template <class Use>
void for_pairs(const std::vector<double>& x, const Lattice* lattice, double cutoff, Use use) {
  const std::vector<Vector> t = translations(lattice, x, cutoff);
  const int n = static_cast<int>(x.size() / 3);
  for (int i = 0; i < n; ++i)
    for (int j = 0; j < (lattice ? i + 1 : i); ++j)
      for (const Vector& v : t) {
        double d[3], r2 = 0;
        for (int c = 0; c < 3; ++c) {
          d[c] = x[3 * i + c] - x[3 * j + c] + v[c];
          r2 += d[c] * d[c];
        }
        if (lattice && (r2 > cutoff * cutoff || (i == j && r2 == 0))) continue;
        use(i, j, d, std::sqrt(r2), i == j ? 0.5 : 1.0);
      }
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
  else return false;
  return true;
}

double bj_energy(const std::vector<int>& Z, const std::vector<double>& x, const Params& p, const Lattice* lattice,
                 Derivatives* derivatives, std::vector<double>* cnOut) {
  const int n = static_cast<int>(Z.size());
  if (x.size() != 3 * Z.size()) throw std::invalid_argument("D3(BJ): three coordinates per atom expected");
  for (int z : Z)
    if (z < 1 || z > d3data::max_elem) throw std::invalid_argument("D3(BJ) has no reference data for element number " + std::to_string(z));

  std::vector<double> cn(n, 0.0);
  const double cnCutoff = lattice ? lattice->cn_cutoff : 0, pairCutoff = lattice ? lattice->pair_cutoff : 0;
  for_pairs(x, lattice, cnCutoff, [&](int i, int j, const double*, double r, double share) {
    const double rc = covalent_radius(Z[i]) + covalent_radius(Z[j]);
    const double f = share / (1.0 + std::exp(-kCnSteepness * (rc / r - 1.0)));
    cn[i] += f;
    cn[j] += f;
  });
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

  double E = 0;
  std::vector<double> dEdcn(n, 0.0), g(3 * size_t(n), 0.0);
  double strain[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
  // s is dE/dr divided by r, times the separation vector
  auto add = [&](int i, int j, const double* d, double s) {
    for (int c = 0; c < 3; ++c) {
      g[3 * i + c] += s * d[c];
      g[3 * j + c] -= s * d[c];
      for (int e = 0; e < 3; ++e) strain[c][e] += s * d[c] * d[e];
    }
  };
  for_pairs(x, lattice, pairCutoff, [&](int i, int j, const double* d, double r, double share) {
    const Pair& q = pair(i, j);
    const double r2 = r * r, r6 = r2 * r2 * r2, r8 = r6 * r2;
    const double t6 = 1.0 / (r6 + q.r06), t8 = 1.0 / (r8 + q.r08);
    const double dEdc6 = -share * (p.s6 * t6 + p.s8 * q.rr * t8);
    E += q.c6 * dEdc6;
    if (!derivatives) return;
    dEdcn[i] += dEdc6 * q.dc6i;
    dEdcn[j] += dEdc6 * q.dc6j;
    add(i, j, d, share * q.c6 * (p.s6 * 6.0 * r6 * t6 * t6 + p.s8 * q.rr * 8.0 * r8 * t8 * t8) / r2);
  });
  if (!derivatives) return E;

  // Chain rule through the coordination numbers.
  for_pairs(x, lattice, cnCutoff, [&](int i, int j, const double* d, double r, double share) {
    const double rc = covalent_radius(Z[i]) + covalent_radius(Z[j]);
    const double f = 1.0 / (1.0 + std::exp(-kCnSteepness * (rc / r - 1.0)));
    const double dfdr = -f * (1.0 - f) * kCnSteepness * rc / (r * r);
    add(i, j, d, share * (dEdcn[i] + dEdcn[j]) * dfdr / r);
  });
  derivatives->gradient = g;
  for (int c = 0; c < 3; ++c)
    for (int e = 0; e < 3; ++e) derivatives->strain[c][e] = strain[c][e];
  return E;
}

}  // namespace d3
