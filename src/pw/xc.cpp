#include "xc.hpp"

#include <array>

#include <xc.h>
#include <xc_funcs.h>

namespace pw {
namespace {

struct Func {
  xc_func_type f;
  explicit Func(int id, int spin = XC_UNPOLARIZED) { if (xc_func_init(&f, id, spin) != 0) throw Error("libxc does not have a functional this needs"); }
  ~Func() { xc_func_end(&f); }
  Func(const Func&) = delete;
  Func& operator=(const Func&) = delete;
};

std::array<int, 2> functionalIds(Functional functional) {
  switch (functional) {
    case Functional::PBE: return {XC_GGA_X_PBE, XC_GGA_C_PBE};
    case Functional::LDA_PW: return {XC_LDA_X, XC_LDA_C_PW};
    case Functional::LDA_PZ: return {XC_LDA_X, XC_LDA_C_PZ};
    default: throw Error("no such functional in ecce-pw");
  }
}

// Real functions on the grid from their coefficients f(c, i), two in each
// transform: the coefficients of a real function are those of a + i b apart.
template <class F>
std::vector<Eigen::VectorXd> onGrid(const Fft& fft, const PlaneWaves& g, int count, const F& f) {
  const Eigen::Index n = static_cast<Eigen::Index>(fft.size()), ng = static_cast<Eigen::Index>(g.size());
  std::vector<Eigen::VectorXd> out(static_cast<std::size_t>(count), Eigen::VectorXd(n));
  Eigen::VectorXcd work(n);
  for (int c = 0; c < count; c += 2) {
    const bool two = c + 1 < count;
    work.setZero();
#pragma omp parallel for schedule(static)
    for (Eigen::Index i = 0; i < ng; ++i) work[static_cast<Eigen::Index>(g.grid[i])] = two ? f(c, i) + cplx(0, 1) * f(c + 1, i) : f(c, i);
    fft.toReal(work.data(), &g.reach);
#pragma omp parallel for schedule(static)
    for (Eigen::Index r = 0; r < n; ++r) {
      out[c][r] = work[r].real();
      if (two) out[c + 1][r] = work[r].imag();
    }
  }
  return out;
}

// Minus the divergence of the three fields f(d, r), on the grid.
template <class F>
Eigen::VectorXd minusDivergence(const Fft& fft, const PlaneWaves& g, const F& f) {
  const Eigen::Index n = static_cast<Eigen::Index>(fft.size()), ng = static_cast<Eigen::Index>(g.size());
  Eigen::VectorXcd work(n), sum = Eigen::VectorXcd::Zero(ng);
  const auto& dims = fft.dims();
  const auto opposite = [&](std::size_t at) {   // where -G sits
    const std::size_t n1 = static_cast<std::size_t>(dims[1]), n2 = static_cast<std::size_t>(dims[2]), n0 = static_cast<std::size_t>(dims[0]);
    const std::size_t x = at / (n1 * n2), y = at / n2 % n1, z = at % n2;
    return static_cast<Eigen::Index>(((n0 - x) % n0 * n1 + (n1 - y) % n1) * n2 + (n2 - z) % n2);
  };
  for (int d = 0; d < 3; d += 2) {
#pragma omp parallel for schedule(static)
    for (Eigen::Index r = 0; r < n; ++r) work[r] = cplx(f(d, r), d == 0 ? f(1, r) : 0.0);
    fft.toReciprocal(work.data(), &g.reach);
#pragma omp parallel for schedule(static)
    for (Eigen::Index i = 0; i < ng; ++i) {
      const cplx here = work[static_cast<Eigen::Index>(g.grid[i])];
      if (d == 2) { sum[i] += g.q[i][2] * here; continue; }
      const cplx there = std::conj(work[opposite(g.grid[i])]);
      sum[i] += g.q[i][0] * 0.5 * (here + there) + g.q[i][1] * cplx(0, -0.5) * (here - there);
    }
  }
  return std::move(onGrid(fft, g, 1, [&](int, Eigen::Index i) { return cplx(0, -1) * sum[i]; })[0]);
}

}  // namespace

XcResult exchangeCorrelation(Functional functional, const Cell& cell, const Fft& fft, const PlaneWaves& g,
                             const Eigen::VectorXcd& rhoG, Eigen::Matrix3d* gradientStrain, bool energyOnly) {
  const std::array<int, 2> ids = functionalIds(functional);
  const bool gga = functional == Functional::PBE;
  const Func fx(ids[0]), fc(ids[1]);
  const Eigen::Index n = static_cast<Eigen::Index>(fft.size()), ng = static_cast<Eigen::Index>(g.size());

  // Component 0 is the density, 1 to 3 its gradient.
  const std::vector<Eigen::VectorXd> field = onGrid(fft, g, gga ? 4 : 1, [&](int c, Eigen::Index i) { return c == 0 ? rhoG[i] : cplx(0, g.q[i][c - 1]) * rhoG[i]; });

  XcResult out;
  out.v = Eigen::VectorXd::Zero(n);
  Eigen::VectorXd vsigma = Eigen::VectorXd::Zero(gga ? n : 0), energy = Eigen::VectorXd::Zero(n);
  const Eigen::Index block = 1024;
#pragma omp parallel for schedule(static)
  for (Eigen::Index start = 0; start < n; start += block) {
    const Eigen::Index m = std::min(block, n - start);
    Eigen::VectorXd rho = field[0].segment(start, m), sigma, e(m), v(m), vs(m);
    // Truncated core densities ring slightly below zero in empty regions.
    const Eigen::Array<bool, Eigen::Dynamic, 1> empty = rho.array() < 1e-10;
    rho = empty.select(1e-10, rho);
    if (gga) {
      sigma = Eigen::VectorXd::Zero(m);
      for (int c = 1; c < 4; ++c) sigma += field[c].segment(start, m).cwiseAbs2();
    }
    for (const Func* f : {&fx, &fc}) {
      if (energyOnly && gga) xc_gga_exc(&f->f, static_cast<std::size_t>(m), rho.data(), sigma.data(), e.data());
      else if (energyOnly) xc_lda_exc(&f->f, static_cast<std::size_t>(m), rho.data(), e.data());
      else if (gga) xc_gga_exc_vxc(&f->f, static_cast<std::size_t>(m), rho.data(), sigma.data(), e.data(), v.data(), vs.data());
      else xc_lda_exc_vxc(&f->f, static_cast<std::size_t>(m), rho.data(), e.data(), v.data());
      energy.segment(start, m).array() += empty.select(0.0, e.array() * rho.array());
      if (energyOnly) continue;
      out.v.segment(start, m).array() += empty.select(0.0, v.array());
      if (gga) vsigma.segment(start, m).array() += empty.select(0.0, vs.array());
    }
  }
  out.energy = energy.sum() * cell.volume / static_cast<double>(n);
  if (energyOnly) return out;

  if (gradientStrain) {
    gradientStrain->setZero();
    if (gga)
      for (int a = 0; a < 3; ++a)
        for (int b = 0; b < 3; ++b)
          (*gradientStrain)(a, b) = -2 * cell.volume / static_cast<double>(n) *
                                    (vsigma.array() * field[a + 1].array() * field[b + 1].array()).sum();
  }

  if (gga) {
    // v = de/drho - div(2 de/dsigma grad rho)
    out.v += minusDivergence(fft, g, [&](int d, Eigen::Index r) { return 2 * vsigma[r] * field[d + 1][r]; });
  }
  return out;
}

XcResult exchangeCorrelation(Functional functional, const Cell& cell, const Fft& fft, const PlaneWaves& g, const Eigen::VectorXcd& rhoG,
                             const Eigen::VectorXcd& magnetisation, Eigen::Matrix3d* gradientStrain, bool energyOnly) {
  const std::array<int, 2> ids = functionalIds(functional);
  const bool gga = functional == Functional::PBE;
  const Func fx(ids[0], XC_POLARIZED), fc(ids[1], XC_POLARIZED);
  const Eigen::Index n = static_cast<Eigen::Index>(fft.size()), ng = static_cast<Eigen::Index>(g.size());
  const Eigen::VectorXcd each[2] = {0.5 * (rhoG + magnetisation), 0.5 * (rhoG - magnetisation)};

  // Of each spin the density and its gradient.
  const int parts = gga ? 4 : 1;
  const std::vector<Eigen::VectorXd> field = onGrid(fft, g, 2 * parts, [&](int c, Eigen::Index i) {
    const int d = c % parts;
    return d == 0 ? each[c / parts][i] : cplx(0, g.q[i][d - 1]) * each[c / parts][i];
  });

  // libxc keeps the spins of one point together: up, down; sigma up-up, up-down, down-down.
  Eigen::MatrixXd v = Eigen::MatrixXd::Zero(2, n), vsigma = Eigen::MatrixXd::Zero(3, gga ? n : 0);
  Eigen::VectorXd energy = Eigen::VectorXd::Zero(n);
  const Eigen::Index block = 1024;
#pragma omp parallel for schedule(static)
  for (Eigen::Index start = 0; start < n; start += block) {
    const Eigen::Index m = std::min(block, n - start);
    Eigen::MatrixXd rho(2, m), sigma = Eigen::MatrixXd::Zero(3, m), vr(2, m), vs(3, m);
    Eigen::VectorXd e(m);
    for (Eigen::Index i = 0; i < m; ++i) {
      Vector3d slope[2] = {Vector3d::Zero(), Vector3d::Zero()};
      for (int s = 0; s < 2; ++s) {
        rho(s, i) = field[s * parts][start + i];
        // The gradient of a density cut off at the limit would belong to nothing.
        if (rho(s, i) < 0.5e-10) rho(s, i) = 0.5e-10;
        else if (gga) for (int d = 0; d < 3; ++d) slope[s][d] = field[s * parts + d + 1][start + i];
      }
      sigma.col(i) << slope[0].squaredNorm(), slope[0].dot(slope[1]), slope[1].squaredNorm();
    }
    for (const Func* f : {&fx, &fc}) {
      if (energyOnly && gga) xc_gga_exc(&f->f, static_cast<std::size_t>(m), rho.data(), sigma.data(), e.data());
      else if (energyOnly) xc_lda_exc(&f->f, static_cast<std::size_t>(m), rho.data(), e.data());
      else if (gga) xc_gga_exc_vxc(&f->f, static_cast<std::size_t>(m), rho.data(), sigma.data(), e.data(), vr.data(), vs.data());
      else xc_lda_exc_vxc(&f->f, static_cast<std::size_t>(m), rho.data(), e.data(), vr.data());
      for (Eigen::Index i = 0; i < m; ++i) {
        if (field[0][start + i] + field[parts][start + i] < 1e-10) continue;
        energy[start + i] += e[i] * rho.col(i).sum();
        if (energyOnly) continue;
        v.col(start + i) += vr.col(i);
        if (!gga) continue;
        // Nor does the energy depend on that gradient.
        for (int s = 0; s < 2; ++s)
          if (field[s * parts][start + i] < 0.5e-10) vs(2 * s, i) = vs(1, i) = 0;
        vsigma.col(start + i) += vs.col(i);
      }
    }
  }
  XcResult out;
  out.energy = energy.sum() * cell.volume / static_cast<double>(n);
  if (energyOnly) return out;
  out.v = v.row(0);
  out.vDown = v.row(1);
  if (gradientStrain) gradientStrain->setZero();
  if (!gga) return out;

  if (gradientStrain) {
    const auto up = vsigma.row(0).transpose().array(), mixed = vsigma.row(1).transpose().array(), down = vsigma.row(2).transpose().array();
    for (int a = 0; a < 3; ++a)
      for (int b = 0; b < 3; ++b) {
        const auto ua = field[a + 1].array(), ub = field[b + 1].array(), da = field[a + 5].array(), db = field[b + 5].array();
        (*gradientStrain)(a, b) = -cell.volume / static_cast<double>(n) * (2 * up * ua * ub + mixed * (ua * db + da * ub) + 2 * down * da * db).sum();
      }
  }
  // v_s = de/drho_s - div(2 de/dsigma_ss grad rho_s + de/dsigma_ud grad rho_other)
  for (int s = 0; s < 2; ++s)
    (s ? out.vDown : out.v) += minusDivergence(fft, g, [&](int d, Eigen::Index r) {
      return 2 * vsigma(2 * s, r) * field[4 * s + d + 1][r] + vsigma(1, r) * field[4 * (1 - s) + d + 1][r];
    });
  return out;
}

}  // namespace pw
