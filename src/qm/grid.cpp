#include "grid.hpp"
#include "kernels.hpp"
#include <Eigen/Dense>
#include <algorithm>
#include <cmath>
#include "common.hpp"
#include "timing.hpp"
#include "lebedev_data.inc"

namespace qm {

std::vector<int> lebedev_sizes() {
  std::vector<int> v;
  for (const auto& e : leb_registry) v.push_back(e.npts);
  return v;
}

std::vector<std::array<double, 4>> lebedev_rule(int npts) {
  for (const auto& e : leb_registry)
    if (e.npts == npts) {
      std::vector<std::array<double, 4>> v(npts);
      for (int i = 0; i < npts; ++i) for (int c = 0; c < 4; ++c) v[i][c] = e.data[i][c];
      return v;
    }
  throw Error("no Lebedev grid with " + std::to_string(npts) + " points");
}

namespace {

// Treutler-Ahlrichs radial scaling xi (Z = 1..36); 1.0-1.3 beyond.
double ta_xi(int Z) {
  static const double xi[] = {0, 0.8, 0.9, 1.8, 1.4, 1.3, 1.1, 0.9, 0.9, 0.9, 0.9,
                              1.4, 1.3, 1.3, 1.2, 1.1, 1.0, 1.0, 1.0, 1.5, 1.4};
  if (Z < static_cast<int>(sizeof(xi) / sizeof(xi[0]))) return xi[Z];
  return 1.3;
}

// Bragg-Slater radii (angstrom) for Becke's size adjustment.
double bragg(int Z) {
  static const double r[] = {0, 0.35, 0.35, 1.45, 1.05, 0.85, 0.70, 0.65, 0.60, 0.50, 0.45,
                             1.80, 1.50, 1.25, 1.10, 1.00, 1.00, 1.00, 1.00};
  if (Z < static_cast<int>(sizeof(r) / sizeof(r[0]))) return r[Z];
  return 1.3;
}

double becke_s(double nu) {
  for (int i = 0; i < 3; ++i) nu = 1.5 * nu - 0.5 * nu * nu * nu;
  return 0.5 * (1.0 - nu);
}

// d ln(becke_s)/d nu
double becke_dlns(double nu) {
  double dp = 1.0;
  for (int i = 0; i < 3; ++i) { dp *= 1.5 * (1.0 - nu * nu); nu = 1.5 * nu - 0.5 * nu * nu * nu; }
  return nu < 1.0 ? -dp / (1.0 - nu) : 0.0;
}

// d ln(becke_s)/d nu and the second derivative
void becke_dlns2(double nu, double& first, double& second) {
  double dp = 1.0, ddp = 0.0;
  for (int i = 0; i < 3; ++i) {
    const double q = 1.5 * (1.0 - nu * nu);
    ddp = ddp * q - 3.0 * nu * dp * dp;
    dp *= q;
    nu = 1.5 * nu - 0.5 * nu * nu * nu;
  }
  first = second = 0;
  if (!(nu < 1.0)) return;
  first = -dp / (1.0 - nu);
  second = -ddp / (1.0 - nu) - first * first;
}

}  // namespace

BeckePartition::BeckePartition(const Molecule& mol)
    : mol_(mol), na_(static_cast<int>(mol.atoms.size())), aij_(na_ * na_, 0.0), rij_(na_ * na_, 0.0), d_(na_), P_(na_),
      u_(3 * na_), dB_(3 * na_) {
  for (int i = 0; i < na_; ++i)
    for (int j = 0; j < na_; ++j) {
      double dx = mol_.atoms[i].x[0] - mol_.atoms[j].x[0], dy = mol_.atoms[i].x[1] - mol_.atoms[j].x[1],
             dz = mol_.atoms[i].x[2] - mol_.atoms[j].x[2];
      rij_[i * na_ + j] = std::sqrt(dx * dx + dy * dy + dz * dz);
      if (i != j) {
        double chi = bragg(mol_.atoms[i].basis_Z()) / bragg(mol_.atoms[j].basis_Z());
        double u = (chi - 1) / (chi + 1), a = u / (u * u - 1);
        aij_[i * na_ + j] = std::max(-0.5, std::min(0.5, a));
      }
    }
}

void BeckePartition::cells(const double* p) {
  for (int k = 0; k < na_; ++k) {
    double dx = p[0] - mol_.atoms[k].x[0], dy = p[1] - mol_.atoms[k].x[1], dz = p[2] - mol_.atoms[k].x[2];
    d_[k] = std::sqrt(dx * dx + dy * dy + dz * dz);
  }
  sum_ = 0;
  for (int i = 0; i < na_; ++i) {
    double pr = 1;
    for (int j = 0; j < na_ && pr > 1e-30; ++j) {
      if (i == j) continue;
      double mu = (d_[i] - d_[j]) / rij_[i * na_ + j];
      pr *= becke_s(mu + aij_[i * na_ + j] * (1 - mu * mu));
    }
    P_[i] = pr;
    sum_ += pr;
  }
}

double BeckePartition::share(int A, const double* p) {
  if (na_ == 1) return 1.0;
  cells(p);
  return sum_ > 0 ? P_[A] / sum_ : 0.0;
}

// d ln(P_A/sum) = sum_i c_i d ln P_i with c_i = delta_iA - P_i/sum.  The
// derivatives are taken with the point fixed; that of A, which carries the
// point along, follows from translation.
void BeckePartition::add_log_gradient(int A, const double* p, double f, double* g) {
  if (na_ == 1) return;
  cells(p);
  if (!(P_[A] > 0)) return;
  for (int k = 0; k < na_; ++k)
    for (int c = 0; c < 3; ++c) u_[3 * k + c] = d_[k] > 0 ? (p[c] - mol_.atoms[k].x[c]) / d_[k] : 0.0;
  std::fill(dB_.begin(), dB_.end(), 0.0);
  double others = 0;  // 1 - P_A/sum without the cancellation
  for (int i = 0; i < na_; ++i) if (i != A) others += P_[i] / sum_;
  for (int i = 0; i < na_; ++i) {
    const double ci = i == A ? others : -P_[i] / sum_;
    if (std::fabs(ci) < 1e-20) continue;
    for (int j = 0; j < na_; ++j) {
      if (j == i) continue;
      const double R = rij_[i * na_ + j], a = aij_[i * na_ + j], mu = (d_[i] - d_[j]) / R;
      const double t = ci * becke_dlns(mu + a * (1 - mu * mu)) * (1 - 2 * a * mu) / R;
      if (t == 0) continue;
      for (int c = 0; c < 3; ++c) {
        const double e = mu * (mol_.atoms[i].x[c] - mol_.atoms[j].x[c]) / R;
        dB_[3 * i + c] -= t * (u_[3 * i + c] + e);
        dB_[3 * j + c] += t * (u_[3 * j + c] + e);
      }
    }
  }
  for (int B = 0; B < na_; ++B) {
    if (B == A) continue;
    for (int c = 0; c < 3; ++c) { g[3 * B + c] += f * dB_[3 * B + c]; g[3 * A + c] -= f * dB_[3 * B + c]; }
  }
}

// With L = ln(P_A/sum), l_i = ln P_i and q_i = P_i/sum:
// L_x = l_A,x - m_x, m = sum_i q_i l_i,x;  L_xy = l_A,xy - sum_i q_i (l_i,xy +
// l_i,x l_i,y) + m_x m_y;  share_xy/share = L_xy + L_x L_y.
// The outer products go into one matrix product for many points: one by one,
// at every point, they cost more than the functional itself.  A term is left
// out when its bound is below kNone: even 1e9 of them stay under 1e-9.
void BeckePartition::add_hessian(int A, int n, const double* xyz, const double* w, const double* e, double* dw, double* H) {
  constexpr double kNone = 1e-18;
  constexpr int kCols = 256;
  const int n3 = 3 * na_;
  std::fill(dw, dw + static_cast<size_t>(n) * n3, 0.0);
  if (na_ == 1) return;
  Eigen::MatrixXd& S = S_;  // sum of w e share_xy/share, the points fixed
  S.setZero(n3, n3);
  X_.resize(n3, kCols);
  coef_.resize(kCols);
  Eigen::VectorXd m(n3), la(n3), L(n3);
  int nc = 0;
  auto flush = [&] {
    if (!nc) return;
    XT_.noalias() = coef_.head(nc).asDiagonal() * X_.leftCols(nc).transpose();
    if (kernels().gemm) {
      XX_.resize(n3, n3);
      kernels().gemm(0, n3, n3, nc, X_.data(), n3, XT_.data(), nc, XX_.data(), n3);
      S += XX_;
    } else {
      S.noalias() += X_.leftCols(nc) * XT_;
    }
    nc = 0;
  };
  auto outer = [&](double c, const Eigen::VectorXd& v) {
    const double big = v.cwiseAbs().maxCoeff();
    if (std::fabs(c) * big * big < kNone) return;
    if (nc == kCols) flush();
    X_.col(nc) = v;
    coef_[nc++] = c;
  };
  Eigen::VectorXd l(n3);
  for (int g = 0; g < n; ++g) {
    const double* p = xyz + 3 * g;
    const double f = w[g] * e[g];
    cells(p);
    if (!(P_[A] > 0)) continue;
    for (int k = 0; k < na_; ++k)
      for (int c = 0; c < 3; ++c) u_[3 * k + c] = d_[k] > 0 ? (p[c] - mol_.atoms[k].x[c]) / d_[k] : 0.0;
    m.setZero();
    la.setZero();
    double others = 0;  // 1 - q_A without the cancellation
    for (int i = 0; i < na_; ++i) if (i != A) others += P_[i] / sum_;
    for (int i = 0; i < na_; ++i) {
      const double q = P_[i] / sum_, ci = i == A ? others : -q;
      if (std::fabs(ci) < 1e-20) continue;
      l.setZero();
      for (int j = 0; j < na_; ++j) {
        if (j == i) continue;
        const double R = rij_[i * na_ + j], ri = 1 / R, a = aij_[i * na_ + j], mu = (d_[i] - d_[j]) * ri;
        double s1, s2;
        becke_dlns2(mu + a * (1 - mu * mu), s1, s2);
        const double n1 = 1 - 2 * a * mu;            // d nu/d mu
        const double v1 = s1 * n1, v2 = s2 * n1 * n1 - 2 * a * s1;  // by mu
        if (v1 == 0 && v2 == 0) continue;
        double t[3], mi[3], mj[3];
        for (int c = 0; c < 3; ++c) {
          t[c] = (mol_.atoms[i].x[c] - mol_.atoms[j].x[c]) * ri;
          mi[c] = -(u_[3 * i + c] + mu * t[c]) * ri;
          mj[c] = (u_[3 * j + c] + mu * t[c]) * ri;
          l[3 * i + c] += v1 * mi[c];
          l[3 * j + c] += v1 * mj[c];
        }
        // |mu|, |u| and |t| are at most 1, so |mi|, |mj| <= 2/R
        const double w1 = f * ci * v1, w2 = f * ci * v2, di = 1 / d_[i], dj = 1 / d_[j];
        if ((4 * std::fabs(w2) + 5 * std::fabs(w1)) * ri * ri + std::fabs(w1) * ri * std::max(di, dj) < kNone) continue;
        for (int d = 0; d < 3; ++d)
          for (int c = 0; c < 3; ++c) {
            const double cd = c == d ? 1.0 : 0.0, rr = mu * (cd - t[c] * t[d]) * ri * ri;
            const double ii = (cd - u_[3 * i + c] * u_[3 * i + d]) * di * ri - (mi[c] * t[d] + t[c] * mi[d]) * ri - rr;
            const double jj = -(cd - u_[3 * j + c] * u_[3 * j + d]) * dj * ri + (mj[c] * t[d] + t[c] * mj[d]) * ri - rr;
            const double ij = w2 * mi[c] * mj[d] + w1 * ((mi[c] * t[d] - t[c] * mj[d]) * ri + rr);
            S(3 * i + c, 3 * i + d) += w2 * mi[c] * mi[d] + w1 * ii;
            S(3 * j + c, 3 * j + d) += w2 * mj[c] * mj[d] + w1 * jj;
            S(3 * i + c, 3 * j + d) += ij;
            S(3 * j + d, 3 * i + c) += ij;
          }
      }
      m += q * l;
      if (i == A) la = l; else outer(-f * q, l);
    }
    // l_A l_A^T comes in with weight -q_A from the sum and +1 from L_x L_y;
    // with it, m m^T + (l_A - m)(l_A - m)^T is what is left.
    L = la - m;
    outer(f, m);
    outer(f, L);
    outer(-f * (1 - others), la);
    double at[3] = {0, 0, 0};
    for (int B = 0; B < na_; ++B)
      if (B != A) for (int c = 0; c < 3; ++c) {
        const double x = w[g] * L[3 * B + c];
        dw[g + static_cast<size_t>(n) * (3 * B + c)] = x;
        at[c] -= x;
      }
    for (int c = 0; c < 3; ++c) dw[g + static_cast<size_t>(n) * (3 * A + c)] = at[c];
  }
  flush();
  // The points go along with A: its derivatives follow from translation.
  for (int c = 0; c < 3; ++c) {
    S.col(3 * A + c).setZero();
    for (int B = 0; B < na_; ++B) if (B != A) S.col(3 * A + c) -= S.col(3 * B + c);
  }
  for (int c = 0; c < 3; ++c) {
    S.row(3 * A + c).setZero();
    for (int B = 0; B < na_; ++B) if (B != A) S.row(3 * A + c) -= S.row(3 * B + c);
  }
  Eigen::Map<Eigen::MatrixXd>(H, n3, n3) += S;
}

Grid make_grid(const Molecule& mol, int nrad, int nang, bool prune) {
  Timed tm("grid construction");
  const LebEntry* leb = nullptr;
  for (const auto& e : leb_registry)
    if (e.npts == nang) leb = &e;
  if (!leb) throw Error("no Lebedev grid with " + std::to_string(nang) + " points");
  const int na = static_cast<int>(mol.atoms.size());

  // Angular size by radial region, in units of the atom's Bragg radius, as a
  // fraction of nang rounded up to a tabulated Lebedev size (SG-1 style).
  // Full nang from half a Bragg radius out: the Bragg radii of Li, Na and Mg
  // reach the partner's core in a short ionic bond (LiF, NaF, MgO), and a
  // thinned grid there gave gradients off by 1e-4 to 5e-4 Eh/bohr (#568).
  struct Region { double rmax, frac; };
  static const Region regions[] = {{0.25, 0.05}, {0.5, 0.2}, {1e30, 1.0}};
  auto leb_for = [&](double r, double rbragg) {
    if (!prune) return leb;
    double frac = 1.0;
    for (const Region& g : regions)
      if (r < g.rmax * rbragg) { frac = g.frac; break; }
    for (const auto& e : leb_registry)
      if (e.npts >= frac * nang) return &e;
    return leb;
  };

  // One radial shell of one atom per task, joined in order: the grid does not
  // depend on the number of threads.
  std::vector<Grid> part(static_cast<size_t>(na) * nrad);
#pragma omp parallel
  {
    BeckePartition becke(mol);
#pragma omp for schedule(dynamic, 4)
    for (int task = 0; task < na * nrad; ++task) {
      const int A = task / nrad, ir = task % nrad + 1;
      Grid& g = part[task];
      const double xi = ta_xi(mol.atoms[A].basis_Z());
      const double rbragg = bragg(mol.atoms[A].basis_Z()) / 0.529177210903;
      const double th = ir * kPi / (nrad + 1), xr = std::cos(th);
      const double r = xi / std::log(2.0) * std::pow(1 + xr, 0.6) * std::log(2.0 / (1 - xr));
      const double drdx = xi / std::log(2.0) *
                          (0.6 * std::pow(1 + xr, -0.4) * std::log(2.0 / (1 - xr)) + std::pow(1 + xr, 0.6) / (1 - xr));
      const double wr = kPi / (nrad + 1) * std::sin(th) * std::sin(th) / std::sqrt(1 - xr * xr) * drdx * r * r;
      const LebEntry* la = leb_for(r, rbragg);
      for (int ia = 0; ia < la->npts; ++ia) {
        const double* p = la->data[ia];
        const double q[3] = {mol.atoms[A].x[0] + r * p[0], mol.atoms[A].x[1] + r * p[1], mol.atoms[A].x[2] + r * p[2]};
        const double w = 4 * kPi * wr * p[3] * becke.share(A, q);
        // One in twelve points has no weight to speak of (another atom's core,
        // the far tail); together they add less than 1e-11 to any integral.
        if (std::fabs(w) < 1e-15) continue;  // some Lebedev rules have negative weights
        g.x.push_back(q[0]); g.y.push_back(q[1]); g.z.push_back(q[2]); g.w.push_back(w); g.atom.push_back(A);
      }
    }
  }
  Grid g;
  for (const Grid& q : part) {
    g.x.insert(g.x.end(), q.x.begin(), q.x.end());
    g.y.insert(g.y.end(), q.y.begin(), q.y.end());
    g.z.insert(g.z.end(), q.z.begin(), q.z.end());
    g.w.insert(g.w.end(), q.w.begin(), q.w.end());
    g.atom.insert(g.atom.end(), q.atom.begin(), q.atom.end());
  }
  return g;
}

}  // namespace qm
