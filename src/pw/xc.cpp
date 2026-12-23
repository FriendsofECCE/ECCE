#include "xc.hpp"

#include <xc.h>
#include <xc_funcs.h>

namespace pw {
namespace {

struct Func {
  xc_func_type f;
  explicit Func(int id) { if (xc_func_init(&f, id, XC_UNPOLARIZED) != 0) throw Error("libxc does not have a functional this needs"); }
  ~Func() { xc_func_end(&f); }
  Func(const Func&) = delete;
  Func& operator=(const Func&) = delete;
};

}  // namespace

XcResult exchangeCorrelation(Functional functional, const Cell& cell, const Fft& fft, const PlaneWaves& g,
                             const Eigen::VectorXcd& rhoG, Eigen::Matrix3d* gradientStrain) {
  int ids[2];
  switch (functional) {
    case Functional::PBE: ids[0] = XC_GGA_X_PBE; ids[1] = XC_GGA_C_PBE; break;
    case Functional::LDA_PW: ids[0] = XC_LDA_X; ids[1] = XC_LDA_C_PW; break;
    case Functional::LDA_PZ: ids[0] = XC_LDA_X; ids[1] = XC_LDA_C_PZ; break;
    default: throw Error("no such functional in ecce-pw");
  }
  const bool gga = functional == Functional::PBE;
  const Func fx(ids[0]), fc(ids[1]);
  const Eigen::Index n = static_cast<Eigen::Index>(fft.size()), ng = static_cast<Eigen::Index>(g.size());

  // Component 0 is the density, 1 to 3 its gradient.
  std::vector<Eigen::VectorXd> field(gga ? 4 : 1);
#pragma omp parallel for schedule(dynamic)
  for (int c = 0; c < static_cast<int>(field.size()); ++c) {
    Eigen::VectorXcd work = Eigen::VectorXcd::Zero(n);
    for (Eigen::Index i = 0; i < ng; ++i)
      work[static_cast<Eigen::Index>(g.grid[i])] = c == 0 ? rhoG[i] : cplx(0, g.q[i][c - 1]) * rhoG[i];
    fft.toReal(work.data(), &g.reach);
    field[c] = work.real();
  }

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
      if (gga) xc_gga_exc_vxc(&f->f, static_cast<std::size_t>(m), rho.data(), sigma.data(), e.data(), v.data(), vs.data());
      else xc_lda_exc_vxc(&f->f, static_cast<std::size_t>(m), rho.data(), e.data(), v.data());
      energy.segment(start, m).array() += empty.select(0.0, e.array() * rho.array());
      out.v.segment(start, m).array() += empty.select(0.0, v.array());
      if (gga) vsigma.segment(start, m).array() += empty.select(0.0, vs.array());
    }
  }
  out.energy = energy.sum() * cell.volume / static_cast<double>(n);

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
    std::vector<Eigen::VectorXcd> part(3);
#pragma omp parallel for schedule(dynamic)
    for (int c = 0; c < 3; ++c) {
      Eigen::VectorXcd work = (2 * vsigma.array() * field[c + 1].array()).cast<cplx>().matrix();
      fft.toReciprocal(work.data(), &g.reach);
      part[c].resize(ng);
      for (Eigen::Index i = 0; i < ng; ++i) part[c][i] = cplx(0, g.q[i][c]) * work[static_cast<Eigen::Index>(g.grid[i])];
    }
    Eigen::VectorXcd work = Eigen::VectorXcd::Zero(n);
    for (Eigen::Index i = 0; i < ng; ++i) work[static_cast<Eigen::Index>(g.grid[i])] = part[0][i] + part[1][i] + part[2][i];
    fft.toReal(work.data(), &g.reach);
    out.v -= work.real();
  }
  return out;
}

}  // namespace pw
