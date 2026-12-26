#include "forces.hpp"

#include <chrono>
#include <cmath>
#include <functional>

#include "dispersion.hpp"
#include "ewald.hpp"

namespace pw {
namespace {

double seconds() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// A function on the FFT grid as coefficients of the density set.
Eigen::VectorXcd coefficients(const PlaneWaveSystem& system, const Eigen::VectorXd& onGrid) {
  const PlaneWaves& g = system.density();
  Eigen::VectorXcd work = onGrid.cast<cplx>();
  system.fft().toReciprocal(work.data(), &g.reach);
  Eigen::VectorXcd out(static_cast<Eigen::Index>(g.size()));
  for (Eigen::Index i = 0; i < out.size(); ++i) out[i] = work[static_cast<Eigen::Index>(g.grid[i])];
  return out;
}

// Forces of E = Re sum_G c(G)* S(G) f(|G|), with f of each species.
std::vector<Vector3d> structureForces(const PlaneWaveSystem& system, const Eigen::VectorXcd& c,
                                      const std::function<double(const Species&, double)>& f) {
  const Crystal& crystal = system.crystal();
  const PlaneWaves& g = system.density();
  std::vector<Eigen::VectorXd> shape;
  for (const Species& s : crystal.species)
    shape.push_back(onShells(g, [&](double q) { return q > 0 ? f(s, q) : 0.0; }));   // G = 0 exerts no force
  std::vector<Vector3d> out(crystal.atoms.size());
#pragma omp parallel for schedule(static)
  for (std::ptrdiff_t a = 0; a < static_cast<std::ptrdiff_t>(out.size()); ++a) {
    const Atom& atom = crystal.atoms[a];
    Vector3d sum = Vector3d::Zero();
    for (Eigen::Index i = 1; i < c.size(); ++i)
      sum += (std::conj(c[i]) * cplx(0, 1) * std::polar(1.0, -g.q[i].dot(atom.r))).real() * shape[atom.species][i] * g.q[i];
    out[a] = sum;
  }
  return out;
}

}  // namespace

Forces forces(const PlaneWaveSystem& system, const ScfResult& scf, bool held) {
  const double start = seconds();
  const Crystal& crystal = system.crystal();
  const PlaneWaves& g = system.density();
  const std::size_t n = crystal.atoms.size();
  Forces out;
  PlaneWaveSystem::Potential v = system.potential(scf.rho, scf.magnetisation);
  Eigen::VectorXd change = v.v - scf.potential;
  if (system.spins() == 2) {
    // The core density is shared evenly by the two spins, so its force is that of their mean potential.
    // The correction takes the free atoms as without spin: their moment is only a guess.
    v.vhxc = 0.5 * (v.vhxc + v.vhxcDown);
    change = 0.5 * (change + v.vDown - scf.potentialDown);
  }

  out.local = structureForces(system, scf.rho, [](const Species& s, double q) { return s.form->local(q); });

  bool core = false;
  for (const Species& s : crystal.species) core = core || s.pseudo.coreCorrection;
  if (core) {
    Eigen::VectorXcd vxc = coefficients(system, v.vhxc);
    for (Eigen::Index i = 1; i < vxc.size(); ++i) vxc[i] -= 4 * kPi / g.q2[i] * scf.rho[i];
    out.core = structureForces(system, vxc, [](const Species& s, double q) { return s.pseudo.coreCorrection ? s.form->rhoCore(q) : 0.0; });
  } else out.core.assign(n, Vector3d::Zero());

  // The bands are exact in the potential they were solved in, not in that of their own density.
  out.scf = structureForces(system, coefficients(system, change), [](const Species& s, double q) { return s.form->rhoAtom(q); });

  const std::vector<KPoint>& k = system.kpoints();
  const int nk = static_cast<int>(k.size());
  out.nonlocal.assign(n, Vector3d::Zero());
#pragma omp parallel for schedule(static, 1) ordered if (nk >= threads())
  for (int i = 0; i < nk; ++i) {
    Eigen::Index filled = scf.occupations[i].size();
    while (filled > 0 && scf.occupations[i][filled - 1] == 0) --filled;
    const std::vector<Vector3d> part = system.hamiltonian(k[i].f).nonlocalForces(
        scf.psi[i].leftCols(filled), 2 * k[i].weight * scf.occupations[i].head(filled), n);
#pragma omp ordered   // the same digits in every run
    for (std::size_t a = 0; a < n; ++a) out.nonlocal[a] += part[a];
  }

  std::vector<Vector3d> r;
  std::vector<double> z;
  for (const Atom& a : crystal.atoms) { r.push_back(a.r); z.push_back(crystal.species[a.species].pseudo.zValence); }
  EwaldDerivatives ewald;
  ewaldEnergy(crystal.cell, r, z, 0, &ewald);
  out.ewald = ewald.forces;
  DispersionDerivatives dispersion;
  if (system.options().dispersion) dispersionEnergy(crystal, system.options().functional, &dispersion);
  else dispersion.forces.assign(n, Vector3d::Zero());
  out.dispersion = dispersion.forces;

  // The irreducible k-points alone give the nonlocal part of one member of each star.
  for (std::vector<Vector3d>* part : {&out.local, &out.nonlocal, &out.core, &out.ewald, &out.dispersion, &out.scf})
    symmetrise(system.operations(), crystal.cell, *part);
  for (std::size_t a = 0; a < n; ++a) {
    out.total.push_back(out.local[a] + out.nonlocal[a] + out.core[a] + out.ewald[a] + out.dispersion[a] + out.scf[a]);
    out.net += out.total.back();
  }
  out.netRemoved = !held;
  if (!held) for (Vector3d& f : out.total) f -= out.net / static_cast<double>(n);
  out.seconds = seconds() - start;
  return out;
}

}  // namespace pw
