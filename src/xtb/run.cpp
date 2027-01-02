// SPDX-License-Identifier: ECL-2.0
#include "run.hpp"

#include "cluster.hpp"
#include "../qm/geomout.hpp"
#include "../qm/tscheck.hpp"
#include "../qm/tspath.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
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
// A bond made or broken longer than this times its covalent sum at either end:
// the ends are too far apart for a path that holds the reacting bonds.
const double kFarBond = 3.5;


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
  // ecce-qm's block: atoms counted from 0, distance in angstrom.
  const std::streamsize precision = os.precision(4);
  os << "begin bond_orders mayer  # index index symbol symbol distance(angstrom) order, orders above 0.1\n";
  for (int a = 0; a < r.bondOrders.rows(); ++a)
    for (int b = a + 1; b < r.bondOrders.cols(); ++b)
      if (r.bondOrders(a, b) > 0.1)
        os << a << " " << b << " " << qm::element_symbol(mol.z[a]) << " " << qm::element_symbol(mol.z[b]) << " "
           << (mol.xyz.col(a) - mol.xyz.col(b)).norm() * kBohrInAngstrom << " " << r.bondOrders(a, b) << "\n";
  os << "end bond_orders\n";
  os.precision(precision);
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
  if (start.size() == 1) {  // a lone atom has nothing to optimise: the energy is the result
    Options opt = options;
    opt.tolerance = std::max(opt.tolerance, kLooseTolerance);
    Eigen::VectorXd state;
    std::ostringstream unused;
    try {
      out.energy = settled(start, opt, state, unused).e.total();
      out.converged = true;
    } catch (const NoCharges&) {
      out.energy = 0;
    }
    return out;
  }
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
    for (int z : mol.z) electrons += z;  // all of them, the cores included
    mol.unpaired = std::abs(electrons) % 2;
  }
  os << "# ecce-se output, in ecce-qm's format version 1\n"
        "# Method: GFN2-xTB. Reference: C. Bannwarth, S. Ehlert, S. Grimme,\n"
        "# J. Chem. Theory Comput. 2019, 15, 1652-1671, doi:10.1021/acs.jctc.8b01176\n"
        "format_version 1\nprogram ecce-se 0.1\n";
  os << "runtype " << (run.conformers ? "conformers" : run.protonate ? "protonate" : run.tautomerize ? "tautomerize" : run.solvate ? "solvate" : run.ts ? "ts" : run.irc ? "irc" : run.optimize
                                    ? run.frequencies ? "optfreq" : "optimize" : run.frequencies ? "frequency" : "energy") << "\n";
  os << "method GFN2-xTB\ncharge " << mol.charge << "\nmultiplicity " << mol.unpaired + 1 << "\n";

  if (run.frequencies || run.irc)  // before the hours of an optimisation and the displacements
    for (int z : mol.z) {
      try { qm::isotope_mass(z); } catch (const std::exception&) {
        throw std::runtime_error("no frequencies for a molecule with " + std::string(qm::element_symbol(z)) +
                                 ": its isotope mass is not known");
      }
    }

  Eigen::VectorXd state;
  bool converged = true;
  int status = 0;  // 1: a TS search that ended somewhere else
  std::vector<Conformer> conformers;
  int workers = 1;
#ifdef _OPENMP
  workers = omp_get_max_threads();
