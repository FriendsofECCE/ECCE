// SPDX-License-Identifier: LGPL-3.0-or-later
#include "d4.hpp"
#include "data.hpp"

#include <cmath>
#include <map>
#include <tuple>
#ifdef _OPENMP
#include <omp.h>
#endif

namespace eccextb {
namespace {
#ifdef _OPENMP
int threads() { return omp_get_max_threads(); }
int thread() { return omp_get_thread_num(); }
#else
int threads() { return 1; }
int thread() { return 0; }
#endif

const double kA1 = 0.52, kA2 = 5.0, kS8 = 2.7, kS9 = 5.0;
const double kFrequency[23] = {1e-6, 0.05, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0,
                               1.2,  1.4,  1.6, 1.8, 2.0, 2.5, 3.0, 4.0, 5.0, 7.5, 10.0};

double casimirPolder(const std::vector<double>& a, const std::vector<double>& b) {
  double sum = 0;
  for (int w = 0; w + 1 < 23; ++w)
    sum += 0.5 * (kFrequency[w + 1] - kFrequency[w]) * (a[w] * b[w] + a[w + 1] * b[w + 1]);
  return 3 / std::acos(-1.0) * sum;
}

// The D4 coordination number's share of one pair, and its derivative by r.
std::pair<double, double> pairCount(const Element& a, const Element& b, double r) {
  const double rc = a.rCov + b.rCov, den = std::abs(a.en - b.en) + 19.08857;
  const double k = 4.10451 * std::exp(-den * den / 254.5553148552), x = 7.5 * (r / rc - 1);
  return {k * 0.5 * (1 + std::erf(-x)),
          -k * std::exp(-x * x) / std::sqrt(std::acos(-1.0)) * 7.5 / rc};
}

// The damped r^-6 and r^-8 terms of one pair without C6, and the derivative by r.
std::pair<double, double> damped(const Element& a, const Element& b, double r0, double r) {
  const double r2 = r * r, r6 = r2 * r2 * r2, r02 = r0 * r0, r06 = r02 * r02 * r02;
  const double k8 = kS8 * 3 * a.r4r2 * b.r4r2, d6 = 1 / (r6 + r06), d8 = 1 / (r6 * r2 + r06 * r02);
  return {d6 + k8 * d8, -(6 * d6 * d6 + 8 * k8 * r2 * d8 * d8) * r6 / r};
}
}  // namespace

std::pair<double, double> chargeScale(double hardness, double zeff, double qref, double q) {
  const double ga = 3, gc = 2 * hardness;
  const double num = zeff + qref, den = zeff + q;
  if (den <= 0) return {std::exp(ga), 0.0};
  const double inner = std::exp(gc * (1 - num / den));
  const double f = std::exp(ga * (1 - inner));
  return {f, -f * ga * inner * gc * num / (den * den)};
}

Dispersion::Dispersion(const Molecule& mol) : xyz_(mol.xyz) {
  const int n = mol.size();
  for (int z : mol.z) el_.push_back(findElement(z));
  const auto& e = el_;

  cn_ = Eigen::VectorXd::Zero(n);
  for (int a = 0; a < n; ++a)
    for (int b = 0; b < a; ++b) {
      const double c = pairCount(*e[a], *e[b], (mol.xyz.col(a) - mol.xyz.col(b)).norm()).first;
      cn_[a] += c;
      cn_[b] += c;
    }

  // References and their weights (Eq. 35): k(k+1)/2 Gaussians where k
  // references share the same rounded coordination number, the free atom
  // counting twice.
  std::map<std::pair<int, int>, int> kinds;  // element, reference
  std::vector<std::vector<double>> alpha;
  for (int a = 0; a < n; ++a) {
    hardness_.push_back(e[a]->hardness);
    zeff_.push_back(e[a]->z);
    std::map<int, int> same{{0, 1}};
    for (int r = 0; r < e[a]->nref; ++r) ++same[int(std::lround(e[a]->refCn[r]))];
    std::vector<double> w(e[a]->nref), dw(e[a]->nref);
    double norm = 0, dnorm = 0;
    for (int r = 0; r < e[a]->nref; ++r) {
      const int k = same[int(std::lround(e[a]->refCn[r]))];
      const double d = cn_[a] - e[a]->refCovCn[r];
      for (int j = 1; j <= k * (k + 1) / 2; ++j) {
        const double gauss = std::exp(-6 * j * d * d);
        w[r] += gauss;
        dw[r] -= 12 * j * d * gauss;
      }
      norm += w[r];
      dnorm += dw[r];
    }
    // Far above every reference all weights vanish: the largest one then counts.
    for (int r = 0; r < e[a]->nref; ++r) {
      const bool any = norm > 1e-300;
      const double x = any ? w[r] / norm : (r == e[a]->nref - 1 ? 1 : 0);
      const auto kind = kinds.emplace(std::make_pair(e[a]->z, r), int(alpha.size()));
      if (kind.second) alpha.push_back(referenceAlpha(*e[a], r));
      refs_.push_back({a, x, any ? (dw[r] - x * dnorm) / norm : 0, e[a]->refq[r], kind.first->second});
    }
  }

  const int nr = int(refs_.size()), nk = int(alpha.size());
  c6_.resize(nk, nk);
  for (int i = 0; i < nk; ++i)
    for (int j = 0; j <= i; ++j) c6_(i, j) = c6_(j, i) = casimirPolder(alpha[i], alpha[j]);
  // Three-body coefficients: every atom at charge zero.
  c6atoms_ = Eigen::MatrixXd::Zero(n, n);
  Eigen::VectorXd z0(nr);
  for (int i = 0; i < nr; ++i)
    z0[i] = chargeScale(hardness_[refs_[i].atom], zeff_[refs_[i].atom], refs_[i].qref, 0).first;
  m_ = Eigen::MatrixXd::Zero(nr, nr);
  for (int i = 0; i < nr; ++i)
    for (int j = 0; j < nr; ++j) {
      const int a = refs_[i].atom, b = refs_[j].atom;
      const double c = c6_(refs_[i].kind, refs_[j].kind) * refs_[i].weight * refs_[j].weight;
      c6atoms_(a, b) += c * z0[i] * z0[j];
      if (a != b) m_(i, j) = -c * damped(*e[a], *e[b], critical(a, b), (xyz_.col(a) - xyz_.col(b)).norm()).first;
    }
  e3_ = threeBody([](int, int, int, double, double, double, double) {});
}

double Dispersion::critical(int a, int b) const {
  return kA1 * std::sqrt(3 * el_[a]->r4r2 * el_[b]->r4r2) + kA2;
}

// Sum over triples; `each` gets the atoms a > b > c, the energy and its
// derivatives by the squared distances ab, ac, bc.
template <class F>
double Dispersion::threeBody(F&& each) const {
  const int n = int(el_.size());
  double e3 = 0;
#pragma omp parallel for schedule(dynamic) reduction(+ : e3)
  for (int a = 0; a < n; ++a)
    for (int b = 0; b < a; ++b) {
      const double ab = (xyz_.col(a) - xyz_.col(b)).squaredNorm();
      if (ab > 1600) continue;
      for (int c = 0; c < b; ++c) {
        const double ac = (xyz_.col(a) - xyz_.col(c)).squaredNorm();
        const double bc = (xyz_.col(b) - xyz_.col(c)).squaredNorm();
        if (ac > 1600 || bc > 1600) continue;
        const double c9 = std::sqrt(std::abs(c6atoms_(a, b) * c6atoms_(a, c) * c6atoms_(b, c)));
        const double r2 = ab * ac * bc, r = std::sqrt(r2);
        const double u = ab + bc - ac, v = ab + ac - bc, w = ac + bc - ab;
        const double angle = 0.375 * u * v * w / r2 + 1;
        const double far = 6 * std::pow(critical(a, b) * critical(a, c) * critical(b, c) / r, 16.0 / 3);
        const double damp = 1 / (1 + far), scale = kS9 * c9 * damp / (r2 * r);
        const double e = scale * angle;
        e3 += e;
        // Every factor but the angle depends on the product r2 alone.
        const double common = e * (damp * far * 8.0 / 3 - 1.5) - scale * (angle - 1);
        const double k = scale * 0.375 / r2;
        each(a, b, c, e, common / ab + k * (v * w + u * w - u * v),
             common / ac + k * (u * w + u * v - v * w), common / bc + k * (v * w + u * v - u * w));
      }
    }
  return e3;
}

void Dispersion::addGradient(const Eigen::VectorXd& q, Eigen::Matrix3Xd& g, bool twoBody) const {
  const int n = int(el_.size()), nr = int(refs_.size());
  Eigen::VectorXd z(nr), z0(nr), dcn = Eigen::VectorXd::Zero(n);
  for (int i = 0; i < nr; ++i) {
    const int a = refs_[i].atom;
    z[i] = chargeScale(hardness_[a], zeff_[a], refs_[i].qref, q[a]).first;
    z0[i] = chargeScale(hardness_[a], zeff_[a], refs_[i].qref, 0).first;
  }
  // C6 of two atoms with these charges, and its derivative by the first one's
  // coordination number; the same without charges.
  Eigen::MatrixXd c6 = Eigen::MatrixXd::Zero(n, n), dc6 = c6, dc60 = c6;
  for (int i = 0; i < nr; ++i)
    for (int j = 0; j < nr; ++j) {
      const Reference &s = refs_[i], &t = refs_[j];
      const double c = c6_(s.kind, t.kind) * t.weight;
      c6(s.atom, t.atom) += c * s.weight * z[i] * z[j];
      dc6(s.atom, t.atom) += c * s.dWeight * z[i] * z[j];
      dc60(s.atom, t.atom) += c * s.dWeight * z0[i] * z0[j];
    }
  Eigen::MatrixXd dr2 = Eigen::MatrixXd::Zero(n, n), byC6 = dr2;  // dE/d(r^2), dE/dC6; a > b
  std::vector<Eigen::MatrixXd> mine(threads(), dr2), mine6 = mine;
  threeBody([&](int a, int b, int c, double e, double ab, double ac, double bc) {
    Eigen::MatrixXd &d = mine[thread()], &k = mine6[thread()];
    d(a, b) += ab;
    d(a, c) += ac;
    d(b, c) += bc;
    k(a, b) += 0.5 * e / c6atoms_(a, b);
    k(a, c) += 0.5 * e / c6atoms_(a, c);
    k(b, c) += 0.5 * e / c6atoms_(b, c);
  });
  for (const auto& d : mine) dr2 += d;
  for (const auto& k : mine6) byC6 += k;
  for (int a = 0; a < n; ++a)
    for (int b = 0; b < a; ++b) {
      const double r = (xyz_.col(a) - xyz_.col(b)).norm();
      const auto [f, df] = damped(*el_[a], *el_[b], critical(a, b), r);
      if (twoBody) {
        dr2(a, b) -= c6(a, b) * df / (2 * r);
        dcn[a] -= f * dc6(a, b);
        dcn[b] -= f * dc6(b, a);
      }
      dcn[a] += byC6(a, b) * dc60(a, b);
      dcn[b] += byC6(a, b) * dc60(b, a);
    }
  for (int a = 0; a < n; ++a)
    for (int b = 0; b < a; ++b) {
      const Eigen::Vector3d d = xyz_.col(a) - xyz_.col(b);
      const double r = d.norm();
      const Eigen::Vector3d f =
          (2 * dr2(a, b) + pairCount(*el_[a], *el_[b], r).second * (dcn[a] + dcn[b]) / r) * d;
      g.col(a) += f;
      g.col(b) -= f;
    }
}

double Dispersion::pairEnergy(const Eigen::VectorXd& q, Eigen::VectorXd* dEdq) const {
  const int nr = int(refs_.size());
  Eigen::VectorXd z(nr), dz(nr);
  for (int i = 0; i < nr; ++i) {
    const int a = refs_[i].atom;
    std::tie(z[i], dz[i]) = chargeScale(hardness_[a], zeff_[a], refs_[i].qref, q[a]);
  }
  const Eigen::VectorXd v = m_ * z;
  if (dEdq)
    for (int i = 0; i < nr; ++i) (*dEdq)[refs_[i].atom] += v[i] * dz[i];
  return 0.5 * z.dot(v);
}
}  // namespace eccextb
