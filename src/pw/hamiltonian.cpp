#include "hamiltonian.hpp"
#include "kernels.hpp"

#include <algorithm>
#include <array>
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
  double n = -charge;
  for (const Atom& a : atoms) n += species[a.species].pseudo.zValence;
  return n;
}

RadialTable::RadialTable(const std::function<double(double)>& f, double qmax) : y_(static_cast<std::size_t>(qmax / kStep) + 8) {
#pragma omp parallel for schedule(static)
  for (std::ptrdiff_t i = 0; i < static_cast<std::ptrdiff_t>(y_.size()); ++i) y_[i] = f(kStep * static_cast<double>(i));
}

std::ptrdiff_t RadialTable::first(double x) const {
  const std::ptrdiff_t out = std::max<std::ptrdiff_t>(0, static_cast<std::ptrdiff_t>(x) - 2);
  if (out + 6 > static_cast<std::ptrdiff_t>(y_.size())) throw Error("internal: radial table too short");
  return out;
}

double RadialTable::operator()(double q) const {
  const double x = q / kStep;
  const std::ptrdiff_t first = this->first(x);
  double sum = 0;
  for (int i = 0; i < 6; ++i) {
    double w = 1;
    for (int j = 0; j < 6; ++j)
      if (j != i) w *= (x - static_cast<double>(first + j)) / (i - j);
    sum += w * y_[first + i];
  }
  return sum;
}