#endif
  Options loose = opt;
  loose.tolerance = std::max(opt.tolerance, kLooseTolerance);
  const auto evaluate = [&](const qm::Molecule& m) {
    setPositions(mol, m);
    const Result r = settled(mol, loose, state, os);
    return qm::OptEval{r.e.total(), flat(r.gradient), r.iterations, r.converged};
  };
  // Second derivatives from gradients at displaced geometries, as frequency runs make them.
  bool hessianProgress = true;
  const auto derivatives = [&](const qm::Molecule& at) {
    Molecule base = mol;
    setPositions(base, at);
    Eigen::VectorXd charges0 = state;
    const auto displaced = [&](const qm::Molecule& m) {
      Molecule moved = base;
      setPositions(moved, m);
      Eigen::VectorXd own = charges0;
      const Result p = singlePoint(moved, opt, &own);
      if (!p.converged) throw NoCharges("the charges did not converge at a displaced geometry");
      qm::PointEval out;
      out.grad = flat(p.gradient);
      for (int k = 0; k < 3; ++k) out.dipole[k] = p.dipole[k];
      return out;
    };
    const int every = std::max(1, 6 * base.size() / 100);
    return qm::finite_difference_derivatives(at, kHessianStep, displaced, [&](int k, int n) {
      if (hessianProgress && (k % every == 0 || k == n)) qm::write_progress_freq(os, k, n);
    }, workers, 1);
  };
  const auto hessian = [&](const qm::Molecule& at) { return derivatives(at).hessian; };
  qm::OptOptions geo;
  geo.set_convergence(run.convergence);
  geo.min_curvature = 0.005;
  geo.hessian_memory = 20;
  geo.gradient_suffices = 0.6;
  geo.max_steps = run.maxSteps > 0 ? run.maxSteps : std::max(200, 3 * mol.size());
  geo.constraints = run.constraints;
  int lastStep = 0, stepsBefore = 0;
  const auto onStep = [&](const qm::OptStep& one) {
    qm::OptStep st = one;
    st.index += stepsBefore;
    qm::write_opt_step(os, st);
    qm::write_progress_opt(os, st, geo);
    lastStep = st.index;
  };
  const qm::Molecule inputMol = toQm(mol);
  const qm::Molecule reactant = toQm(run.reactant), product = toQm(run.product);
  qm::OptOptions tsOpt = geo;
  qm::Molecule tsStart = inputMol;  // of the TS search: the guess or the top of the path

  if (run.irc) {
    // The input structure is the transition state; the path leaves it along
    // the imaginary mode in both directions.
    hessianProgress = false;
    const qm::Molecule ts = inputMol;
    const qm::OptEval e0 = evaluate(ts);
    const qm::Mat H0 = hessian(ts);
    const int total = (run.ircDirection == 0 ? 2 : 1) * qm::irc_ceiling(run.ircOptions, static_cast<int>(ts.atoms.size()));
    std::vector<qm::IrcPoint> back, fwd;
    qm::IrcPoint top;
    top.mol = ts;
    top.energy = e0.energy;
    const auto table = [&]() {
      std::vector<qm::IrcPoint> all(back.rbegin(), back.rend());
      all.push_back(top);
      all.insert(all.end(), fwd.begin(), fwd.end());
      return all;
    };
    qm::write_progress_irc(os, 0, total);
    int done = 0;
    std::string ended;
    const auto walk = [&](int sign, std::vector<qm::IrcPoint>& into) {
      std::string why;
      state.resize(0);
      qm::IrcOptions irc = run.ircOptions;
      irc.finish = geo;   // the soft tail optimised as an optimize run would
      qm::irc_path(ts, H0, sign, irc, evaluate, hessian, [&](const qm::IrcPoint& p) {
        into.push_back(p);
        qm::write_irc_table(os, table());
        qm::write_progress_irc(os, ++done, total);
      }, &why);
      os << "irc_end " << (sign > 0 ? "forward" : "backward") << " " << qm::irc_end_word(why) << "\n";
      ended += std::string(ended.empty() ? "" : "; ") + (sign > 0 ? "forward" : "backward") + " " +
               std::to_string(into.size()) + " points, " + why;
    };
    if (run.ircDirection >= 0) walk(+1, fwd);
    if (run.ircDirection <= 0) walk(-1, back);
    const std::vector<qm::IrcPoint> all = table();
    qm::write_irc_table(os, all);
    qm::write_irc_geometries(os, all);
    os << "irc_points " << all.size() << "\n";
    os << "progress irc point=" << done << "/" << total << " ended: " << ended << "\n";
    setPositions(mol, ts);
    state.resize(0);
  } else if (run.scan.on) {
    // Relaxed on an optimisation, rigid on an energy run: every rigid point is
    // the input structure with the coordinate set.
    const bool bond = run.scan.coordinate.kind == qm::GeoConstraint::Bond;
    const double toOut = bond ? kBohrInAngstrom : 180.0 / qm::kPi;
    std::vector<qm::ScanPointOut> points;
    qm::Molecule cur = inputMol;
    qm::write_progress_scan(os, 0, run.scan.points);
    for (int k = 0; k < run.scan.points; ++k) {
      qm::GeoConstraint c = run.scan.coordinate;
      c.value = run.scan.value(k);
      qm::ScanPointOut p;
      p.value = c.value * toOut;
      if (run.optimize) {
        qm::OptOptions held = geo;
        held.constraints.push_back(c);
        lastStep = 0;
        const qm::OptResult res = qm::optimize_geometry(cur, held, evaluate, [&](const qm::OptStep& st) {
          qm::write_opt_step(os, st);
          qm::write_progress_opt(os, st, held);
          lastStep = st.index;
        });
        qm::write_progress_opt_end(os, lastStep, res.converged);
        cur = res.mol;
        p.converged = res.converged;
        converged = converged && res.converged;
      } else {
        cur = qm::set_coordinate_rigid(inputMol, c);
        p.converged = true;
      }
      setPositions(mol, cur);
      p.energy = settled(mol, opt, state, os).e.total();
      points.push_back(p);
      qm::write_scan_geometry(os, k + 1, p.value, cur);
      qm::write_scan_table(os, points, bond);
      qm::write_progress_scan(os, k + 1, run.scan.points);
    }
    if (run.optimize) os << "opt_converged " << (converged ? 1 : 0) << "\n";
  } else if (run.conformers) {
    conformers = searchConformers(mol, run.search, [&](const Molecule& m, bool coarse) {
      return relax(m, opt, coarse, run.maxSteps);
    }, os);
    mol = conformers[0].mol;
  } else if (run.protonate) {
    // The result is a cation: the lowest structure carries charge + 1.
    conformers = protonationSites(mol, run.protonationWindow, [&](const Molecule& m, bool coarse) {
      return relax(m, opt, coarse, run.maxSteps);
    }, os);
    mol = conformers[0].mol;
  } else if (run.tautomerize) {
    conformers = tautomers(mol, run.tautomerWindow, [&](const Molecule& m, bool coarse) {
      return relax(m, opt, coarse, run.maxSteps);
    }, os);
    mol = conformers[0].mol;
  } else if (run.solvate) {
    mol = growShell(mol, run.shellSolvent, run.shellCount, run.search.seed, [&](const Molecule& m, bool coarse) {
      return relax(m, opt, coarse, run.maxSteps);
    }, os).cluster;
  } else if (run.ts) {
    // A Hessian at every step is what makes the walk to a saddle point
    // reliable; it costs 6N gradients, so large molecules update it instead.
    tsOpt.ts_hessian_every = run.tsHessianEvery >= 0 ? run.tsHessianEvery : mol.size() <= 40 ? 1 : 0;
    tsOpt.ts_mode = run.tsMode;
    tsOpt.has_ts_follow = run.hasTsFollow;
    tsOpt.ts_follow = run.tsFollow;
    if (run.twoEnds) {
      const std::string numbering = qm::numbering_warning(reactant, product);
      if (!numbering.empty()) os << "ts_warning " << numbering << "\n";
      if (run.hasGuess) {
        os << "ts_start guess\n";
        tsOpt.ts_direction = qm::path_direction(reactant, product, tsStart);
      } else {
        // The bonds made or broken are held at values stepped from one end
        // towards the other while everything else relaxes, once from each end.
        // Ends that also differ in conformation keep the start's through such a
        // path; an interpolated path turns it unrelaxed, and its highest point
        // is then a rotation rather than the reaction.
        const std::vector<qm::ReactionBond> bonds = qm::reaction_bonds(reactant, product);
        const auto name = [&](int i) { return qm::element_symbol(reactant.atoms[i].Z) + std::to_string(i + 1); };
        std::string far, held, start;
        for (const qm::ReactionBond& b : bonds) {
          held += (held.empty() ? "" : ", ") + name(b.i) + "-" + name(b.j);
          const bool made = b.reactant > b.product;
          const double longest = std::max(b.reactant, b.product);
          // Past this, the held path folds the chain through strained
          // structures and its top is no guess of the saddle point.
          if (longest > kFarBond * b.covalent && far.empty()) {
            char w[600];
            std::snprintf(w, sizeof w,
                          "the ends are too far apart: %s and %s, bonded in the %s, are %.2f A apart in the %s. "
                          "Give both ends in conformations where the reacting atoms face each other (about 3 to 3.5 A "
                          "apart), or a TS guess; a saddle point found from these ends is unlikely to be the one of this reaction",
                          name(b.i).c_str(), name(b.j).c_str(), made ? "product" : "reactant", longest * kBohrInAngstrom,
                          made ? "reactant" : "product");
            far = w;
          }
        }
        if (!far.empty()) os << "ts_warning " << far << "\n";
        const int images = run.tsImages;
        qm::TsPath path;
        std::vector<double> energy;
        if (!bonds.empty() && far.empty()) {
          double best = 0;
          int done = 0;
          qm::write_progress_path(os, 0, 2 * (images - 1));
          for (int side = 0; side < 2; ++side) {
            const bool fromReactant = side == 0;
            std::vector<qm::Molecule> way{fromReactant ? reactant : product};
            state.resize(0);
            std::vector<double> e{evaluate(way[0]).energy};
            for (int k = 1; k < images; ++k) {
              qm::OptOptions hold = geo;
              // The last image is the other end as this path reaches it, relaxed freely.
              for (const qm::ReactionBond& b : bonds) {
                if (k == images - 1) continue;
                // A long bond counts from twice the covalent sum: the way
                // from farther out is bending, not the reaction.
                const double cap = 2 * b.covalent;
                const double a = std::min(fromReactant ? b.reactant : b.product, cap);
                const double z = std::min(fromReactant ? b.product : b.reactant, cap);
                qm::GeoConstraint c;
                c.kind = qm::GeoConstraint::Bond;
                c.atoms[0] = b.i;
                c.atoms[1] = b.j;
                c.has_value = true;
                c.value = a + (z - a) * k / (images - 1);
                hold.constraints.push_back(c);
              }
              const qm::OptResult res = qm::optimize_geometry(way.back(), hold, evaluate, [](const qm::OptStep&) {});
              way.push_back(res.mol);
              e.push_back(evaluate(res.mol).energy);
              qm::write_progress_path(os, ++done, 2 * (images - 1));
            }
            if (!fromReactant) {
              std::reverse(way.begin(), way.end());
              std::reverse(e.begin(), e.end());
            }
            const qm::TsPath p = qm::path_through(way);
            const qm::PathTop t = qm::path_top(p, e);
            if (t.barrier && (path.images.empty() || e[t.highest] < best)) {
              best = e[t.highest];
              path = p;
              energy = e;
              start = fromReactant ? "reactant" : "product";
            }
          }
          if (!path.images.empty())
            os << "# path: " << held << " held at values stepped from the " << start
               << ", the rest relaxed (the lower of the paths from either end)\n";
        }
        if (path.images.empty()) {
          path = qm::interpolate_path(reactant, product, images);
          qm::write_progress_path(os, 0, images);
          for (int k = 0; k < images; ++k) {
            state.resize(0);  // each point from no charges: those of the last one can lead astray
            energy.push_back(evaluate(path.images[k]).energy);
            qm::write_progress_path(os, k + 1, images);
          }
        }
        const int n = int(path.images.size());
        qm::write_ts_path(os, path.images, path.s, energy);
        const qm::PathTop top = qm::path_top(path, energy);
        if (!top.barrier) {
          const std::string why = std::string("no barrier on the path from reactant to product: ") +
                                  (top.highest == 0 ? "its highest point is the reactant" : top.highest == n - 1
                                   ? "its highest point is the product" : "it does not rise above its ends") +
                                  ". Check both ends, or give a TS guess";
          os << "ts_no_barrier " << why << "\nend_of_output\n";
          return 1;
        }
        os << "ts_start path point " << top.highest + 1 << " of " << n << ", s = " << top.s << " bohr\n";
        tsStart = top.mol;
        tsOpt.ts_direction = top.tangent;
      }
    }
    state.resize(0);
    hessianProgress = false;
    qm::OptResult res = qm::optimize_ts(tsStart, tsOpt, evaluate, hessian, onStep);
    // Ends of high symmetry can lead to a saddle point of higher order, where
    // no force leaves the symmetry: step off along the other imaginary modes.
    for (int again = 0; run.twoEnds && res.converged && again < 2 && lastStep < geo.max_steps; ++again) {
      const qm::VibResult v = qm::analyse_vibrations(res.mol, derivatives(res.mol));
      if (v.n_imaginary < 2) break;
      int keep = 0;
      double best = -1;
      for (int i = 0; i < v.n_imaginary; ++i) {
        const double ov = qm::mode_overlap(reactant, product, res.mol, v.modes.col(i));
        if (ov > best) { best = ov; keep = i; }
      }
      os << "ts_restart " << v.n_imaginary << " imaginary modes after step " << lastStep << ": moved off and searched again\n";
      qm::Molecule off = res.mol;
      for (int i = 0; i < v.n_imaginary; ++i)
        if (i != keep)
          for (std::size_t a = 0; a < off.atoms.size(); ++a)
            for (int k = 0; k < 3; ++k) off.atoms[a].x[k] += 0.2 * v.modes(3 * a + k, i);
      tsOpt.ts_mode = 0;
      tsOpt.has_ts_follow = false;
      tsOpt.ts_direction = v.modes.col(keep);
      stepsBefore = lastStep;
      tsOpt.max_steps = geo.max_steps - lastStep;
      res = qm::optimize_ts(off, tsOpt, evaluate, hessian, onStep);
    }
    hessianProgress = true;
    setPositions(mol, res.mol);
    converged = res.converged;
    qm::write_progress_opt_end(os, lastStep, res.converged);
    os << "opt_converged " << (res.converged ? 1 : 0) << "\nopt_evaluations " << lastStep << "\n";
  } else if (run.optimize) {
    const qm::OptResult res = qm::optimize_geometry(inputMol, geo, evaluate, onStep);
    setPositions(mol, res.mol);
    converged = res.converged;
    qm::write_progress_opt_end(os, res.evaluations, res.converged);
    os << "opt_converged " << (res.converged ? 1 : 0) << "\nopt_evaluations " << res.evaluations << "\n";
  }

  opt.bondOrders = true;
  const Result r = settled(mol, opt, state, os);
  opt.bondOrders = false;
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

  if (run.frequencies && (converged || !run.ts)) {
    const qm::Molecule at = toQm(mol);
    const qm::Derivatives d = derivatives(at);
    qm::FrequencyOutput f;
    f.vib = qm::analyse_vibrations(at, d);
    f.thermo = qm::thermochemistry(at, f.vib, 298.15, 1.0, 0);
    f.step = kHessianStep;
    f.max_gradient = r.gradient.cwiseAbs().maxCoeff();
    f.hessian = d.hessian;
    qm::write_progress_freq_end(os, 6 * mol.size(), f);
    qm::write_frequency_blocks(os, f, at, r.e.total());
    if (run.ts && f.vib.n_imaginary == 1) {
      // A converged search can still sit on another reaction's saddle point.
      std::vector<std::string> warnings = qm::check_saddle(tsStart, at, f.vib, tsOpt,
                                                           run.twoEnds && !run.hasTsFollow ? 0.0 : 0.15);
      if (run.twoEnds) {
        const double ov = qm::mode_overlap(reactant, product, at, f.vib.modes.col(0));
        char b[160];
        std::snprintf(b, sizeof b, "%.2f", ov);
        os << "ts_direction_overlap " << b << "\n";
        if (ov >= 0.3) os << "ts_note the imaginary mode leads from reactant to product (overlap " << b << ")\n";
        else warnings.push_back(std::string("the imaginary mode does not lead from reactant to product (overlap ") + b +
                                "): this may be the transition state of another reaction");
      }
      for (const std::string& w : warnings) os << "ts_warning " << w << "\n";
    }
    if (run.ts && f.vib.n_imaginary != 1) {
      os << "# the stationary point has " << f.vib.n_imaginary << " imaginary frequencies, not one: it is not a transition state\n";
      status = 1;
    }
  }
  os << std::fixed << std::setprecision(2) << "wall_seconds "
     << std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count() << "\n";
  if (!converged) os << "not_converged geometry\n";
  os << "end_of_output\n";
  return status ? status : converged ? 0 : 2;
} catch (const NoCharges& e) {
  os << "# " << e.what() << "\nnot_converged charges\nend_of_output\n";
  return 2;
}
}  // namespace eccextb
