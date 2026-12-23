#include "ecp.hpp"
#include <algorithm>
#include <cmath>
#include "ao.hpp"
#include "grid.hpp"
#include "timing.hpp"

namespace qm {
namespace {

double potential(const std::vector<EcpTerm>& terms, double r) {
  double u = 0;
  for (const auto& t : terms) u += t.coef * std::pow(r, t.n - 2) * std::exp(-t.exp * r * r);
  return u;
}

// Orthonormal real spherical harmonics l = 0..lmax at a unit vector, l^2+l+m.
void real_harmonics(int lmax, const double* p, double* y) {
  const double z = p[2];
  double cm = 1, sm = 0, pmm = std::sqrt(1 / (4 * kPi));  // cos(m phi) sin^m, sin(m phi) sin^m
  for (int m = 0; m <= lmax; ++m) {
    if (m) {
      const double c = cm * p[0] - sm * p[1];
      sm = cm * p[1] + sm * p[0];
      cm = c;
      pmm *= std::sqrt((2 * m + 1.0) / (2 * m));
    }
    const double s2 = m ? std::sqrt(2.0) : 1.0;
    double p0 = 0, p1 = pmm;
    for (int l = m; l <= lmax; ++l) {
      if (l > m) {
        const double a = std::sqrt((4.0 * l * l - 1) / (l * l - m * m));
        const double b = std::sqrt(((l - 1.0) * (l - 1.0) - m * m) / (4.0 * (l - 1) * (l - 1) - 1));
        const double t = a * (z * p1 - b * p0);
        p0 = p1;
        p1 = t;
      }
      y[l * l + l + m] = s2 * p1 * cm;
      if (m) y[l * l + l - m] = s2 * p1 * sm;
    }
  }
}

// The radial points of one centre and the AOs that reach them.
struct Centre {
  std::vector<int> shells;   // those that reach the potential
  std::vector<int> ao;       // AO index of each column
  std::vector<double> r, w;  // radial points, weights with r^2
  int nproj = 0;             // projections (l, m) per radial point
};

Centre centre_of(const Basis& b, int C, const EcpDef& e, double step) {
  Centre c;
  // Beyond rcut all of the centre's potentials are negligible.
  auto size = [&](double r) {
    double u = std::fabs(potential(e.local, r));
    for (const auto& t : e.semilocal) u = std::max(u, std::fabs(potential(t.second, r)));
    return u * r * r;
  };
  double rcut = 0;
  for (double r = 0.1; r < 40; r += 0.1)
    if (size(r) > 1e-14) rcut = r + 0.1;
  // r = exp(t - exp(-t)): equal steps in t converge exponentially, and the
  // points crowd towards the nucleus as steep potentials need.
  for (double t = -3.2;; t += step) {
    const double r = std::exp(t - std::exp(-t));
    if (r > rcut) break;
    c.r.push_back(r);
    c.w.push_back(step * r * (1 + std::exp(-t)) * r * r);
  }
  const double* R = b.molecule().atoms[C].x;
  for (int i = 0; i < b.nshl(); ++i) {
    const Shell& s = b.shells()[i];
    const double d = std::sqrt(std::pow(s.center[0] - R[0], 2) + std::pow(s.center[1] - R[1], 2) + std::pow(s.center[2] - R[2], 2));
    if (d > s.extent + rcut) continue;
    c.shells.push_back(i);
    for (int k = 0; k < s.nao; ++k) c.ao.push_back(s.ao0 + k);
  }
  for (const auto& t : e.semilocal) c.nproj += 2 * t.first + 1;
  return c;
}

// Projections of the AOs (deriv 0) and of their gradients (deriv 1) on the
// harmonics of every sphere: rows (radial point, l, m).  u is the weight of a
// row.  local(k, w, phi) gets each sphere where the local part counts.
template <class Local>
void project(const Basis& b, int C, const EcpDef& e, const Centre& c, int nang, int deriv, Mat* Q, Vec& u, const Local& local) {
  const auto leb = lebedev_rule(nang);
  int lmax = 0;
  for (const auto& t : e.semilocal) lmax = std::max(lmax, t.first);
  Mat Y(nang, c.nproj);
  for (int i = 0; i < nang; ++i) {
    std::vector<double> y((lmax + 1) * (lmax + 1));
    real_harmonics(lmax, leb[i].data(), y.data());
    int j = 0;
    for (const auto& t : e.semilocal)
      for (int m = -t.first; m <= t.first; ++m) Y(i, j++) = 4 * kPi * leb[i][3] * y[t.first * (t.first + 1) + m];
  }
  const int nr = static_cast<int>(c.r.size()), n = static_cast<int>(c.ao.size());
  for (int d = 0; d < (deriv ? 4 : 1); ++d) Q[d] = Mat::Zero(nr * c.nproj, n);
  u = Vec::Zero(nr * c.nproj);
  const double* R = b.molecule().atoms[C].x;
#pragma omp parallel for schedule(dynamic)
  for (int k = 0; k < nr; ++k) {
    std::vector<double> xyz(3 * nang);
    for (int i = 0; i < nang; ++i)
      for (int d = 0; d < 3; ++d) xyz[3 * i + d] = R[d] + c.r[k] * leb[i][d];
    AoValues ao;
    eval_ao(b, xyz.data(), nang, deriv, ao, &c.shells);
    const Mat* part[4] = {&ao.phi, &ao.dx, &ao.dy, &ao.dz};
    if (c.nproj)
      for (int d = 0; d < (deriv ? 4 : 1); ++d)
        Q[d].middleRows(k * c.nproj, c.nproj).noalias() = Y.transpose() * *part[d];
    int j = k * c.nproj;
    for (const auto& t : e.semilocal) {
      const double v = c.w[k] * potential(t.second, c.r[k]);
      for (int m = 0; m < 2 * t.first + 1; ++m) u(j++) = v;
    }
    const double v = c.w[k] * potential(e.local, c.r[k]);
    if (std::fabs(v) < 1e-16) continue;
    Vec w(nang);
    for (int i = 0; i < nang; ++i) w(i) = 4 * kPi * leb[i][3] * v;
#pragma omp critical(ecp_local)
    local(w, part);
  }
}

}  // namespace

Mat ecp_matrix(const Basis& b, const EcpQuadrature& q) {
  Timed tm("core potentials");
  Mat V = Mat::Zero(b.nbf(), b.nbf());
  for (const auto& ce : b.ecps()) {
    const Centre c = centre_of(b, ce.first, ce.second, q.step);
    const int n = static_cast<int>(c.ao.size());
    Mat Q, Vc = Mat::Zero(n, n);
    Vec u;
    project(b, ce.first, ce.second, c, q.angular, 0, &Q, u, [&](const Vec& w, const Mat* const* p) {
      Vc.noalias() += p[0]->transpose() * (w.asDiagonal() * *p[0]);
    });
    Vc.noalias() += Q.transpose() * (u.asDiagonal() * Q);
    for (int i = 0; i < n; ++i)
      for (int j = 0; j < n; ++j) V(c.ao[i], c.ao[j]) += 0.5 * (Vc(i, j) + Vc(j, i));
  }
  return V;
}

void ecp_gradient(const Basis& b, const Mat& D, std::vector<double>& g, const EcpQuadrature& q) {
  Timed tm("core potential gradient");
  std::vector<int> atom(b.nbf());
  for (const Shell& s : b.shells())
    for (int k = 0; k < s.nao; ++k) atom[s.ao0 + k] = s.atom;
  for (const auto& ce : b.ecps()) {
    const Centre c = centre_of(b, ce.first, ce.second, q.step);
    const int n = static_cast<int>(c.ao.size());
    Mat Dc(n, n), Q[4], G = Mat::Zero(n, 3);  // G: tr(D dV) by the function that moves
    for (int i = 0; i < n; ++i)
      for (int j = 0; j < n; ++j) Dc(i, j) = D(c.ao[i], c.ao[j]);
    Vec u;
    project(b, ce.first, ce.second, c, q.angular, 1, Q, u, [&](const Vec& w, const Mat* const* p) {
      const Mat T = w.asDiagonal() * (*p[0] * Dc);
      for (int d = 0; d < 3; ++d) G.col(d) -= 2 * p[d + 1]->cwiseProduct(T).colwise().sum().transpose();
    });
    const Mat T = u.asDiagonal() * (Q[0] * Dc);
    for (int d = 0; d < 3; ++d) {
      G.col(d) -= 2 * Q[d + 1].cwiseProduct(T).colwise().sum().transpose();
      for (int i = 0; i < n; ++i) {
        g[3 * atom[c.ao[i]] + d] += G(i, d);
        g[3 * ce.first + d] -= G(i, d);
      }
    }
  }
}

}  // namespace qm
