// SPDX-License-Identifier: ECL-2.0
#include "run.hpp"

#include "../qm/geomout.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <ostream>
#include <sstream>
#include <stdexcept>
#ifdef _OPENMP
#include <omp.h>
#endif

namespace eccextb {
namespace {
// Of the charges while the geometry moves; the last energy uses the tight one.
const double kLooseTolerance = 1e-6;
const double kHessianStep = 0.005;  // bohr


void setPositions(Molecule& m, const qm::Molecule& from) {
  for (int a = 0; a < m.size(); ++a)
    for (int k = 0; k < 3; ++k) m.xyz(k, a) = from.atoms[a].x[k];
}

std::vector<double> flat(const Eigen::Matrix3Xd& g) { return {g.data(), g.data() + g.size()}; }

void writeResult(std::ostream& os, const Molecule& mol, const Options& opt, const Result& r) {
  os << std::fixed << std::setprecision(12);
  os << "energy_total " << r.e.total() << "\nenergy_dispersion " << r.e.dispersion << "\n";
  if (opt.epsilon > 0) {  // the keys of ecce-qm
    std::ostringstream eps;
    eps << std::fixed << std::setprecision(1) << opt.epsilon;
    std::string name = opt.solvent;
    if (name == "epsilon") name = "\xCE\xB5 = " + eps.str();
    else name[0] = char(std::toupper(static_cast<unsigned char>(name[0])));
    if (opt.solvent == "dmso") name = "DMSO";
    std::ostringstream full;
    full << opt.epsilon;
    os << "solvent " << opt.solvent << "\nsolvent_epsilon " << full.str() << "\nsolvation_energy " << r.e.solvation
       << "\nsolvation_energy_kjmol " << r.e.solvation * 2625.4996394799 << "\nsolvent_model CPCM, " << name << "\n";
  }
  os << "dipole_debye";
  for (int k = 0; k < 3; ++k) os << " " << r.dipole[k] * qm::kDebyePerAu;
  os << " " << r.dipole.norm() * qm::kDebyePerAu << "\n";
  os << std::setprecision(10);
  os << "begin atoms  # index symbol Z x y z (angstrom) mulliken_net_charge\n";
  for (int a = 0; a < mol.size(); ++a) {
    os << a + 1 << " " << qm::element_symbol(mol.z[a]) << " " << mol.z[a];
    for (int k = 0; k < 3; ++k) os << " " << mol.xyz(k, a) * kBohrInAngstrom;
    os << " " << r.charges[a] << "\n";
  }
  os << "end atoms\n";
  os << "begin orbitals restricted  # index energy(hartree) occupation\n";
  for (int i = 0; i < r.orbitalEnergies.size(); ++i)
    os << i + 1 << " " << r.orbitalEnergies[i] << " " << r.occupations[i] << "\n";
  os << "end orbitals\n";
}
struct NoCharges : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// The charges of a neighbouring geometry can lead the cycle astray, so a
// failure is tried once more from none.  What a cycle that never settled leaves
// is no energy: the caller gets an exception, not a number.
Result settled(const Molecule& mol, const Options& opt, Eigen::VectorXd& state, std::ostream& os) {
  const bool started = state.size() > 0;
  Result r = singlePoint(mol, opt, &state);
  if (!r.converged && started) {
    state.resize(0);
    r = singlePoint(mol, opt, &state);
  }
  if (r.converged) return r;
  state.resize(0);
  os << "progress scf cycle=" << r.iterations << " converged=no\n";
  throw NoCharges("the charges did not converge");
}

// One optimisation of the conformer search: silent, and a failure is no error.
Optimised relax(const Molecule& start, const Options& options, bool coarse, int maxSteps) {
  Optimised out;
  out.mol = start;
  qm::OptOptions geo;
  geo.set_convergence("tight");
  if (coarse) {
    geo.max_grad = 3e-3; geo.rms_grad = 1e-3; geo.max_step = 3e-2; geo.rms_step = 1.5e-2; geo.d_energy = 5e-5;
  }
  geo.min_curvature = 0.005;
  geo.hessian_memory = 20;
  geo.gradient_suffices = 0.6;
  geo.max_steps = maxSteps > 0 ? maxSteps : std::max(200, 3 * start.size());
  Options opt = options;
  opt.tolerance = std::max(opt.tolerance, coarse ? 1e-5 : kLooseTolerance);
  Eigen::VectorXd state;
  std::ostringstream unused;
  try {
    const qm::OptResult r = qm::optimize_geometry(toQm(start), geo, [&](const qm::Molecule& m) {
      setPositions(out.mol, m);
      const Result p = settled(out.mol, opt, state, unused);
      return qm::OptEval{p.e.total(), flat(p.gradient), p.iterations, p.converged};
    }, [](const qm::OptStep&) {});
    setPositions(out.mol, r.mol);
    out.energy = r.energy;
    out.converged = r.converged;
  } catch (const NoCharges&) {
    out.energy = 0;
  }
  return out;
}
}  // namespace

int runAndReport(const Molecule& start, const Options& options, const RunOptions& run, std::ostream& os) try {
  const auto began = std::chrono::steady_clock::now();
  Molecule mol = start;
  Options opt = options;
  opt.gradient = true;
  if (mol.unpaired < 0) {  // the output names the multiplicity
    int electrons = -mol.charge;
    for (int z : mol.z) electrons += z;  // the core holds an even number
    mol.unpaired = std::abs(electrons) % 2;
  }
  os << "# ecce-se output, in ecce-qm's format version 1\n"
        "# Method: GFN2-xTB. Reference: C. Bannwarth, S. Ehlert, S. Grimme,\n"
        "# J. Chem. Theory Comput. 2019, 15, 1652-1671, doi:10.1021/acs.jctc.8b01176\n"
        "format_version 1\nprogram ecce-se 0.1\n";
  os << "runtype " << (run.conformers ? "conformers" : run.optimize ? run.frequencies ? "optfreq" : "optimize"
                                    : run.frequencies ? "frequency" : "energy") << "\n";
  os << "method GFN2-xTB\ncharge " << mol.charge << "\nmultiplicity " << mol.unpaired + 1 << "\n";

  if (run.frequencies)  // before the hours of an optimisation and the displacements
    for (int z : mol.z) {
      try { qm::isotope_mass(z); } catch (const std::exception&) {
        throw std::runtime_error("no frequencies for a molecule with " + std::string(qm::element_symbol(z)) +
                                 ": the program has isotope masses up to krypton (Kr) only");
      }
    }

  Eigen::VectorXd state;
  bool converged = true;
  std::vector<Conformer> conformers;
  if (run.conformers) {
    conformers = searchConformers(mol, run.search, [&](const Molecule& m, bool coarse) {
      return relax(m, opt, coarse, run.maxSteps);
    }, os);
    mol = conformers[0].mol;
  } else if (run.optimize) {
    qm::OptOptions geo;
    geo.set_convergence(run.convergence);
    geo.min_curvature = 0.005;
    geo.hessian_memory = 20;
    geo.gradient_suffices = 0.6;
    geo.max_steps = run.maxSteps > 0 ? run.maxSteps : std::max(200, 3 * mol.size());
    Options loose = opt;
    loose.tolerance = std::max(opt.tolerance, kLooseTolerance);
    const auto evaluate = [&](const qm::Molecule& m) {
      setPositions(mol, m);
      const Result r = settled(mol, loose, state, os);
      return qm::OptEval{r.e.total(), flat(r.gradient), r.iterations, r.converged};
    };
    const qm::OptResult res = qm::optimize_geometry(toQm(mol), geo, evaluate, [&](const qm::OptStep& st) {
      qm::write_opt_step(os, st);
      qm::write_progress_opt(os, st, geo);
    });
    setPositions(mol, res.mol);
    converged = res.converged;
    qm::write_progress_opt_end(os, res.evaluations, res.converged);
    os << "opt_converged " << (res.converged ? 1 : 0) << "\nopt_evaluations " << res.evaluations << "\n";
  }

  const Result r = settled(mol, opt, state, os);
  writeResult(os, mol, opt, r);
  if (!run.xyzFile.empty()) {
    std::ofstream xyz(run.xyzFile);
    const auto frame = [&](const Molecule& m, double energy) {
      xyz << m.size() << "\nenergy " << std::fixed << std::setprecision(10) << energy << "\n";
      for (int a = 0; a < m.size(); ++a) {
        xyz << qm::element_symbol(m.z[a]);
        for (int k = 0; k < 3; ++k) xyz << " " << m.xyz(k, a) * kBohrInAngstrom;
        xyz << "\n";
      }
    };
    if (conformers.empty()) frame(mol, r.e.total());
    for (const Conformer& c : conformers) frame(c.mol, c.energy);
    if (!xyz.flush()) throw std::runtime_error("cannot write " + run.xyzFile);
  }

  if (run.frequencies) {
    int workers = 1;
#ifdef _OPENMP
    workers = omp_get_max_threads();
#endif
    const qm::Molecule at = toQm(mol);
    const auto evaluate = [&](const qm::Molecule& m) {
      Molecule moved = mol;
      setPositions(moved, m);
      Eigen::VectorXd own = state;
      const Result p = singlePoint(moved, opt, &own);
      if (!p.converged) throw NoCharges("the charges did not converge at a displaced geometry");
      qm::PointEval out;
      out.grad = flat(p.gradient);
      for (int k = 0; k < 3; ++k) out.dipole[k] = p.dipole[k];
      return out;
    };
    const int every = std::max(1, 6 * mol.size() / 100);
    const qm::Derivatives d = qm::finite_difference_derivatives(
        at, kHessianStep, evaluate,
        [&](int k, int n) { if (k % every == 0 || k == n) qm::write_progress_freq(os, k, n); }, workers, 1);
    qm::FrequencyOutput f;
    f.vib = qm::analyse_vibrations(at, d);
    f.thermo = qm::thermochemistry(at, f.vib, 298.15, 1.0, 0);
    f.step = kHessianStep;
    f.max_gradient = r.gradient.cwiseAbs().maxCoeff();
    f.hessian = d.hessian;
    qm::write_progress_freq_end(os, 6 * mol.size(), f);
    qm::write_frequency_blocks(os, f, at, r.e.total());
  }
  os << std::fixed << std::setprecision(2) << "wall_seconds "
     << std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count() << "\n";
  if (!converged) os << "not_converged geometry\n";
  os << "end_of_output\n";
  return converged ? 0 : 2;
} catch (const NoCharges& e) {
  os << "# " << e.what() << "\nnot_converged charges\nend_of_output\n";
  return 2;
}
}  // namespace eccextb
