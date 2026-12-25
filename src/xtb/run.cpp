// SPDX-License-Identifier: ECL-2.0
#include "run.hpp"

#include "../qm/geomout.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <ostream>
#include <stdexcept>
#ifdef _OPENMP
#include <omp.h>
#endif

namespace eccextb {
namespace {
// Of the charges while the geometry moves; the last energy uses the tight one.
const double kLooseTolerance = 1e-6;
const double kHessianStep = 0.005;  // bohr

qm::Molecule toQm(const Molecule& m) {
  qm::Molecule out;
  out.charge = m.charge;
  out.multiplicity = 1 + m.unpaired;
  for (int a = 0; a < m.size(); ++a) {
    qm::Atom atom;
    atom.Z = m.z[a];
    for (int k = 0; k < 3; ++k) atom.x[k] = m.xyz(k, a);
    out.atoms.push_back(atom);
  }
  return out;
}

void setPositions(Molecule& m, const qm::Molecule& from) {
  for (int a = 0; a < m.size(); ++a)
    for (int k = 0; k < 3; ++k) m.xyz(k, a) = from.atoms[a].x[k];
}

std::vector<double> flat(const Eigen::Matrix3Xd& g) { return {g.data(), g.data() + g.size()}; }

void writeResult(std::ostream& os, const Molecule& mol, const Result& r) {
  os << std::fixed << std::setprecision(12);
  os << "energy_total " << r.e.total() << "\nenergy_dispersion " << r.e.dispersion << "\n";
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
        "# The method is GFN2-xTB by C. Bannwarth, S. Ehlert and S. Grimme. Please cite them:\n"
        "# J. Chem. Theory Comput. 2019, 15, 1652, doi:10.1021/acs.jctc.8b01176\n"
        "format_version 1\nprogram ecce-se 0.1\n";
  os << "runtype " << (run.optimize ? run.frequencies ? "optfreq" : "optimize"
                                    : run.frequencies ? "frequency" : "energy") << "\n";
  os << "method GFN2-xTB\ncharge " << mol.charge << "\nmultiplicity " << mol.unpaired + 1 << "\n";

  Eigen::VectorXd state;
  bool converged = true;
  if (run.optimize) {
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
  writeResult(os, mol, r);
  if (!run.xyzFile.empty()) {
    std::ofstream xyz(run.xyzFile);
    xyz << mol.size() << "\nenergy " << std::fixed << std::setprecision(10) << r.e.total() << "\n";
    for (int a = 0; a < mol.size(); ++a) {
      xyz << qm::element_symbol(mol.z[a]);
      for (int k = 0; k < 3; ++k) xyz << " " << mol.xyz(k, a) * kBohrInAngstrom;
      xyz << "\n";
    }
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
