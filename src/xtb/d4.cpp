#include "d4.hpp"
#include "data.hpp"

#include <cmath>
#include <map>
#include <tuple>

namespace eccextb {
namespace {
const double kA1 = 0.52, kA2 = 5.0, kS8 = 2.7, kS9 = 5.0;
const double kFrequency[23] = {1e-6, 0.05, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0,
                               1.2,  1.4,  1.6, 1.8, 2.0, 2.5, 3.0, 4.0, 5.0, 7.5, 10.0};

double casimirPolder(const std::vector<double>& a, const std::vector<double>& b) {
  double sum = 0;
  for (int w = 0; w + 1 < 23; ++w)
    sum += 0.5 * (kFrequency[w + 1] - kFrequency[w]) * (a[w] * b[w] + a[w + 1] * b[w + 1]);
  return 3 / std::acos(-1.0) * sum;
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

Dispersion::Dispersion(const Molecule& mol) {
  const int n = mol.size();
  std::vector<const Element*> e(n);
  for (int a = 0; a < n; ++a) e[a] = findElement(mol.z[a]);

  cn_ = Eigen::VectorXd::Zero(n);
  for (int a = 0; a < n; ++a)
    for (int b = 0; b < a; ++b) {
      const double r = (mol.xyz.col(a) - mol.xyz.col(b)).norm(), rc = e[a]->rCov + e[b]->rCov;
      const double den = std::abs(e[a]->en - e[b]->en) + 19.08857;
      const double c = 4.10451 * std::exp(-den * den / 254.5553148552) * 0.5 *
                       (1 + std::erf(-7.5 * (r / rc - 1)));
      cn_[a] += c;
      cn_[b] += c;
    }

  // References and their weights (Eq. 35): k(k+1)/2 Gaussians where k
  // references share the same rounded coordination number, the free atom
  // counting twice.
  std::vector<std::pair<int, int>> which;  // element, reference
  for (int a = 0; a < n; ++a) {
    hardness_.push_back(e[a]->hardness);
    zeff_.push_back(e[a]->z);
    std::map<int, int> same{{0, 1}};
    for (int r = 0; r < e[a]->nref; ++r) ++same[int(std::lround(e[a]->refCn[r]))];
    std::vector<double> w(e[a]->nref);
    double norm = 0;
    for (int r = 0; r < e[a]->nref; ++r) {
      const int k = same[int(std::lround(e[a]->refCn[r]))];
      const double d = cn_[a] - e[a]->refCovCn[r];
      for (int j = 1; j <= k * (k + 1) / 2; ++j) w[r] += std::exp(-6 * j * d * d);
      norm += w[r];
    }
    // Far above every reference all weights vanish: the largest one then counts.
    for (int r = 0; r < e[a]->nref; ++r) {
      const double x = norm > 1e-300 ? w[r] / norm : (r == e[a]->nref - 1 ? 1 : 0);
      refs_.push_back({a, x, e[a]->refq[r]});
      which.push_back({e[a]->z, r});
    }
  }

  std::map<std::pair<int, int>, std::vector<double>> alpha;
  for (const auto& w : which)
    if (!alpha.count(w)) alpha[w] = referenceAlpha(*findElement(w.first), w.second);
  std::map<std::pair<std::pair<int, int>, std::pair<int, int>>, double> c6;
  const int nr = int(refs_.size());
  m_ = Eigen::MatrixXd::Zero(nr, nr);
  Eigen::MatrixXd c6atoms = Eigen::MatrixXd::Zero(n, n);
  const auto critical = [&](int a, int b) {
    return kA1 * std::sqrt(3 * e[a]->r4r2 * e[b]->r4r2) + kA2;
  };
  for (int i = 0; i < nr; ++i)
    for (int j = 0; j < nr; ++j) {
      const auto key = std::make_pair(which[i], which[j]);
      auto it = c6.find(key);
      if (it == c6.end())
        it = c6.emplace(key, casimirPolder(alpha[which[i]], alpha[which[j]])).first;
      const int a = refs_[i].atom, b = refs_[j].atom;
      const double weight = refs_[i].weight * refs_[j].weight;
      // Three-body coefficients: every atom at charge zero.
      c6atoms(a, b) += it->second * weight *
                       chargeScale(hardness_[a], zeff_[a], refs_[i].qref, 0).first *
                       chargeScale(hardness_[b], zeff_[b], refs_[j].qref, 0).first;
      if (a == b) continue;
      const double r2 = (mol.xyz.col(a) - mol.xyz.col(b)).squaredNorm(), r6 = r2 * r2 * r2;
      const double r0 = critical(a, b), r06 = std::pow(r0, 6);
      m_(i, j) = -it->second * weight *
                 (1 / (r6 + r06) + kS8 * 3 * e[a]->r4r2 * e[b]->r4r2 / (r6 * r2 + r06 * r0 * r0));
    }

  double e3 = 0;
#pragma omp parallel for schedule(dynamic) reduction(+ : e3)
  for (int a = 0; a < n; ++a)
    for (int b = 0; b < a; ++b) {
      const double ab = (mol.xyz.col(a) - mol.xyz.col(b)).squaredNorm();
      if (ab > 1600) continue;
      for (int c = 0; c < b; ++c) {
        const double ac = (mol.xyz.col(a) - mol.xyz.col(c)).squaredNorm();
        const double bc = (mol.xyz.col(b) - mol.xyz.col(c)).squaredNorm();
        if (ac > 1600 || bc > 1600) continue;
        const double c9 = std::sqrt(std::abs(c6atoms(a, b) * c6atoms(a, c) * c6atoms(b, c)));
        const double r2 = ab * ac * bc, r = std::sqrt(r2);
        const double angle = 0.375 * (ab + bc - ac) * (ab + ac - bc) * (ac + bc - ab) / r2 + 1;
        const double damp =
            1 / (1 + 6 * std::pow(critical(a, b) * critical(a, c) * critical(b, c) / r, 16.0 / 3));
        e3 += kS9 * c9 * angle * damp / (r2 * r);
      }
    }
  e3_ = e3;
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
