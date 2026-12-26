#include "scf.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <random>
#include <string>
#ifdef _OPENMP
#include <omp.h>
#endif

#include "dispersion.hpp"
#include "ewald.hpp"
#include "gpu_scf.hpp"

namespace pw {
namespace {

double seconds() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

int filledBands(double electrons) { return static_cast<int>(std::ceil(electrons / 2 - 1e-6)); }

// Electrons of one spin, which need not be a whole number.
double electronsOf(const ScfOptions& o, double electrons, int spin) {
  return 0.5 * (electrons + (spin ? -1 : 1) * o.totalMoment.value_or(0));
}

ScfOptions completed(ScfOptions o, const Crystal& c) {
  if (o.densityCutoff <= 0) o.densityCutoff = 4 * o.cutoff;
  if (!o.grid[0]) o.grid = fftDimensions(o.waveCell ? *o.waveCell : c.cell, o.densityCutoff);
  const double electrons = c.electrons();
  if (electrons < 1e-6) throw Error("the charge leaves the cell without electrons");
  const int half = filledBands(electrons);
  const bool metal = o.smearing != Smearing::None;
  int most = half;
  if (o.spin) {
    if (!metal && !o.totalMoment) throw Error("spin without a smearing needs total_moment: the number of unpaired electrons per cell");
    o.startMoments.resize(c.species.size(), 0);
    for (std::size_t s = 0; s < c.species.size(); ++s)
      if (std::fabs(o.startMoments[s]) > c.species[s].pseudo.zValence) throw Error("start_moment of " + c.species[s].name + " is larger than its valence electrons allow");
    if (o.totalMoment) {
      if (std::fabs(*o.totalMoment) > electrons + 1e-9) throw Error("total_moment is larger than the number of electrons");
      for (int s : {0, 1}) {
        const double n = electronsOf(o, electrons, s);
        if (!metal && std::fabs(n - std::round(n)) > 1e-6)
          throw Error("total_moment does not go with the number of electrons, which is " + std::string(std::lround(electrons) % 2 ? "odd" : "even"));
        most = std::max(most, static_cast<int>(std::ceil(n - 1e-6)));
      }
    }
  } else if (!metal && std::fabs(electrons - 2.0 * half) > 1e-6)
    throw Error("the cell has an odd number of electrons, so a band is half filled: "
                "add 'smearing cold' for a metal or 'spin yes' for unpaired electrons");
  if (!o.bands) o.bands = metal ? std::max(most + 4, static_cast<int>(std::ceil(0.6 * electrons))) : most + 1;
  if (o.bands < most) throw Error("bands: " + std::to_string(most) + " are needed for the electrons");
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
  for (int s : {0, 1})
    occupied_[s] = opt_.totalMoment ? static_cast<int>(std::ceil(electronsOf(opt_, crystal_.electrons(), s) - 1e-6)) : filledBands(crystal_.electrons());
  operations_ = keepingPoints(keepingGrid(opt_.operations, opt_.grid), opt_.kpoints);
  kpoints_ = irreducible(opt_.kpoints, operations_);
  if (opt_.spin) {
    for (KPoint& k : kpoints_) k.weight /= 2;
    const std::vector<KPoint> up = kpoints_;
    kpoints_.insert(kpoints_.end(), up.begin(), up.end());
  }
  // In a compressed cell the waves chosen in another one are shorter than the cutoff says.
  double shortest = 1;
  if (opt_.waveCell) shortest = (crystal_.cell.b.transpose() * opt_.waveCell->b.transpose().inverse()).operatorNorm();
  tables_ = tabulate(crystal_, shortest * std::sqrt(2 * opt_.cutoff));
  const Eigen::Index n = static_cast<Eigen::Index>(g_.size());
  vlocal_ = rhoCore_ = rhoStart_ = Eigen::VectorXcd::Zero(n);
  if (opt_.spin) magnetisationStart_ = rhoStart_;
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
    if (opt_.spin)
      magnetisationStart_ += opt_.startMoments[s] / sp.pseudo.zValence * scale * structure.cwiseProduct(onShells(g_, [&](double q) { return f.rhoAtom(q); }).cast<cplx>());
    rhoStart_ += scale * structure.cwiseProduct(onShells(g_, [&](double q) { return f.rhoAtom(q); }).cast<cplx>());
  }
  if (crystal_.charge != 0) {   // the electrons of the start are those of the charged cell
    const double all = crystal_.electrons() / (crystal_.electrons() + crystal_.charge);
    rhoStart_ *= all;
    if (opt_.spin) magnetisationStart_ *= all;
  }
  std::vector<Vector3d> r;
  std::vector<double> z;
  for (const Atom& a : crystal_.atoms) { r.push_back(a.r); z.push_back(crystal_.species[a.species].pseudo.zValence); }
  ewald_ = ewaldEnergy(crystal_.cell, r, z);
  if (opt_.dispersion) dispersion_ = dispersionEnergy(crystal_, opt_.functional);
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

PlaneWaveSystem::Potential PlaneWaveSystem::potential(const Eigen::VectorXcd& rho, const Eigen::VectorXcd& magnetisation, bool energiesOnly) const {
  Potential p;
  const Eigen::VectorXcd all = rho + rhoCore_;
  XcResult xc = opt_.spin ? exchangeCorrelation(opt_.functional, crystal_.cell, fft_, g_, all, magnetisation, nullptr, energiesOnly)
                          : exchangeCorrelation(opt_.functional, crystal_.cell, fft_, g_, all, nullptr, energiesOnly);
  p.xc = xc.energy;
  p.hartree = electrostaticNorm(crystal_.cell, g_, rho);
  if (energiesOnly) return p;
  // The Hartree potential as the real part, that of the ions as the imaginary part.
  Eigen::VectorXcd both = Eigen::VectorXcd::Zero(static_cast<Eigen::Index>(fft_.size()));
  for (Eigen::Index i = 0; i < rho.size(); ++i)   // G = 0 cancels against the ions
    both[static_cast<Eigen::Index>(g_.grid[i])] = (i ? 4 * kPi / g_.q2[i] * rho[i] : cplx(0)) + cplx(0, 1) * vlocal_[i];
  fft_.toReal(both.data(), &g_.reach);
  p.vhxc = both.real() + xc.v;
  p.v = p.vhxc + both.imag();
  if (opt_.spin) {
    p.vhxcDown = both.real() + xc.vDown;
    p.vDown = p.vhxcDown + both.imag();
  }
  return p;
}

ScfResult PlaneWaveSystem::run(const std::function<void(const Iteration&)>& report, const ScfStart* from) const {
  ScfResult r;
  double t = seconds();
  const int nk = static_cast<int>(kpoints_.size());
  const double electrons = crystal_.electrons();
  r.occupied = occupied_[0];
  r.bands.resize(nk);
  r.occupations.assign(nk, Eigen::VectorXd::Zero(opt_.bands));
  for (int k = 0; k < nk; ++k) r.occupations[k].head(occupied_[spinOf(k)]).setOnes();   // stays so without smearing
  // Bands per k-point that hold electrons and must be accurate.
  std::vector<int> filled(nk);
  for (int k = 0; k < nk; ++k) filled[k] = metal() ? opt_.bands : occupied_[spinOf(k)];
  r.psi.resize(nk);
  std::vector<std::unique_ptr<Hamiltonian>> h(nk);
  // Threads over k-points; a few k-points leave them to the bands instead.
  const bool overK = nk >= threads();
#pragma omp parallel for schedule(dynamic) if (overK)
  for (int k = 0; k < nk; ++k) {
    h[k] = std::make_unique<Hamiltonian>(hamiltonian(kpoints_[k].f));
    r.psi[k] = from ? (from->psi ? *from->psi : from->result->psi)[k] : startingBands(*h[k], opt_.bands);
  }
  r.times.setup = setupSeconds_ + seconds() - t;

  Mixer mixer(crystal_.cell, g_, opt_.mixing, opt_.kerker, opt_.spin);
  Eigen::VectorXcd inMoment = magnetisationStart_;   // empty without spin, as all its likes
  if (from && opt_.spin) inMoment = from->result->magnetisation * (from->system->crystal_.cell.volume / crystal_.cell.volume);
  Eigen::VectorXcd in = rhoStart_;
  // The free atoms' part of the density moves with the atoms; the rest keeps its coefficients.
  if (from) in += (from->result->rho - from->system->rhoStart_) * (from->system->crystal_.cell.volume / crystal_.cell.volume);
  t = seconds();
  Potential vin = potential(in, inMoment);
  r.times.potential += seconds() - t;
  // Early iterations run in single precision; ECCE_PW_SINGLE=0 keeps all of them in double, for tests.
  static const char* const kAsked = std::getenv("ECCE_PW_SINGLE");
  static const bool kSingle = !kAsked || std::string(kAsked) != "0";
  std::unique_ptr<CardScf> card = opt_.maxIterations > 5 ? CardScf::start(h, opt_.bands, opt_.device) : nullptr;
  double accuracy = from ? 1e-7 : 1e-3;                            // of the bands, as |residual|^2
  const double finest = std::max(1e-14, 0.01 * opt_.tolerance / electrons);
  for (int it = 1; it <= opt_.maxIterations; ++it) {
    const double start = seconds();
    // Never in the last iteration (see the test for convergence): its bands are the result.
    const bool single = kSingle && accuracy >= 1e-10 && accuracy * electrons > opt_.tolerance;
    std::vector<double> work(nk, 0);
    std::vector<char> solved(nk, 1);
    for (int k = 0; k < nk; ++k) h[k]->setPotential(spinOf(k) ? vin.vDown : vin.v);
    const auto onProcessor = [&] {
      std::vector<std::string> failure(nk);
#pragma omp parallel for schedule(dynamic) if (overK)
      for (int k = 0; k < nk; ++k) try {
        const DavidsonResult d = davidson(*h[k], opt_.bands, filled[k], accuracy, 40, r.psi[k], r.bands[k], single);
        work[k] = d.applications;
        solved[k] = d.converged;
      } catch (const std::exception& e) { failure[k] = e.what(); }
      for (const std::string& f : failure) if (!f.empty()) throw Error(f);
    };
    bool onCard = card && card->solve(opt_.bands, filled, accuracy, r.psi, r.bands, work);
    if (!onCard) { card.reset(); onProcessor(); }
    r.times.bands += seconds() - start;

    t = seconds();
    // Every band that holds electrons was solved accurately. Bands that start far away (after a card failed) may take a second iteration.
    bool enough = std::find(solved.begin(), solved.end(), 0) == solved.end();
    // Bands in the density: all that hold any charge. Leaving out those with little would
    // lose electrons, and the energy would jump as a band passes the limit.
    std::vector<int> holding = filled;
    double smearingSum = 0;
    if (metal()) {
      if (opt_.totalMoment) {
        const std::size_t half = r.bands.size() / 2;
        const std::vector<KPoint> points(kpoints_.begin(), kpoints_.begin() + half);
        for (int s : {0, 1})
          (s ? r.fermiDown : r.fermi) = fermiLevel(opt_.smearing, opt_.width, {r.bands.begin() + s * half, r.bands.begin() + (s + 1) * half}, points,
                                                  electronsOf(opt_, electrons, s));
      } else r.fermi = r.fermiDown = fermiLevel(opt_.smearing, opt_.width, r.bands, kpoints_, electrons);
      for (int k = 0; k < nk; ++k) {
        int last = 1;
        holding[k] = 1;
        for (int b = 0; b < opt_.bands; ++b) {
          const double x = ((spinOf(k) ? r.fermiDown : r.fermi) - r.bands[k][b]) / opt_.width;
          r.occupations[k][b] = occupation(opt_.smearing, x);
          smearingSum += 2 * kpoints_[k].weight * opt_.width * smearingEnergy(opt_.smearing, x);
          if (std::fabs(r.occupations[k][b]) < 1e-15) r.occupations[k][b] = 0;
          else holding[k] = b + 1;
          if (std::fabs(r.occupations[k][b]) > 1e-6) last = b + 1;
        }
        enough = enough && last <= filled[k];
        filled[k] = last;
      }
    }
    const Eigen::Index n = static_cast<Eigen::Index>(fft_.size());
    Eigen::VectorXd rho = Eigen::VectorXd::Zero(n), rhoDown = Eigen::VectorXd::Zero(opt_.spin ? n : 0);
    std::vector<double> kinetic(nk), nonlocal(nk);
    const auto weights = [&](int k) { return Eigen::VectorXd(2 * kpoints_[k].weight * r.occupations[k].head(holding[k])); };
    for (int k = 0; k < nk && onCard; ++k) onCard = card->density(k, weights(k), spinOf(k) ? rhoDown : rho, kinetic[k], nonlocal[k]);
    if (onCard) onCard = card->plausible((rho.sum() + rhoDown.sum()) * crystal_.cell.volume / static_cast<double>(n), electrons);
    if (card && !onCard) {
      // It failed after the bands. The occupations came from its bands: the processor does the whole iteration again.
      card.reset();
      --it;
      continue;
    }
#pragma omp parallel for schedule(static, 1) ordered if (overK)
    for (int k = 0; k < (onCard ? 0 : nk); ++k) {
      const Eigen::VectorXd w = weights(k);
      const Eigen::MatrixXcd psi = r.psi[k].leftCols(holding[k]);
      Eigen::VectorXd mine = Eigen::VectorXd::Zero(n);
      h[k]->addDensity(psi, w, mine);
      kinetic[k] = h[k]->kineticEnergy(psi, w);
      nonlocal[k] = h[k]->nonlocalEnergy(psi, w);
      // In a fixed order, not that in which the threads finish: the same input gives the same digits.
#pragma omp ordered
      (spinOf(k) ? rhoDown : rho) += mine;
    }
    const auto inG = [&](const Eigen::VectorXd& onGrid) {
      Eigen::VectorXcd grid = onGrid.cast<cplx>(), c(in.size());
      fft_.toReciprocal(grid.data(), &g_.reach);
      for (Eigen::Index i = 0; i < c.size(); ++i) c[i] = grid[static_cast<Eigen::Index>(g_.grid[i])];
      symmetrise(operations_, g_, fft_, c);
      return c;
    };
    const auto onGrid = [&](const Eigen::VectorXcd& c) {
      Eigen::VectorXcd grid = Eigen::VectorXcd::Zero(n);
      for (Eigen::Index i = 0; i < c.size(); ++i) grid[static_cast<Eigen::Index>(g_.grid[i])] = c[i];
      fft_.toReal(grid.data(), &g_.reach);
      return Eigen::VectorXd(grid.real());
    };
    Eigen::VectorXcd outMoment;
    if (opt_.spin) {
      outMoment = inG(rho - rhoDown);
      rho += rhoDown;
    }
    const Eigen::VectorXcd out = inG(rho);
    r.times.density += seconds() - t;

    t = seconds();
    const Potential vout = potential(out, outMoment, true);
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
    e.dispersion = dispersion_;
    e.smearing = smearingSum;
    r.energy = e;
    // The smearing energy is w dF/dw, so F = E(0) + c w^n gives E(0) = F - (w dF/dw)/n.
    r.zeroWidth = e.total() - e.smearing / smearingOrder(opt_.smearing);
    // Harris-Foulkes: vhxc and the input density both on the grid.
    const Eigen::VectorXd inGrid = onGrid(in);
    double inPotential = vin.vhxc.dot(inGrid);
    if (opt_.spin) inPotential = 0.5 * (vin.vhxc + vin.vhxcDown).dot(inGrid) + 0.5 * (vin.vhxc - vin.vhxcDown).dot(onGrid(inMoment));
    r.harris = bandSum - inPotential * volume / static_cast<double>(n) + vin.hartree + vin.xc + ewald_ + dispersion_ + smearingSum;
    r.rho = out;
    r.potential = vin.v;
    if (opt_.spin) {
      r.potentialDown = vin.vDown;
      r.magnetisation = outMoment;
      r.moment = volume * outMoment[0].real();
      r.absoluteMoment = volume / static_cast<double>(n) * onGrid(outMoment).cwiseAbs().sum();
    }
    r.iterations = it;
    if (onCard) { r.card = card->name(); ++r.cardIterations; }

    Iteration info;
    info.number = it;
    info.total = e.total();
    info.error = electrostaticNorm(crystal_.cell, g_, out - in);
    if (opt_.spin) {
      info.error += magneticNorm(crystal_.cell, outMoment - inMoment);
      info.moment = r.moment;
    }
    for (double x : work) info.applications += x / (nk * opt_.bands);
    info.seconds = seconds() - start;
    if (report) report(info);
    // A small change of a density from rough bands proves nothing.
    if (!onCard && enough && info.error < opt_.tolerance && accuracy * electrons <= std::max(opt_.tolerance, finest * electrons)) { r.converged = true; break; }
    // Coarser bands put noise into the density that the mixing cannot tell from its own steps.
    accuracy = std::max(finest, std::min(accuracy, 0.01 * info.error / electrons));
    if (onCard && (!card->goesOn(info.error, electrons, opt_.tolerance) || it + 3 > opt_.maxIterations)) {
      card->finish(r.psi);
      card.reset();
    }
    if (opt_.spin) {
      Eigen::VectorXcd both(2 * in.size()), bothOut(2 * in.size());
      both << in, inMoment;
      bothOut << out, outMoment;
      both = mixer.next(both, bothOut);
      in = both.head(in.size());
      inMoment = both.tail(in.size());
    } else in = mixer.next(in, out);
    t = seconds();
    vin = potential(in, inMoment);
    r.times.potential += seconds() - t;
  }
  return r;
}

}  // namespace pw