double RadialTable::slope(double q) const {
  const double x = q / kStep;
  const std::ptrdiff_t first = this->first(x);
  double sum = 0;
  for (int i = 0; i < 6; ++i) {
    double w = 1, dw = 0;
    for (int j = 0; j < 6; ++j)
      if (j != i) {
        const double u = (x - static_cast<double>(first + j)) / (i - j);
        dw = dw * u + w / (i - j);
        w *= u;
      }
    sum += dw * y_[first + i];
  }
  return sum / kStep;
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

namespace {

// Of a unit vector times any length; T is complex for the gradient.
template <class T>
T harmonic(int l, int m, const T& qx, const T& qy, const T& qz) {
  using std::sqrt;
  const T n = sqrt(qx * qx + qy * qy + qz * qz);
  if (l == 0) return std::sqrt(1 / (4 * kPi));
  if (std::abs(n) < 1e-10) return 0;   // the radial part vanishes there
  const T x = qx / n, y = qy / n, z = qz / n;
  if (l == 1) return std::sqrt(3 / (4 * kPi)) * (m == 0 ? z : m == 1 ? x : y);
  if (l == 2) {
    const double c = std::sqrt(15 / (4 * kPi));
    switch (m) {
      case 0: return std::sqrt(5 / (16 * kPi)) * (3.0 * z * z - 1.0);
      case 1: return c * x * z;
      case 2: return c * y * z;
      case 3: return c * (x * x - y * y) / 2.0;
      default: return c * x * y;
    }
  }
  if (l == 3) {
    switch (m) {
      case 0: return std::sqrt(7 / (16 * kPi)) * z * (5.0 * z * z - 3.0);
      case 1: return std::sqrt(21 / (32 * kPi)) * x * (5.0 * z * z - 1.0);
      case 2: return std::sqrt(21 / (32 * kPi)) * y * (5.0 * z * z - 1.0);
      case 3: return std::sqrt(105 / (16 * kPi)) * z * (x * x - y * y);
      case 4: return std::sqrt(105 / (4 * kPi)) * x * y * z;
      case 5: return std::sqrt(35 / (32 * kPi)) * x * (x * x - 3.0 * y * y);
      default: return std::sqrt(35 / (32 * kPi)) * y * (3.0 * x * x - y * y);
    }
  }
  throw Error("projectors above f are not supported");
}

}  // namespace

double realHarmonic(int l, int m, const Vector3d& q) { return harmonic<double>(l, m, q[0], q[1], q[2]); }

Vector3d realHarmonicGradient(int l, int m, const Vector3d& q) {
  Vector3d out = Vector3d::Zero();
  if (l == 0 || q.norm() < 1e-10) return out;
  const double step = 1e-30;   // a complex step has no rounding error, so it may be this small
  for (int c = 0; c < 3; ++c) {
    cplx x[3] = {q[0], q[1], q[2]};
    x[c] += cplx(0, step);
    out[c] = harmonic<cplx>(l, m, x[0], x[1], x[2]).imag() / step;
  }
  return out;
}

Hamiltonian::Hamiltonian(const Crystal& crystal, const std::vector<SpeciesTables>& tables, const Fft& fft, PlaneWaves waves)
    : fft_(fft), waves_(std::move(waves)), volume_(crystal.cell.volume), kinetic_(waves_.q2 / 2) {
  const Eigen::Index n = static_cast<Eigen::Index>(waves_.size());
  Eigen::Index total = 0;
  for (const Atom& a : crystal.atoms)
    for (const Projector& p : crystal.species[a.species].pseudo.projectors) total += 2 * p.l + 1;
  beta_.resize(n, total);
  d_ = Eigen::MatrixXd::Zero(total, total);
  std::vector<Eigen::Index> begin;   // of the atoms' columns
  Eigen::Index column = 0;
  for (std::size_t at = 0; at < crystal.atoms.size(); ++at) {
    const Pseudopotential& pp = crystal.species[crystal.atoms[at].species].pseudo;
    begin.push_back(column);
    std::vector<Eigen::Index> first;
    for (std::size_t i = 0; i < pp.projectors.size(); ++i) {
      const int l = pp.projectors[i].l;
      first.push_back(column);
      owner_.insert(owner_.end(), 2 * l + 1, at);
      column += 2 * l + 1;
      for (std::size_t j = 0; j <= i; ++j)
        if (pp.projectors[j].l == l)
          for (int m = 0; m <= 2 * l; ++m)
            d_(first[i] + m, first[j] + m) = d_(first[j] + m, first[i] + m) = pp.dij(i, j) / volume_;
    }
  }
  for (Eigen::Index q = 0; q < total; ++q)
    for (Eigen::Index p = 0; p < total; ++p) if (d_(p, q) != 0) entries_.push_back({p, q, d_(p, q)});
  // The atoms of a species differ in the phase alone.
  std::vector<Eigen::MatrixXd> shape;
  for (std::size_t s = 0; s < crystal.species.size(); ++s) {
    const std::vector<Projector>& all = crystal.species[s].pseudo.projectors;
    Eigen::Index columns = 0;
    for (const Projector& p : all) columns += 2 * p.l + 1;
    Eigen::MatrixXd one(n, columns);
#pragma omp parallel for schedule(static) if (!insideParallel())
    for (Eigen::Index g = 0; g < n; ++g) {
      Eigen::Index c = 0;
      for (std::size_t i = 0; i < all.size(); ++i) {
        const double radial = tables[s].projectors[i](std::sqrt(waves_.q2[g]));
        for (int m = 0; m <= 2 * all[i].l; ++m) one(g, c++) = radial * realHarmonic(all[i].l, m, waves_.q[g]);
      }
    }
    shape.push_back(std::move(one));
  }
#pragma omp parallel for schedule(static) if (!insideParallel())
  for (std::ptrdiff_t at = 0; at < static_cast<std::ptrdiff_t>(crystal.atoms.size()); ++at) {
    const Atom& a = crystal.atoms[static_cast<std::size_t>(at)];
    const Eigen::VectorXcd phase = phases(waves_, a.r);
    const Eigen::MatrixXd& one = shape[static_cast<std::size_t>(a.species)];
    for (Eigen::Index c = 0; c < one.cols(); ++c) beta_.col(begin[static_cast<std::size_t>(at)] + c) = one.col(c).cwiseProduct(phase);
  }
  nonlocalDiagonal_ = Eigen::VectorXd::Zero(n);
  for (const Entry& e : entries_) nonlocalDiagonal_ += e.value * beta_.col(e.q).cwiseProduct(beta_.col(e.p).conjugate()).real();
}

template <class R>
Eigen::Matrix<std::complex<R>, Eigen::Dynamic, Eigen::Dynamic> Hamiltonian::coupled(
    const Eigen::Matrix<std::complex<R>, Eigen::Dynamic, Eigen::Dynamic>& x) const {
  Eigen::Matrix<std::complex<R>, Eigen::Dynamic, Eigen::Dynamic> out = Eigen::Matrix<std::complex<R>, Eigen::Dynamic, Eigen::Dynamic>::Zero(x.rows(), x.cols());
  for (Eigen::Index b = 0; b < x.cols(); ++b)
    for (const Entry& e : entries_) out(e.p, b) += static_cast<R>(e.value) * x(e.q, b);
  return out;
}

Eigen::MatrixXcd Hamiltonian::overlaps(const Eigen::MatrixXcd& psi) const {
  Eigen::MatrixXcd out(beta_.cols(), psi.cols());
  kernels<double>().adjointTimes(psi.rows(), beta_.cols(), psi.cols(), beta_.data(), psi.data(), out.data());
  return out;
}

void Hamiltonian::setPotential(const Eigen::VectorXd& v) {
  v_ = &v;
  mean_ = v.mean();
  vSingle_.resize(0);
}

template <class R, class Potential>
Eigen::Matrix<std::complex<R>, Eigen::Dynamic, Eigen::Dynamic> Hamiltonian::applyIn(
    const Eigen::Matrix<std::complex<R>, Eigen::Dynamic, Eigen::Dynamic>& psi, const Potential& v,
    const Eigen::Matrix<std::complex<R>, Eigen::Dynamic, Eigen::Dynamic>& beta) const {
  using Matrix = Eigen::Matrix<std::complex<R>, Eigen::Dynamic, Eigen::Dynamic>;
  Matrix out = kinetic_.template cast<R>().asDiagonal() * psi;
  const Eigen::Index n = psi.rows();
#pragma omp parallel if (!insideParallel())
  {
    Eigen::Matrix<std::complex<R>, Eigen::Dynamic, 1> work(static_cast<Eigen::Index>(fft_.size()));
#pragma omp for schedule(static)
    for (Eigen::Index b = 0; b < psi.cols(); ++b) {
      work.setZero();
      for (Eigen::Index g = 0; g < n; ++g) work[static_cast<Eigen::Index>(waves_.grid[g])] = psi(g, b);
      fft_.toReal(work.data(), &waves_.reach);
      work.array() *= v.array();
      fft_.toReciprocal(work.data(), &waves_.reach);
      for (Eigen::Index g = 0; g < n; ++g) out(g, b) += work[static_cast<Eigen::Index>(waves_.grid[g])];
    }
  }
  if (const Eigen::Index m = beta.cols()) {
    Matrix overlap(m, psi.cols());
    kernels<R>().adjointTimes(n, m, psi.cols(), beta.data(), psi.data(), overlap.data());
    const Matrix scaled = coupled<R>(overlap);
    kernels<R>().addTimes(n, m, psi.cols(), R(1), beta.data(), scaled.data(), out.data());
  }
  return out;
}

Eigen::MatrixXcd Hamiltonian::apply(const Eigen::MatrixXcd& psi) const { return applyIn<double>(psi, *v_, beta_); }

Eigen::MatrixXcf Hamiltonian::applySingle(const Eigen::MatrixXcf& psi) const {
  if (betaSingle_.cols() != beta_.cols()) betaSingle_ = beta_.cast<std::complex<float>>();
  if (vSingle_.size() != v_->size()) vSingle_ = v_->cast<float>();
  return applyIn<float>(psi, vSingle_, betaSingle_);
}

void Hamiltonian::addDensity(const Eigen::MatrixXcd& psi, const Eigen::VectorXd& weights, Eigen::VectorXd& rho) const {
#pragma omp parallel if (!insideParallel())
  {
    Eigen::VectorXcd work(static_cast<Eigen::Index>(fft_.size()));
    Eigen::VectorXd sum = Eigen::VectorXd::Zero(work.size());
#pragma omp for schedule(static)
    for (Eigen::Index b = 0; b < psi.cols(); ++b) {
      work.setZero();
      for (Eigen::Index g = 0; g < psi.rows(); ++g) work[static_cast<Eigen::Index>(waves_.grid[g])] = psi(g, b);
      fft_.toReal(work.data(), &waves_.reach);
      sum += weights[b] * work.cwiseAbs2();
    }
    // In a fixed order, not that in which the threads finish: the same input gives the same digits.
#pragma omp for schedule(static, 1) ordered
    for (int t = 0; t < teamSize(); ++t) {
#pragma omp ordered
      rho += sum / volume_;
    }
  }
}

double Hamiltonian::kineticEnergy(const Eigen::MatrixXcd& psi, const Eigen::VectorXd& weights) const {
  return (kinetic_.transpose() * psi.cwiseAbs2()).dot(weights);
}

double Hamiltonian::nonlocalEnergy(const Eigen::MatrixXcd& psi, const Eigen::VectorXd& weights) const {
  if (!beta_.cols()) return 0;
  const Eigen::MatrixXcd overlap = overlaps(psi);
  return overlap.conjugate().cwiseProduct(coupled<double>(overlap)).colwise().sum().real().dot(weights);
}

std::vector<Vector3d> Hamiltonian::nonlocalForces(const Eigen::MatrixXcd& psi, const Eigen::VectorXd& weights, std::size_t atoms) const {
  std::vector<Vector3d> out(atoms, Vector3d::Zero());
  if (!beta_.cols()) return out;
  const Eigen::MatrixXcd back = weighed(psi, coupled<double>(overlaps(psi)), weights);
  std::vector<Vector3d> each(static_cast<std::size_t>(beta_.cols()));
#pragma omp parallel for schedule(static) if (!insideParallel())
  for (Eigen::Index p = 0; p < beta_.cols(); ++p) {
    Vector3d sum = Vector3d::Zero();
    for (Eigen::Index g = 0; g < psi.rows(); ++g) sum += (std::conj(beta_(g, p)) * back(g, p)).imag() * waves_.q[g];
    each[static_cast<std::size_t>(p)] = 2 * sum;
  }
  for (std::size_t p = 0; p < each.size(); ++p) out[owner_[p]] += each[p];
  return out;
}

// psi w c^H: with it a sum over bands of <slope of a projector| X |psi> c* w is
// a sum over plane waves alone, whatever X and the slope are.
Eigen::MatrixXcd Hamiltonian::weighed(const Eigen::MatrixXcd& psi, const Eigen::MatrixXcd& c, const Eigen::VectorXd& weights) const {
  const Eigen::MatrixXcd right = weights.asDiagonal() * c.adjoint();
  Eigen::MatrixXcd out(psi.rows(), c.rows());
  kernels<double>().times(psi.rows(), psi.cols(), c.rows(), psi.data(), right.data(), out.data());
  return out;
}

Eigen::Matrix3d Hamiltonian::nonlocalStrain(const Crystal& crystal, const std::vector<SpeciesTables>& tables,
                                            const Eigen::MatrixXcd& psi, const Eigen::VectorXd& weights) const {
  Eigen::Matrix3d out = Eigen::Matrix3d::Zero();
  if (!beta_.cols()) return out;
  const Eigen::Index n = psi.rows();
  const Eigen::MatrixXcd overlap = overlaps(psi), scaled = coupled<double>(overlap), back = weighed(psi, scaled, weights);
  // Slopes of the projectors without the phase, by q_c: the same for all atoms of a species.
  std::vector<std::array<Eigen::MatrixXd, 3>> slope(crystal.species.size());
  for (std::size_t s = 0; s < slope.size(); ++s) {
    const std::vector<Projector>& all = crystal.species[s].pseudo.projectors;
    Eigen::Index columns = 0;
    for (const Projector& p : all) columns += 2 * p.l + 1;
    for (Eigen::MatrixXd& x : slope[s]) x.resize(n, columns);
#pragma omp parallel for schedule(static) if (!insideParallel())
    for (Eigen::Index g = 0; g < n; ++g) {
      const Vector3d& q = waves_.q[g];
      const double length = q.norm();
      Eigen::Index column = 0;
      for (std::size_t i = 0; i < all.size(); ++i) {
        const int l = all[i].l;
        const RadialTable& table = tables[s].projectors[i];
        const double f = table(length), df = table.slope(length);
        for (int m = 0; m <= 2 * l; ++m, ++column) {
          Vector3d d = f * realHarmonicGradient(l, m, q);
          if (length > 1e-10) d += df * realHarmonic(l, m, q) / length * q;
          for (int c = 0; c < 3; ++c) slope[s][c](g, column) = d[c];
        }
      }
    }
  }
  std::vector<Eigen::Index> begin;
  Eigen::Index column = 0;
  for (const Atom& a : crystal.atoms) { begin.push_back(column); column += slope[a.species][0].cols(); }
  std::vector<Eigen::Matrix3d> each(crystal.atoms.size(), Eigen::Matrix3d::Zero());
#pragma omp parallel for schedule(static) if (!insideParallel())
  for (std::ptrdiff_t at = 0; at < static_cast<std::ptrdiff_t>(each.size()); ++at) {
    const Atom& a = crystal.atoms[static_cast<std::size_t>(at)];
    const Eigen::VectorXcd phase = phases(waves_, a.r);
    const std::array<Eigen::MatrixXd, 3>& d = slope[a.species];
    Eigen::Matrix3d sum = Eigen::Matrix3d::Zero();
    for (Eigen::Index p = 0; p < d[0].cols(); ++p)
      for (Eigen::Index g = 0; g < n; ++g) {
        const double t = (std::conj(phase[g]) * back(g, begin[static_cast<std::size_t>(at)] + p)).real();
        const Vector3d& q = waves_.q[g];
        for (int b = 0; b < 3; ++b) for (int c = 0; c <= b; ++c) sum(c, b) += t * d[c](g, p) * q[b];
      }
    each[static_cast<std::size_t>(at)] = sum;
  }
  for (const Eigen::Matrix3d& x : each) out -= 2 * x;
  out = out.selfadjointView<Eigen::Upper>().toDenseMatrix().eval();
  out -= scaled.conjugate().cwiseProduct(overlap).colwise().sum().real().dot(weights) * Eigen::Matrix3d::Identity();   // D/V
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
