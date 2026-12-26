#include "cavity.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include "lebedev.hpp"

namespace qm {

namespace {

// Gaussian exponent of a surface charge: zeta = kZetaN / sqrt(area).  The
// Gaussian self-energy zeta*sqrt(2/pi) then equals the point-charge diagonal
// 1.07*sqrt(4 pi/area) of Klamt & Schuurmann (J. Chem. Soc. Perkin 2, 799,
// 1993) at 4.75; Scalmani & Frisch tabulate 4.8-4.9 for 110-590 points
// (value taken from memory, not re-checked against the paper).
constexpr double kZetaN = 4.84;
// Points whose exposed fraction is below this carry no charge.
constexpr double kMinExposure = 1e-8;
// Beyond this argument erf is 1 in double precision.
constexpr double kErfIsOne = 6.0;

// H += w T on the atom blocks of a function of R_a - R_b whose Hessian in the
// separation is T (row-major 3x3).
void add_pair(Mat& H, int a, int b, const double* T, double w) {
  if (a == b) return;
  for (int c1 = 0; c1 < 3; ++c1)
    for (int c2 = 0; c2 < 3; ++c2) {
      const double v = w * T[3 * c1 + c2];
      H(3 * a + c1, 3 * a + c2) += v;
      H(3 * b + c1, 3 * b + c2) += v;
      H(3 * a + c1, 3 * b + c2) -= v;
      H(3 * b + c1, 3 * a + c2) -= v;
    }
}

// One smoothed step of a point's switching function: the step of sphere j at
// distance r along e, with its first and second radial derivatives.
struct Step {
  int j;
  double s, ds, d2s, r, e[3];
};

// The steps of point p (on atom ik) whose derivative is not negligible.
void switch_steps(const std::array<double, 3>& p, int ik, double zeta, const Molecule& mol, const std::vector<double>& R,
                  std::vector<Step>& out) {
  out.clear();
  for (int j = 0; j < static_cast<int>(mol.atoms.size()); ++j) {
    if (j == ik) continue;
    Step t;
    t.j = j;
    double r2 = 0;
    for (int c = 0; c < 3; ++c) { t.e[c] = p[c] - mol.atoms[j].x[c]; r2 += t.e[c] * t.e[c]; }
    t.r = std::sqrt(r2);
    for (int c = 0; c < 3; ++c) t.e[c] /= t.r;
    const double x = zeta * (t.r - R[j]);
    t.s = 0.5 * (1.0 + std::erf(x));
    t.ds = zeta / std::sqrt(kPi) * std::exp(-x * x);
    t.d2s = -2.0 * zeta * x * t.ds;
    if (t.ds > 1e-15 * zeta) out.push_back(t);
  }
}

// First and second derivatives of the switching function F (product of the
// steps) over the atoms {ik, steps...}, local index 0 = ik.
void switch_derivatives(double F, const std::vector<Step>& st, Vec& g, Mat& h) {
  const int m = static_cast<int>(st.size()), L = 3 * (m + 1);
  g = Vec::Zero(L);
  h = Mat::Zero(L, L);
  for (int u = 0; u < m; ++u) {
    const Step& a = st[u];
    for (int c = 0; c < 3; ++c) {
      const double v = F / a.s * a.ds * a.e[c];
      g(c) += v;
      g(3 * (u + 1) + c) -= v;
    }
    for (int w = 0; w < m; ++w) {
      const Step& b = st[w];
      for (int c1 = 0; c1 < 3; ++c1)
        for (int c2 = 0; c2 < 3; ++c2) {
          double T;
          if (u == w)
            T = F / a.s * (a.d2s * a.e[c1] * a.e[c2] + a.ds / a.r * ((c1 == c2 ? 1.0 : 0.0) - a.e[c1] * a.e[c2]));
          else
            T = F / (a.s * b.s) * a.ds * b.ds * a.e[c1] * b.e[c2];
          h(c1, c2) += T;
          h(c1, 3 * (w + 1) + c2) -= T;
          h(3 * (u + 1) + c1, c2) -= T;
          h(3 * (u + 1) + c1, 3 * (w + 1) + c2) += T;
        }
    }
  }
}

// erf(z r)/r and its first two radial derivatives.
void coulomb_gauss(double z, double r, double& S, double& S1, double& S2) {
  const double g = 2.0 * z / std::sqrt(kPi) * std::exp(-z * z * r * r), e = std::erf(z * r);
  S = e / r;
  S1 = g / r - e / (r * r);
  S2 = -2.0 * z * z * g - 2.0 * g / (r * r) + 2.0 * e / (r * r * r);
}

// The Cholesky factor in place, in the lower triangle, on all threads (Eigen's
// own uses one); false if M is not positive definite.
bool cholesky(Mat& M) {
  const int n = static_cast<int>(M.rows()), size = 96;
  for (int at = 0; at < n; at += size) {
    const int b = std::min(size, n - at), below = at + b, left = (n - below + size - 1) / size;
    const Eigen::LLT<Mat> head(M.block(at, at, b, b));
    if (head.info() != Eigen::Success) return false;
    M.block(at, at, b, b) = head.matrixL();
#pragma omp parallel
    {
#pragma omp for schedule(static)
      for (int i = 0; i < left; ++i) {
        const int row = below + i * size, rows = std::min(size, n - row);
        Mat part = M.block(row, at, rows, b).transpose();
        head.matrixL().solveInPlace(part);
        M.block(row, at, rows, b) = part.transpose();
      }
#pragma omp for schedule(dynamic, 1)
      for (int j = 0; j < left; ++j) {
        const int col = below + j * size, cols = std::min(size, n - col);
        M.block(col, col, n - col, cols).noalias() -= M.block(col, at, n - col, b) * M.block(col, at, cols, b).transpose();
      }
    }
  }
  return true;
}

}  // namespace

bool solvent_epsilon(const std::string& name, double& eps) {
  struct E { const char* n; double e; };
  // Static dielectric constants at 298 K, from the Minnesota Solvent
  // Descriptor Database (Winget, Dolney, Giesen, Cramer, Truhlar; 2010 and
  // 2021 updates), which lists water as 78.355.
  static const E t[] = {{"water", 78.3553},   {"methanol", 32.613},  {"ethanol", 24.852},
                        {"acetonitrile", 35.688}, {"dmso", 46.826}, {"chloroform", 4.7113},
                        {"toluene", 2.3741},  {"hexane", 1.8819}};
  std::string l;
  for (char c : name) l += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  for (const E& e : t)
    if (l == e.n) { eps = e.e; return true; }
  return false;
}

std::string solvent_names() { return "water, methanol, ethanol, acetonitrile, dmso, chloroform, toluene, hexane"; }

double cavity_radius(int Z) {
  // Bondi (J. Phys. Chem. 68, 441 (1964)) and Mantina et al. (J. Phys. Chem. A
  // 113, 5806 (2009)); H = 1.10 and the values for Z <= 35 are the radii ORCA
  // 6.1.1 prints for CPCM divided by its 1.2 scaling.
  static const double r[] = {0,    1.10, 1.40, 1.82, 1.53, 1.92, 1.70, 1.55, 1.52, 1.47, 1.54,   // H-Ne
                             2.27, 1.73, 1.84, 2.10, 1.80, 1.80, 1.75, 1.88, 2.75, 2.31,          // Na-Ca
                             0,0,0,0,0,0,0,0,0,0,                                                  // Sc-Zn
                             1.87, 2.11, 1.85, 1.90, 1.85, 2.02,                                   // Ga-Kr
                             3.03, 2.49,                                                           // Rb, Sr
                             0,0,0,0,0,0,0,0,0,0,                                                  // Y-Cd
                             1.93, 2.17, 2.06, 2.06, 1.98, 2.16, 3.43, 2.68,                       // In-Ba
                             0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,                      // La-Hg
                             1.96, 2.02, 2.07, 1.97, 2.02, 2.20};                                  // Tl-Rn
  if (Z >= 1 && Z < static_cast<int>(sizeof(r) / sizeof(r[0])) && r[Z] > 0) return r[Z];
  throw Error(std::string("no solvent cavity radius for element ") + element_symbol(Z) + ": a solvent is not available with d- and f-block elements");
}

std::vector<int> even_points(const Molecule& mol, int carbon_points) {
  std::vector<int> out;
  for (const Atom& a : mol.atoms) {
    const double r = cavity_radius(a.Z) / cavity_radius(6), wanted = carbon_points * r * r;
    int best = 0;
    for (const LebEntry& e : lebedev_table()) {
      if (e.npts == 74 || e.npts == 230 || e.npts == 266) continue;  // some weights are negative
      if (!best || std::fabs(std::log(e.npts / wanted)) < std::fabs(std::log(best / wanted))) best = e.npts;
    }
    out.push_back(best);
  }
  return out;
}

Cpcm::Cpcm(const Molecule& mol, double eps, double radius_scale, int nang)
    : Cpcm(mol, eps, radius_scale, std::vector<int>(mol.atoms.size(), nang)) {}

Cpcm::Cpcm(const Molecule& mol, double eps, double radius_scale, const std::vector<int>& nang) {
  if (eps < 1.0) throw Error("the dielectric constant must be at least 1");
  f_ = (eps - 1.0) / eps;  // CPCM; (eps-1)/(eps+1/2) is COSMO's, no better here
  const int na = static_cast<int>(mol.atoms.size());
  std::vector<double> R(na);
  for (int i = 0; i < na; ++i) R[i] = radius_scale * cavity_radius(mol.atoms[i].Z) * kAngstromToBohr;
  R_ = R;
  for (int i = 0; i < na; ++i)
    for (const auto& q : lebedev_rule(nang[i])) {
      std::array<double, 3> p;
      for (int c = 0; c < 3; ++c) p[c] = mol.atoms[i].x[c] + R[i] * q[c];
      const double area = 4.0 * kPi * R[i] * R[i] * q[3];
      const double zeta = kZetaN / std::sqrt(area);
      // Gaussian-smoothed step at every other sphere's surface; the width is
      // that of the surface charge itself.
      double F = 1.0;
      for (int j = 0; j < na && F >= kMinExposure; ++j) {
        if (j == i) continue;
        const double dx = p[0] - mol.atoms[j].x[0], dy = p[1] - mol.atoms[j].x[1], dz = p[2] - mol.atoms[j].x[2];
        F *= 0.5 * (1.0 + std::erf(zeta * (std::sqrt(dx * dx + dy * dy + dz * dz) - R[j])));
      }
      if (F < kMinExposure) continue;
      pos_.push_back(p);
      atom_.push_back(i);
      zeta_.push_back(zeta);
      F_.push_back(F);
    }
  // Charge-charge Coulomb matrix of unit-normalised Gaussians with the diagonal
  // divided by F, scaled by F^1/2 on both sides: the Gram matrix of the charges
  // plus a positive diagonal, hence positive definite.
  const int n = size();
  Mat M(n, n);
#pragma omp parallel for schedule(dynamic, 16)
  for (int l = 0; l < n; ++l) {  // by columns, below the diagonal only
    M(l, l) = zeta_[l] * std::sqrt(2.0 / kPi);
    for (int k = l + 1; k < n; ++k) {
      const double dx = pos_[k][0] - pos_[l][0], dy = pos_[k][1] - pos_[l][1], dz = pos_[k][2] - pos_[l][2];
      const double r = std::sqrt(dx * dx + dy * dy + dz * dz);
      const double x = r * zeta_[k] * zeta_[l] / std::sqrt(zeta_[k] * zeta_[k] + zeta_[l] * zeta_[l]);
      M(k, l) = (x > kErfIsOne ? 1.0 : std::erf(x)) / r * std::sqrt(F_[k] * F_[l]);
    }
  }
  if (!cholesky(M)) throw Error("the solvent cavity has no surface charges: two atoms coincide");
  L_ = std::move(M);
}

Vec Cpcm::nuclear_potential(const Molecule& mol) const {
  Vec v = Vec::Zero(size());
  for (int k = 0; k < size(); ++k)
    for (const Atom& a : mol.atoms) {
      const double dx = pos_[k][0] - a.x[0], dy = pos_[k][1] - a.x[1], dz = pos_[k][2] - a.x[2];
      v(k) += a.nuclear_charge() / std::sqrt(dx * dx + dy * dy + dz * dz);
    }
  return v;
}

Vec Cpcm::charges(const Vec& V) const { return solve(-f_ * V); }

void Cpcm::add_gradient(const Molecule& mol, const Vec& q, std::vector<double>& g) const {
  const int na = static_cast<int>(mol.atoms.size());
  for (int k = 0; k < size(); ++k) {
    const int ik = atom_[k];
    for (int a = 0; a < na; ++a) {
      double d[3], r2 = 0;
      for (int c = 0; c < 3; ++c) { d[c] = pos_[k][c] - mol.atoms[a].x[c]; r2 += d[c] * d[c]; }
      const double s = q(k) * mol.atoms[a].nuclear_charge() / (r2 * std::sqrt(r2));
      for (int c = 0; c < 3; ++c) { g[3 * a + c] += s * d[c]; g[3 * ik + c] -= s * d[c]; }
    }
  }
  add_surface_gradient(mol, q, g);
}

void Cpcm::add_surface_gradient(const Molecule& mol, const Vec& q, std::vector<double>& g) const {
  if (f_ == 0) return;  // no charges
  const int n = size();
#pragma omp parallel
  {
    std::vector<double> own(g.size(), 0.0);
    std::vector<Step> steps;
#pragma omp for schedule(dynamic, 16)
    for (int k = 0; k < n; ++k) {
      const int ik = atom_[k];
      // d A_kk = -zeta sqrt(2/pi) dF / F^2; F = product of the steps of the other spheres.
      const double pref = q(k) * q(k) / (2.0 * f_) * (-zeta_[k] * std::sqrt(2.0 / kPi) / F_[k]);
      switch_steps(pos_[k], ik, zeta_[k], mol, R_, steps);
      for (const Step& t : steps)
        for (int c = 0; c < 3; ++c) {
          const double w = pref * t.ds / t.s * t.e[c];
          own[3 * t.j + c] -= w;
          own[3 * ik + c] += w;
        }
      for (int l = 0; l < k; ++l) {
        if (atom_[l] == ik) continue;
        double d[3], r2 = 0;
        for (int c = 0; c < 3; ++c) { d[c] = pos_[k][c] - pos_[l][c]; r2 += d[c] * d[c]; }
        const double r = std::sqrt(r2);
        const double z = zeta_[k] * zeta_[l] / std::sqrt(zeta_[k] * zeta_[k] + zeta_[l] * zeta_[l]);
        const double dA = z * r > kErfIsOne ? -1.0 / r2
                                            : 2.0 * z / std::sqrt(kPi) * std::exp(-z * z * r2) / r - std::erf(z * r) / r2;
        const double w = q(k) * q(l) / f_ * dA / r;
        for (int c = 0; c < 3; ++c) {
          own[3 * ik + c] += w * d[c];
          own[3 * atom_[l] + c] -= w * d[c];
        }
      }
    }
#pragma omp critical
    for (size_t i = 0; i < g.size(); ++i) g[i] += own[i];
  }
}

Mat Cpcm::solve(const Mat& Y) const {
  const Vec s = Eigen::Map<const Vec>(F_.data(), size()).cwiseSqrt();
  Mat Z = s.asDiagonal() * Y;
  L_.triangularView<Eigen::Lower>().solveInPlace(Z);
  L_.transpose().triangularView<Eigen::Upper>().solveInPlace(Z);
  return s.asDiagonal() * Z;
}

// E_pol = q.V/2 with A q = -f V; at fixed electrons its second derivative is
// q.V'' + q.A''.q/(2f) - u'.A^-1.u/f with u = f V' + A' q.  The last term
// needs the electronic V' too, so it is assembled by the caller from
// first_derivatives().
void Cpcm::add_hessian(const Molecule& mol, const Vec& q, Mat& H) const {
  const int n = size(), na = static_cast<int>(mol.atoms.size());
  const double c0 = std::sqrt(2.0 / kPi);
#pragma omp parallel
  {
    Mat h = Mat::Zero(H.rows(), H.cols());
    std::vector<Step> st;
    Vec gf;
    Mat hf;
#pragma omp for schedule(dynamic, 16)
    for (int k = 0; k < n; ++k) {
      const int ik = atom_[k];
      for (int a = 0; a < na; ++a) {
        if (a == ik) continue;
        double d[3], r2 = 0, T[9];
        for (int c = 0; c < 3; ++c) { d[c] = pos_[k][c] - mol.atoms[a].x[c]; r2 += d[c] * d[c]; }
        const double r = std::sqrt(r2), Z = mol.atoms[a].nuclear_charge();
        for (int c1 = 0; c1 < 3; ++c1)
          for (int c2 = 0; c2 < 3; ++c2) T[3 * c1 + c2] = Z * (3 * d[c1] * d[c2] - (c1 == c2 ? r2 : 0.0)) / (r2 * r2 * r);
        add_pair(h, ik, a, T, q(k));
      }
      // diagonal A_kk = zeta_k sqrt(2/pi) / F_k
      switch_steps(pos_[k], ik, zeta_[k], mol, R_, st);
      if (!st.empty()) {
        const double F = F_[k];
        switch_derivatives(F, st, gf, hf);
        const Mat d2 = (-hf / (F * F) + 2.0 * gf * gf.transpose() / (F * F * F)) * (q(k) * q(k) / (2.0 * f_) * zeta_[k] * c0);
        const int L = static_cast<int>(st.size()) + 1;
        auto atom = [&](int u) { return u == 0 ? ik : st[u - 1].j; };
        for (int u = 0; u < L; ++u)
          for (int w = 0; w < L; ++w) h.block<3, 3>(3 * atom(u), 3 * atom(w)) += d2.block<3, 3>(3 * u, 3 * w);
      }
      for (int l = 0; l < k; ++l) {
        const int il = atom_[l];
        if (il == ik) continue;
        double d[3], r2 = 0, T[9], S, S1, S2;
        for (int c = 0; c < 3; ++c) { d[c] = pos_[k][c] - pos_[l][c]; r2 += d[c] * d[c]; }
        const double r = std::sqrt(r2);
        coulomb_gauss(zeta_[k] * zeta_[l] / std::sqrt(zeta_[k] * zeta_[k] + zeta_[l] * zeta_[l]), r, S, S1, S2);
        for (int c1 = 0; c1 < 3; ++c1)
          for (int c2 = 0; c2 < 3; ++c2) {
            const double ee = d[c1] * d[c2] / r2;
            T[3 * c1 + c2] = S2 * ee + S1 / r * ((c1 == c2 ? 1.0 : 0.0) - ee);
          }
        add_pair(h, ik, il, T, q(k) * q(l) / f_);
      }
    }
#pragma omp critical
    H += h;
  }
}

Mat Cpcm::first_derivatives(const Molecule& mol, const Vec& q) const {
  const int n = size(), na = static_cast<int>(mol.atoms.size());
  const double c0 = std::sqrt(2.0 / kPi);
  Mat U = Mat::Zero(n, 3 * na);
#pragma omp parallel
  {
    std::vector<Step> st;
    Vec gf;
    Mat hf;
#pragma omp for schedule(dynamic, 16)
    for (int k = 0; k < n; ++k) {
      const int ik = atom_[k];
      for (int a = 0; a < na; ++a) {
        if (a == ik) continue;
        double d[3], r2 = 0;
        for (int c = 0; c < 3; ++c) { d[c] = pos_[k][c] - mol.atoms[a].x[c]; r2 += d[c] * d[c]; }
        const double s = f_ * mol.atoms[a].nuclear_charge() / (r2 * std::sqrt(r2));
        for (int c = 0; c < 3; ++c) { U(k, 3 * a + c) += s * d[c]; U(k, 3 * ik + c) -= s * d[c]; }
      }
      switch_steps(pos_[k], ik, zeta_[k], mol, R_, st);
      if (!st.empty()) {
        switch_derivatives(F_[k], st, gf, hf);
        const double w = -zeta_[k] * c0 / (F_[k] * F_[k]) * q(k);
        for (int u = 0; u <= static_cast<int>(st.size()); ++u)
          for (int c = 0; c < 3; ++c) U(k, 3 * (u == 0 ? ik : st[u - 1].j) + c) += w * gf(3 * u + c);
      }
      for (int l = 0; l < n; ++l) {
        const int il = atom_[l];
        if (il == ik) continue;
        double d[3], r2 = 0, S, S1, S2;
        for (int c = 0; c < 3; ++c) { d[c] = pos_[k][c] - pos_[l][c]; r2 += d[c] * d[c]; }
        const double r = std::sqrt(r2);
        coulomb_gauss(zeta_[k] * zeta_[l] / std::sqrt(zeta_[k] * zeta_[k] + zeta_[l] * zeta_[l]), r, S, S1, S2);
        for (int c = 0; c < 3; ++c) {
          const double v = S1 * d[c] / r * q(l);
          U(k, 3 * ik + c) += v;
          U(k, 3 * il + c) -= v;
        }
      }
    }
  }
  return U;
}

}  // namespace qm
