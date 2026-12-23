#include "hamiltonian.hpp"

#include <algorithm>
#include <cmath>
#ifdef _OPENMP
#include <omp.h>
#endif

namespace pw {
namespace {

constexpr double kStep = 0.02;   // 1/bohr; interpolation error below 1e-10 for projectors within 4 bohr

bool insideParallel() {
#ifdef _OPENMP
  return omp_in_parallel() != 0;
#else
  return true;
#endif
}

// exp(-i (k+G) r)
Eigen::VectorXcd phases(const PlaneWaves& w, const Vector3d& r) {
  Eigen::VectorXcd p(static_cast<Eigen::Index>(w.size()));
  for (Eigen::Index i = 0; i < p.size(); ++i) p[i] = std::polar(1.0, -w.q[i].dot(r));
  return p;
}

}  // namespace

double Crystal::electrons() const {
  double n = 0;
  for (const Atom& a : atoms) n += species[a.species].pseudo.zValence;
  return n;
}

RadialTable::RadialTable(const std::function<double(double)>& f, double qmax) : y_(static_cast<std::size_t>(qmax / kStep) + 8) {
#pragma omp parallel for schedule(static)
  for (std::ptrdiff_t i = 0; i < static_cast<std::ptrdiff_t>(y_.size()); ++i) y_[i] = f(kStep * static_cast<double>(i));
}

double RadialTable::operator()(double q) const {
  const double x = q / kStep;
  const std::ptrdiff_t first = std::max<std::ptrdiff_t>(0, static_cast<std::ptrdiff_t>(x) - 2);
  if (first + 6 > static_cast<std::ptrdiff_t>(y_.size())) throw Error("internal: radial table too short");
  double sum = 0;
  for (int i = 0; i < 6; ++i) {
    double w = 1;
    for (int j = 0; j < 6; ++j)
      if (j != i) w *= (x - static_cast<double>(first + j)) / (i - j);
    sum += w * y_[first + i];
  }
  return sum;
}

std::vector<SpeciesTables> tabulate(const Crystal& crystal, double qmax) {
  std::vector<SpeciesTables> out;
  for (const Species& s : crystal.species) {
    SpeciesTables t;
    for (std::size_t i = 0; i < s.pseudo.projectors.size(); ++i)
      t.projectors.emplace_back([&](double q) { return s.form->projector(i, q); }, qmax);
    for (std::size_t i = 0; i < s.pseudo.orbitals.size(); ++i)
      t.orbitals.emplace_back([&](double q) { return s.form->orbital(i, q); }, qmax);
    out.push_back(std::move(t));
  }
  return out;
}

double realHarmonic(int l, int m, const Vector3d& q) {
  const double n = q.norm();
  if (l == 0) return std::sqrt(1 / (4 * kPi));
  if (n < 1e-10) return 0;   // the radial part vanishes there
  const double x = q[0] / n, y = q[1] / n, z = q[2] / n;
  if (l == 1) return std::sqrt(3 / (4 * kPi)) * (m == 0 ? z : m == 1 ? x : y);
  if (l == 2) {
    const double c = std::sqrt(15 / (4 * kPi));
    switch (m) {
      case 0: return std::sqrt(5 / (16 * kPi)) * (3 * z * z - 1);
      case 1: return c * x * z;
      case 2: return c * y * z;
      case 3: return c * (x * x - y * y) / 2;
      default: return c * x * y;
    }
  }
  if (l == 3) {
    switch (m) {
      case 0: return std::sqrt(7 / (16 * kPi)) * z * (5 * z * z - 3);
      case 1: return std::sqrt(21 / (32 * kPi)) * x * (5 * z * z - 1);
      case 2: return std::sqrt(21 / (32 * kPi)) * y * (5 * z * z - 1);
      case 3: return std::sqrt(105 / (16 * kPi)) * z * (x * x - y * y);
      case 4: return std::sqrt(105 / (4 * kPi)) * x * y * z;
      case 5: return std::sqrt(35 / (32 * kPi)) * x * (x * x - 3 * y * y);
      default: return std::sqrt(35 / (32 * kPi)) * y * (3 * x * x - y * y);
    }
  }
  throw Error("projectors above f are not supported");
}

Hamiltonian::Hamiltonian(const Crystal& crystal, const std::vector<SpeciesTables>& tables, const Fft& fft, PlaneWaves waves)
    : fft_(fft), waves_(std::move(waves)), volume_(crystal.cell.volume), kinetic_(waves_.q2 / 2) {
  const Eigen::Index n = static_cast<Eigen::Index>(waves_.size());
  Eigen::Index total = 0;
  for (const Atom& a : crystal.atoms)
    for (const Projector& p : crystal.species[a.species].pseudo.projectors) total += 2 * p.l + 1;
  beta_.resize(n, total);
  d_ = Eigen::MatrixXd::Zero(total, total);
  Eigen::Index column = 0;
  for (const Atom& a : crystal.atoms) {
    const Pseudopotential& pp = crystal.species[a.species].pseudo;
    const Eigen::VectorXcd phase = phases(waves_, a.r);
    std::vector<Eigen::Index> first;
    for (std::size_t i = 0; i < pp.projectors.size(); ++i) {
      const int l = pp.projectors[i].l;
      first.push_back(column);
      for (Eigen::Index g = 0; g < n; ++g) {
        const cplx radial = tables[a.species].projectors[i](std::sqrt(waves_.q2[g])) * phase[g];
        for (int m = 0; m <= 2 * l; ++m) beta_(g, column + m) = radial * realHarmonic(l, m, waves_.q[g]);
      }
      column += 2 * l + 1;
      for (std::size_t j = 0; j <= i; ++j)
        if (pp.projectors[j].l == l)
          for (int m = 0; m <= 2 * l; ++m)
            d_(first[i] + m, first[j] + m) = d_(first[j] + m, first[i] + m) = pp.dij(i, j) / volume_;
    }
  }
  for (std::size_t a = 0; a < crystal.atoms.size(); ++a)
    for (const Projector& p : crystal.species[crystal.atoms[a].species].pseudo.projectors) owner_.insert(owner_.end(), 2 * p.l + 1, a);
  nonlocalDiagonal_ = Eigen::VectorXd::Zero(n);
  if (total) nonlocalDiagonal_ = (beta_ * d_).cwiseProduct(beta_.conjugate()).rowwise().sum().real();
}

void Hamiltonian::setPotential(const Eigen::VectorXd& v) {
  v_ = &v;
  mean_ = v.mean();
}

Eigen::MatrixXcd Hamiltonian::apply(const Eigen::MatrixXcd& psi) const {
  Eigen::MatrixXcd out = kinetic_.asDiagonal() * psi;
  const Eigen::Index n = psi.rows();
#pragma omp parallel if (!insideParallel())
  {
    Eigen::VectorXcd work(static_cast<Eigen::Index>(fft_.size()));
#pragma omp for schedule(static)
    for (Eigen::Index b = 0; b < psi.cols(); ++b) {
      work.setZero();
      for (Eigen::Index g = 0; g < n; ++g) work[static_cast<Eigen::Index>(waves_.grid[g])] = psi(g, b);
      fft_.toReal(work.data(), &waves_.reach);
      work.array() *= v_->array();
      fft_.toReciprocal(work.data(), &waves_.reach);
      for (Eigen::Index g = 0; g < n; ++g) out(g, b) += work[static_cast<Eigen::Index>(waves_.grid[g])];
    }
  }
  if (beta_.cols()) {
    const Eigen::MatrixXcd overlap = beta_.adjoint() * psi;
    const Eigen::MatrixXcd scaled = d_ * overlap;
    out.noalias() += beta_ * scaled;
  }
  return out;
}

void Hamiltonian::addDensity(const Eigen::MatrixXcd& psi, const Eigen::VectorXd& weights, Eigen::VectorXd& rho) const {
#pragma omp parallel if (!insideParallel())
  {
    Eigen::VectorXcd work(static_cast<Eigen::Index>(fft_.size()));
    Eigen::VectorXd sum = Eigen::VectorXd::Zero(work.size());
#pragma omp for schedule(static) nowait
    for (Eigen::Index b = 0; b < psi.cols(); ++b) {
      work.setZero();
      for (Eigen::Index g = 0; g < psi.rows(); ++g) work[static_cast<Eigen::Index>(waves_.grid[g])] = psi(g, b);
      fft_.toReal(work.data(), &waves_.reach);
      sum += weights[b] * work.cwiseAbs2();
    }
#pragma omp critical(pw_density)
    rho += sum / volume_;
  }
}

double Hamiltonian::kineticEnergy(const Eigen::MatrixXcd& psi, const Eigen::VectorXd& weights) const {
  return (kinetic_.transpose() * psi.cwiseAbs2()).dot(weights);
}

double Hamiltonian::nonlocalEnergy(const Eigen::MatrixXcd& psi, const Eigen::VectorXd& weights) const {
  if (!beta_.cols()) return 0;
  const Eigen::MatrixXcd overlap = beta_.adjoint() * psi;
  return overlap.conjugate().cwiseProduct(d_ * overlap).colwise().sum().real().dot(weights);
}

std::vector<Vector3d> Hamiltonian::nonlocalForces(const Eigen::MatrixXcd& psi, const Eigen::VectorXd& weights, std::size_t atoms) const {
  std::vector<Vector3d> out(atoms, Vector3d::Zero());
  if (!beta_.cols()) return out;
  const Eigen::MatrixXcd scaled = d_ * (beta_.adjoint() * psi) * weights.asDiagonal();
  for (int c = 0; c < 3; ++c) {
    Eigen::VectorXcd iq(psi.rows());
    for (Eigen::Index g = 0; g < iq.size(); ++g) iq[g] = cplx(0, waves_.q[g][c]);
    const Eigen::MatrixXcd slope = beta_.adjoint() * (iq.asDiagonal() * psi);
    const Eigen::VectorXd each = scaled.conjugate().cwiseProduct(slope).rowwise().sum().real();
    for (Eigen::Index p = 0; p < each.size(); ++p) out[owner_[p]][c] -= 2 * each[p];
  }
  return out;
}

Eigen::MatrixXcd Hamiltonian::atomicOrbitals(const Crystal& crystal, const std::vector<SpeciesTables>& tables) const {
  const Eigen::Index n = static_cast<Eigen::Index>(waves_.size());
  Eigen::Index total = 0;
  for (const Atom& a : crystal.atoms)
    for (const AtomicOrbital& o : crystal.species[a.species].pseudo.orbitals) total += 2 * o.l + 1;
  Eigen::MatrixXcd out(n, total);
  Eigen::Index column = 0;
  for (const Atom& a : crystal.atoms) {
    const Pseudopotential& pp = crystal.species[a.species].pseudo;
    const Eigen::VectorXcd phase = phases(waves_, a.r);
    for (std::size_t i = 0; i < pp.orbitals.size(); ++i) {
      const int l = pp.orbitals[i].l;
      for (Eigen::Index g = 0; g < n; ++g) {
        const cplx radial = tables[a.species].orbitals[i](std::sqrt(waves_.q2[g])) * phase[g];
        for (int m = 0; m <= 2 * l; ++m) out(g, column + m) = radial * realHarmonic(l, m, waves_.q[g]);
      }
      column += 2 * l + 1;
    }
  }
  return out;
}

}  // namespace pw
