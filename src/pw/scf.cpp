#include "scf.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>
#ifdef _OPENMP
#include <omp.h>
#endif

#include "ewald.hpp"

namespace pw {
namespace {

double seconds() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

int filledBands(double electrons) { return static_cast<int>(std::ceil(electrons / 2 - 1e-6)); }

ScfOptions completed(ScfOptions o, const Crystal& c) {
  if (o.densityCutoff <= 0) o.densityCutoff = 4 * o.cutoff;
  if (!o.grid[0]) o.grid = fftDimensions(o.waveCell ? *o.waveCell : c.cell, o.densityCutoff);
  const double electrons = c.electrons();
  const int half = filledBands(electrons);
  const bool metal = o.smearing != Smearing::None;
  if (!metal && std::fabs(electrons - 2.0 * half) > 1e-6)
    throw Error("the cell has an odd number of electrons, so a band is half filled: "
                "add 'smearing cold' for a metal (one of the atoms or a spin-polarised solid ecce-pw cannot do)");
  if (!o.bands) o.bands = metal ? std::max(half + 4, static_cast<int>(std::ceil(0.6 * electrons))) : half + 1;
  if (o.bands < half) throw Error("bands: " + std::to_string(half) + " are needed for the electrons");
  if (metal && o.width <= 0) o.width = kWidth;
  if (o.kerker < 0) o.kerker = metal ? kKerkerMetal : 0;
  return o;
}

}  // namespace

int threads() {
#ifdef _OPENMP
  return omp_get_max_threads();
#else
  return 1;
#endif
}

PlaneWaveSystem::PlaneWaveSystem(Crystal crystal, ScfOptions options)
    : crystal_(std::move(crystal)), opt_(completed(std::move(options), crystal_)), fft_(opt_.grid),
      g_(crystal_.cell, fft_, Vector3d::Zero(), opt_.densityCutoff, opt_.waveCell ? *opt_.waveCell : crystal_.cell) {
  const double t0 = seconds();
  occupied_ = filledBands(crystal_.electrons());
  operations_ = keepingPoints(keepingGrid(opt_.operations, opt_.grid), opt_.kpoints);
  kpoints_ = irreducible(opt_.kpoints, operations_);
  // In a compressed cell the waves chosen in another one are shorter than the cutoff says.
  double shortest = 1;
  if (opt_.waveCell) shortest = (crystal_.cell.b.transpose() * opt_.waveCell->b.transpose().inverse()).operatorNorm();
  tables_ = tabulate(crystal_, shortest * std::sqrt(2 * opt_.cutoff));
  const Eigen::Index n = static_cast<Eigen::Index>(g_.size());
  vlocal_ = rhoCore_ = rhoStart_ = Eigen::VectorXcd::Zero(n);
  for (std::size_t s = 0; s < crystal_.species.size(); ++s) {
    Eigen::VectorXcd structure = Eigen::VectorXcd::Zero(n);
    for (const Atom& a : crystal_.atoms)
      if (a.species == static_cast<int>(s))
        for (Eigen::Index i = 0; i < n; ++i) structure[i] += std::polar(1.0, -g_.q[i].dot(a.r));
    structure /= crystal_.cell.volume;
    const Species& sp = crystal_.species[s];
    const FormFactors& f = *sp.form;
    vlocal_ += structure.cwiseProduct(onShells(g_, [&](double q) { return q > 0 ? f.local(q) : f.localZero(); }).cast<cplx>());
    if (sp.pseudo.coreCorrection) rhoCore_ += structure.cwiseProduct(onShells(g_, [&](double q) { return f.rhoCore(q); }).cast<cplx>());
    // Atomic densities stop at the end of the mesh and miss a little charge.
    const double scale = sp.pseudo.zValence / f.rhoAtom(0);
    rhoStart_ += scale * structure.cwiseProduct(onShells(g_, [&](double q) { return f.rhoAtom(q); }).cast<cplx>());
  }
  std::vector<Vector3d> r;
  std::vector<double> z;
  for (const Atom& a : crystal_.atoms) { r.push_back(a.r); z.push_back(crystal_.species[a.species].pseudo.zValence); }
  ewald_ = ewaldEnergy(crystal_.cell, r, z);
  setupSeconds_ = seconds() - t0;
}

Hamiltonian PlaneWaveSystem::hamiltonian(const Vector3d& k) const {
  return Hamiltonian(crystal_, tables_, fft_, PlaneWaves(crystal_.cell, fft_, k, opt_.cutoff, opt_.waveCell ? *opt_.waveCell : crystal_.cell));
}

Eigen::MatrixXcd PlaneWaveSystem::startingBands(const Hamiltonian& h, int bands) const {
  const Eigen::MatrixXcd atomic = h.atomicOrbitals(crystal_, tables_);
  const Eigen::Index n = h.kinetic().size(), more = std::max<Eigen::Index>(2, bands + 2 - atomic.cols());
  Eigen::MatrixXcd start(n, atomic.cols() + more);
  start.leftCols(atomic.cols()) = atomic;
  // Always the same numbers.  The noise lets a band appear whose symmetry no
  // atomic orbital has.
  std::mt19937 random(20261222u);
  auto number = [&] { return static_cast<double>(random()) / 4294967296.0 - 0.5; };
  for (Eigen::Index c = atomic.cols(); c < start.cols(); ++c)
    for (Eigen::Index i = 0; i < n; ++i) {
      const double re = number(), im = number(), fall = 1 + h.kinetic()[i];
      start(i, c) = cplx(re, im) / (fall * fall);
    }
  return start;
}

PlaneWaveSystem::Potential PlaneWaveSystem::potential(const Eigen::VectorXcd& rho) const {
  Potential p;
  XcResult xc = exchangeCorrelation(opt_.functional, crystal_.cell, fft_, g_, rho + rhoCore_);
  p.xc = xc.energy;
  Eigen::VectorXcd hartree = Eigen::VectorXcd::Zero(static_cast<Eigen::Index>(fft_.size())), local = hartree;
  for (Eigen::Index i = 0; i < rho.size(); ++i) {
    const Eigen::Index at = static_cast<Eigen::Index>(g_.grid[i]);
    local[at] = vlocal_[i];
    if (i) hartree[at] = 4 * kPi / g_.q2[i] * rho[i];   // G = 0 cancels against the ions
  }
  p.hartree = electrostaticNorm(crystal_.cell, g_, rho);
  fft_.toReal(hartree.data(), &g_.reach);
  fft_.toReal(local.data(), &g_.reach);
  p.vhxc = hartree.real() + xc.v;
  p.v = p.vhxc + local.real();
  return p;
}

ScfResult PlaneWaveSystem::run(const std::function<void(const Iteration&)>& report, const ScfStart* from) const {
  ScfResult r;
  double t = seconds();
  const int nk = static_cast<int>(kpoints_.size());
  const double electrons = crystal_.electrons();
  r.occupied = occupied_;
  r.bands.resize(nk);
  r.occupations.assign(nk, Eigen::VectorXd::Zero(opt_.bands));
  for (Eigen::VectorXd& f : r.occupations) f.head(occupied_).setOnes();   // stays so without smearing
  // Bands per k-point that hold electrons and must be accurate.
  std::vector<int> filled(nk, metal() ? opt_.bands : occupied_);
  r.psi.resize(nk);
  std::vector<std::unique_ptr<Hamiltonian>> h(nk);
  // Threads over k-points; a few k-points leave them to the bands instead.
  const bool overK = nk >= threads();
#pragma omp parallel for schedule(dynamic) if (overK)
  for (int k = 0; k < nk; ++k) {
    h[k] = std::make_unique<Hamiltonian>(hamiltonian(kpoints_[k].f));
    r.psi[k] = from ? from->result->psi[k] : startingBands(*h[k], opt_.bands);
  }
  r.times.setup = setupSeconds_ + seconds() - t;

  Mixer mixer(crystal_.cell, g_, opt_.mixing, opt_.kerker);
  Eigen::VectorXcd in = rhoStart_;
  // The free atoms' part of the density moves with the atoms; the rest keeps its coefficients.
  if (from) in += (from->result->rho - from->system->rhoStart_) * (from->system->crystal_.cell.volume / crystal_.cell.volume);
  t = seconds();
  Potential vin = potential(in);
  r.times.potential += seconds() - t;
  double accuracy = from ? 1e-7 : 1e-3;                            // of the bands, as |residual|^2
  const double finest = std::max(1e-14, 0.01 * opt_.tolerance / electrons);
  for (int it = 1; it <= opt_.maxIterations; ++it) {
    const double start = seconds();
    std::vector<double> work(nk, 0);
    std::vector<std::string> failure(nk);
#pragma omp parallel for schedule(dynamic) if (overK)
    for (int k = 0; k < nk; ++k) try {
      h[k]->setPotential(vin.v);
      work[k] = davidson(*h[k], opt_.bands, filled[k], accuracy, 40, r.psi[k], r.bands[k]).applications;
    } catch (const std::exception& e) { failure[k] = e.what(); }
    for (const std::string& f : failure) if (!f.empty()) throw Error(f);
    r.times.bands += seconds() - start;

    t = seconds();
    bool enough = true;   // every band that holds electrons was solved accurately
    double smearingSum = 0;
    if (metal()) {
      r.fermi = fermiLevel(opt_.smearing, opt_.width, r.bands, kpoints_, electrons);
      for (int k = 0; k < nk; ++k) {
        int last = 1;
        for (int b = 0; b < opt_.bands; ++b) {
          const double x = (r.fermi - r.bands[k][b]) / opt_.width;
          r.occupations[k][b] = occupation(opt_.smearing, x);
          smearingSum += 2 * kpoints_[k].weight * opt_.width * smearingEnergy(opt_.smearing, x);
          if (std::fabs(r.occupations[k][b]) > 1e-6) last = b + 1;
        }
        enough = enough && last <= filled[k];
        filled[k] = last;
      }
    }
    const Eigen::Index n = static_cast<Eigen::Index>(fft_.size());
    Eigen::VectorXd rho = Eigen::VectorXd::Zero(n);
    std::vector<double> kinetic(nk), nonlocal(nk);
#pragma omp parallel for schedule(static) if (overK)
    for (int k = 0; k < nk; ++k) {
      const Eigen::VectorXd w = 2 * kpoints_[k].weight * r.occupations[k].head(filled[k]);
      const Eigen::MatrixXcd psi = r.psi[k].leftCols(filled[k]);
      Eigen::VectorXd mine = Eigen::VectorXd::Zero(n);
      h[k]->addDensity(psi, w, mine);
      kinetic[k] = h[k]->kineticEnergy(psi, w);
      nonlocal[k] = h[k]->nonlocalEnergy(psi, w);
#pragma omp critical(pw_sum)
      rho += mine;
    }
    Eigen::VectorXcd grid = rho.cast<cplx>();
    fft_.toReciprocal(grid.data(), &g_.reach);
    Eigen::VectorXcd out(in.size());
    for (Eigen::Index i = 0; i < out.size(); ++i) out[i] = grid[static_cast<Eigen::Index>(g_.grid[i])];
    symmetrise(operations_, g_, fft_, out);
    r.times.density += seconds() - t;

    t = seconds();
    Potential vout = potential(out);
    r.times.potential += seconds() - t;
    Energies e;
    double bandSum = 0;
    for (int k = 0; k < nk; ++k) {
      e.kinetic += kinetic[k];
      e.nonlocal += nonlocal[k];
      bandSum += 2 * kpoints_[k].weight * r.bands[k].dot(r.occupations[k]);
    }
    const double volume = crystal_.cell.volume;
    e.local = volume * out.dot(vlocal_).real();
    e.hartree = vout.hartree;
    e.xc = vout.xc;
    e.ewald = ewald_;
    e.smearing = smearingSum;
    r.energy = e;
    // The smearing energy is w dF/dw, so F = E(0) + c w^n gives E(0) = F - (w dF/dw)/n.
    r.zeroWidth = e.total() - e.smearing / smearingOrder(opt_.smearing);
    // Harris-Foulkes: vhxc and the input density both on the grid.
    Eigen::VectorXcd inGrid = Eigen::VectorXcd::Zero(n);
    for (Eigen::Index i = 0; i < in.size(); ++i) inGrid[static_cast<Eigen::Index>(g_.grid[i])] = in[i];
    fft_.toReal(inGrid.data(), &g_.reach);
    r.harris = bandSum - vin.vhxc.dot(inGrid.real()) * volume / static_cast<double>(n) + vin.hartree + vin.xc + ewald_ + smearingSum;
    r.rho = out;
    r.potential = vin.v;
    r.iterations = it;

    Iteration info;
    info.number = it;
    info.total = e.total();
    info.error = electrostaticNorm(crystal_.cell, g_, out - in);
    for (double x : work) info.applications += x / (nk * opt_.bands);
    info.seconds = seconds() - start;
    if (report) report(info);
    // A small change of a density from rough bands proves nothing.
    if (enough && info.error < opt_.tolerance && accuracy * electrons <= opt_.tolerance) { r.converged = true; break; }
    // Coarser bands put noise into the density that the mixing cannot tell from its own steps.
    accuracy = std::max(finest, std::min(accuracy, 0.01 * info.error / electrons));
    in = mixer.next(in, out);
    t = seconds();
    vin = potential(in);
    r.times.potential += seconds() - t;
  }
  return r;
}

}  // namespace pw
