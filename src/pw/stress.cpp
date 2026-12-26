#include "stress.hpp"

#include <chrono>
#include <cmath>
#include <functional>

#include "dispersion.hpp"
#include "ewald.hpp"

namespace pw {
namespace {

using Eigen::Matrix3d;

double seconds() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// dE/d(strain) of E = Re sum_G c(G)* S(G) f(|G|) by the lengths of the G, from
// the slope of f for each species.
Matrix3d shapeStrain(const PlaneWaveSystem& system, const Eigen::VectorXcd& c,
                     const std::function<double(const Species&, double)>& slope) {
  const Crystal& crystal = system.crystal();
  const PlaneWaves& g = system.density();
  Matrix3d out = Matrix3d::Zero();
  for (std::size_t s = 0; s < crystal.species.size(); ++s) {
    const Eigen::VectorXd df = onShells(g, [&](double q) { return q > 0 ? slope(crystal.species[s], q) : 0.0; });
    for (Eigen::Index i = 1; i < c.size(); ++i) {
      cplx structure = 0;
      for (const Atom& a : crystal.atoms)
        if (a.species == static_cast<int>(s)) structure += std::polar(1.0, -g.q[i].dot(a.r));
      out -= (std::conj(c[i]) * structure).real() * df[i] / std::sqrt(g.q2[i]) * g.q[i] * g.q[i].transpose();
    }
  }
  return out;
}

}  // namespace

// The coefficients of the bands do not change with the strain, so neither does
// V rho(G); every term with a density has a 1/V besides its own dependence on G.
Stress stress(const PlaneWaveSystem& system, const ScfResult& scf) {
  const double start = seconds();
  const Crystal& crystal = system.crystal();
  const PlaneWaves& g = system.density();
  const Fft& fft = system.fft();
  const double volume = crystal.cell.volume;
  const Matrix3d one = Matrix3d::Identity();
  Stress out;

  // First dE/d(strain) of each term, in Hartree.
  out.hartree = -scf.energy.hartree * one;
  for (Eigen::Index i = 1; i < scf.rho.size(); ++i)
    out.hartree += 4 * kPi * volume * std::norm(scf.rho[i]) / (g.q2[i] * g.q2[i]) * g.q[i] * g.q[i].transpose();

  out.local = -scf.energy.local * one + shapeStrain(system, scf.rho, [](const Species& s, double q) { return s.form->localSlope(q); });

  const auto coefficients = [&](const Eigen::VectorXd& onGrid) {
    Eigen::VectorXcd work = onGrid.cast<cplx>(), c(scf.rho.size());
    fft.toReciprocal(work.data(), &g.reach);
    for (Eigen::Index i = 0; i < c.size(); ++i) c[i] = work[static_cast<Eigen::Index>(g.grid[i])];
    return c;
  };
  const Eigen::VectorXcd all = scf.rho + system.coreDensity();
  const PlaneWaveSystem::Potential v = system.potential(scf.rho, scf.magnetisation);
  Eigen::VectorXd change = v.v - scf.potential;
  Eigen::VectorXcd vxc;    // with spin the mean of the two: both core and free atoms count as unpolarised
  if (system.spins() == 2) {
    const XcResult xc = exchangeCorrelation(system.options().functional, crystal.cell, fft, g, all, scf.magnetisation, &out.xc);
    vxc = coefficients(0.5 * (xc.v + xc.vDown));
    out.xc += (xc.energy - volume * vxc.dot(all).real() - volume * coefficients(0.5 * (xc.v - xc.vDown)).dot(scf.magnetisation).real()) * one;
    change = 0.5 * (change + v.vDown - scf.potentialDown);
  } else {
    const XcResult xc = exchangeCorrelation(system.options().functional, crystal.cell, fft, g, all, &out.xc);
    vxc = coefficients(xc.v);
    out.xc += (xc.energy - volume * vxc.dot(all).real()) * one;
  }

  bool core = false;
  for (const Species& s : crystal.species) core = core || s.pseudo.coreCorrection;
  if (core) out.core = shapeStrain(system, vxc, [](const Species& s, double q) { return s.pseudo.coreCorrection ? s.form->rhoCoreSlope(q) : 0.0; });
  else out.core.setZero();

  out.scf = shapeStrain(system, coefficients(change),
                        [](const Species& s, double q) { return s.form->rhoAtomSlope(q); });

  const std::vector<KPoint>& k = system.kpoints();
  const int nk = static_cast<int>(k.size());
  out.kinetic.setZero();
  out.nonlocal.setZero();
#pragma omp parallel for schedule(static, 1) ordered if (nk >= threads())
  for (int i = 0; i < nk; ++i) {
    Eigen::Index filled = scf.occupations[i].size();
    while (filled > 0 && scf.occupations[i][filled - 1] == 0) --filled;
    const Hamiltonian h = system.hamiltonian(k[i].f);
    const Eigen::MatrixXcd psi = scf.psi[i].leftCols(filled);
    const Eigen::VectorXd w = 2 * k[i].weight * scf.occupations[i].head(filled);
    const Eigen::VectorXd each = psi.cwiseAbs2() * w;
    Matrix3d kinetic = Matrix3d::Zero();
    for (Eigen::Index n = 0; n < each.size(); ++n) kinetic -= each[n] * h.waves().q[n] * h.waves().q[n].transpose();
    const Matrix3d nonlocal = h.nonlocalStrain(crystal, system.tables(), psi, w);
#pragma omp ordered   // the same digits in every run
    {
      out.kinetic += kinetic;
      out.nonlocal += nonlocal;
    }
  }

  std::vector<Vector3d> r;
  std::vector<double> z;
  for (const Atom& a : crystal.atoms) { r.push_back(a.r); z.push_back(crystal.species[a.species].pseudo.zValence); }
  EwaldDerivatives ewald;
  ewaldEnergy(crystal.cell, r, z, 0, &ewald);
  out.ewald = ewald.strain;
  out.dispersion.setZero();
  if (system.options().dispersion) {
    DispersionDerivatives dispersion;
    dispersionEnergy(crystal, system.options().functional, &dispersion);
    out.dispersion = dispersion.strain;
  }

  out.total.setZero();
  for (Matrix3d* t : {&out.kinetic, &out.hartree, &out.xc, &out.local, &out.nonlocal, &out.core, &out.ewald, &out.dispersion, &out.scf}) {
    *t /= -volume;
    symmetrise(system.operations(), crystal.cell, *t);
    out.total += *t;
  }
  out.total = (0.5 * (out.total + out.total.transpose())).eval();
  out.seconds = seconds() - start;
  return out;
}

}  // namespace pw
