// SPDX-License-Identifier: ECL-2.0
#include "integrals.hpp"
#include "data.hpp"

#include <cmath>
#include <stdexcept>

namespace eccextb {
namespace {
const double kPi = std::acos(-1.0);

struct Cart {
  int p[3];
};
const std::vector<Cart> kCart[3] = {
    {{{0, 0, 0}}},
    {{{1, 0, 0}}, {{0, 1, 0}}, {{0, 0, 1}}},
    {{{2, 0, 0}}, {{0, 2, 0}}, {{0, 0, 2}}, {{1, 1, 0}}, {{1, 0, 1}}, {{0, 1, 1}}}};

const int kOp[10][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {2, 0, 0},
                        {0, 2, 0}, {0, 0, 2}, {1, 1, 0}, {1, 0, 1}, {0, 1, 1}};

// Rows: real solid harmonics; columns: the Cartesian products above.
Eigen::MatrixXd toSpherical(int l) {
  if (l < 2) return Eigen::MatrixXd::Identity(2 * l + 1, 2 * l + 1);
  Eigen::MatrixXd t = Eigen::MatrixXd::Zero(5, 6);
  const double h = std::sqrt(3.0) / 2;
  t(0, 0) = t(0, 1) = -0.5;
  t(0, 2) = 1;
  t(1, 0) = h;
  t(1, 1) = -h;
  t(2, 3) = t(3, 4) = t(4, 5) = std::sqrt(3.0);
  return t;
}

// 1D overlaps <x_A^i | x_B^j>, i <= la + 2 (a moment about A is one more power
// of x_A), j <= lb, by Obara and Saika's recurrence.
void overlap1d(double pa, double pb, double p, int imax, int jmax, double s[5][4]) {
  const double f = 0.5 / p;
  s[0][0] = std::sqrt(kPi / p);
  for (int i = 0; i < imax; ++i) s[i + 1][0] = pa * s[i][0] + (i ? i * f * s[i - 1][0] : 0);
  for (int j = 0; j < jmax; ++j)
    for (int i = 0; i <= imax; ++i)
      s[i][j + 1] = pb * s[i][j] + (i ? i * f * s[i - 1][j] : 0) + (j ? j * f * s[i][j - 1] : 0);
}
}  // namespace

std::vector<Shell> makeShells(const Molecule& mol) {
  std::vector<Shell> out;
  int first = 0;
  for (int a = 0; a < mol.size(); ++a) {
    const Element* e = findElement(mol.z[a]);
    if (!e) throw std::runtime_error("no GFN2-xTB parameters for element " + std::to_string(mol.z[a]));
    for (int i = 0; i < e->nshell; ++i) {
      const int l = e->l[i];
      const StoExpansion* sto = findSto(e->n[i], l, e->ngauss[i]);
      if (!sto) throw std::runtime_error("no Gaussian expansion for a shell");
      Shell sh{a, l, first, i, {}, {}};
      for (int k = 0; k < sto->ngauss; ++k) {
        const double x = sto->alpha[k] * e->zeta[i] * e->zeta[i];
        // Norm of x^l exp(-x r^2) for the product of highest power; the
        // solid harmonics above are normalised with (2l-1)!!.
        const double odd = l == 2 ? 3 : 1;
        sh.alpha.push_back(x);
        sh.coeff.push_back(sto->coeff[k] * std::pow(2 * x / kPi, 0.75) * std::pow(4 * x, 0.5 * l) /
                           std::sqrt(odd));
      }
      first += sh.size();
      out.push_back(sh);
    }
  }
  return out;
}

Integrals computeIntegrals(const Molecule& mol, const std::vector<Shell>& shells) {
  const int n = shells.empty() ? 0 : shells.back().first + shells.back().size();
  Integrals out;
  out.s = Eigen::MatrixXd::Zero(n, n);
  for (auto& m : out.dipole) m = out.s;
  for (auto& m : out.quadrupole) m = out.s;
  const Eigen::MatrixXd sph[3] = {toSpherical(0), toSpherical(1), toSpherical(2)};
#pragma omp parallel for schedule(dynamic)
  for (int is = 0; is < int(shells.size()); ++is) {
    const Shell& a = shells[is];
    for (const Shell& b : shells) {
      const Eigen::Vector3d ab = mol.xyz.col(b.atom) - mol.xyz.col(a.atom);
      const double r2 = ab.squaredNorm();
      const auto &ca = kCart[a.l], &cb = kCart[b.l];
      Eigen::MatrixXd block[10];
      for (auto& m : block) m = Eigen::MatrixXd::Zero(ca.size(), cb.size());
      for (size_t i = 0; i < a.alpha.size(); ++i)
        for (size_t j = 0; j < b.alpha.size(); ++j) {
          const double p = a.alpha[i] + b.alpha[j], mu = a.alpha[i] * b.alpha[j] / p;
          if (mu * r2 > 55) continue;
          const double pre = a.coeff[i] * b.coeff[j] * std::exp(-mu * r2);
          double s[3][5][4];
          for (int x = 0; x < 3; ++x) {
            const double pa = b.alpha[j] / p * ab[x];
            overlap1d(pa, pa - ab[x], p, a.l + 2, b.l, s[x]);
          }
          for (int o = 0; o < 10; ++o)
            for (size_t u = 0; u < ca.size(); ++u)
              for (size_t v = 0; v < cb.size(); ++v) {
                double t = pre;
                for (int x = 0; x < 3; ++x) t *= s[x][ca[u].p[x] + kOp[o][x]][cb[v].p[x]];
                block[o](u, v) += t;
              }
        }
      for (int o = 0; o < 10; ++o) {
        Eigen::MatrixXd& m = o == 0 ? out.s : o < 4 ? out.dipole[o - 1] : out.quadrupole[o - 4];
        m.block(a.first, b.first, a.size(), b.size()) =
            sph[a.l] * block[o] * sph[b.l].transpose();
      }
    }
  }
  return out;
}

void addIntegralGradient(const Molecule& mol, const std::vector<Shell>& shells,
                         const Eigen::MatrixXd& ps, const Eigen::MatrixXd& p,
                         const Eigen::MatrixXd* moment, Eigen::Matrix3Xd& g) {
  const Eigen::MatrixXd sph[3] = {toSpherical(0), toSpherical(1), toSpherical(2)};
  const int nop = moment ? 10 : 1;
#pragma omp parallel
  {
    Eigen::Matrix3Xd mine = Eigen::Matrix3Xd::Zero(3, mol.size());
#pragma omp for schedule(dynamic)
    for (int is = 0; is < int(shells.size()); ++is) {
      const Shell& a = shells[is];
      for (const Shell& b : shells) {
        // An integral depends on the distance vector alone, also a moment with
        // its origin on a: nothing within an atom, and minus the force on a.
        if (a.atom == b.atom) continue;
        const Eigen::Vector3d ab = mol.xyz.col(b.atom) - mol.xyz.col(a.atom);
        const double r2 = ab.squaredNorm();
        const auto &ca = kCart[a.l], &cb = kCart[b.l];
        const Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic, 0, 6, 6> d0 =
            sph[a.l].transpose() * ps.block(a.first, b.first, a.size(), b.size()) * sph[b.l];
        const Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic, 0, 6, 6> d1 =
            sph[a.l].transpose() * p.block(a.first, b.first, a.size(), b.size()) * sph[b.l];
        double c[10] = {1};
        for (int o = 1; o < nop; ++o) c[o] = (*moment)(o - 1, a.atom);
        Eigen::Vector3d force = Eigen::Vector3d::Zero();
        for (size_t i = 0; i < a.alpha.size(); ++i)
          for (size_t j = 0; j < b.alpha.size(); ++j) {
            const double q = a.alpha[i] + b.alpha[j], mu = a.alpha[i] * b.alpha[j] / q;
            if (mu * r2 > 55) continue;
            const double pre = a.coeff[i] * b.coeff[j] * std::exp(-mu * r2);
            double s[3][5][4], d[3][5][3];
            for (int x = 0; x < 3; ++x) {
              const double pa = b.alpha[j] / q * ab[x];
              overlap1d(pa, pa - ab[x], q, a.l + 2, b.l + 1, s[x]);
              for (int u = 0; u <= a.l + 2; ++u)
                for (int v = 0; v <= b.l; ++v)
                  d[x][u][v] = 2 * b.alpha[j] * s[x][u][v + 1] - (v ? v * s[x][u][v - 1] : 0);
            }
            for (size_t u = 0; u < ca.size(); ++u)
              for (size_t v = 0; v < cb.size(); ++v) {
                Eigen::Vector3d sum = Eigen::Vector3d::Zero();
                for (int o = 0; o < nop; ++o) {
                  const double w = pre * (o ? c[o] * d1(u, v) : d0(u, v));
                  double f[3], df[3];
                  for (int x = 0; x < 3; ++x) {
                    const int m = ca[u].p[x] + kOp[o][x], k = cb[v].p[x];
                    f[x] = s[x][m][k];
                    df[x] = d[x][m][k];
                  }
                  sum += w * Eigen::Vector3d(df[0] * f[1] * f[2], f[0] * df[1] * f[2],
                                             f[0] * f[1] * df[2]);
                }
                force += sum;
              }
          }
        mine.col(b.atom) += force;
        mine.col(a.atom) -= force;
      }
    }
#pragma omp critical
    g += mine;
  }
}
}  // namespace eccextb
