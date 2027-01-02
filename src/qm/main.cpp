// ecce-qm: command line driver.
//   ecce-qm [--basis-dir DIR] [--molden FILE] [-o OUT] [-v] input.qm
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <fstream>
#include <memory>
#include <mutex>
#include <numeric>
#include <sstream>
#include <iostream>
#include <string>
#include <vector>
#include "ao.hpp"
#include "basis.hpp"
#include "charges.hpp"
#include "df.hpp"
#include "gradient.hpp"
#include "hessian.hpp"
#include "results_h5.hpp"
#include "input.hpp"
#include "kernels.hpp"
#include "mp2.hpp"
#include "integrals.hpp"
#include "output.hpp"
#include "polar.hpp"
#include "scf.hpp"
#include "tscheck.hpp"
#include "tspath.hpp"
#include "vibration.hpp"

// gensub's X_NOT_CONVERGED: the job ends Unsuccessful with "stopped without
// converging" as its reason, as for the codes that exit 0 in that case (#614).
static const int kNotConverged = 241;

// What the refinement of an ensemble needs from one member's run.
struct OneResult {
  double energy = 0;
  qm::Molecule mol;   // the geometry the energy belongs to, dummy atoms included
};

// One structure end to end: the run main() always made.  Throws like main's
// try block did; the refinement catches per member.
static int run_one(qm::Input& in, qm::BasisLibrary& lib, std::ostream& os, const std::string& molden,
                   const std::string& results, bool verbose, const std::vector<double>& probe, OneResult* out) {
  auto t0 = std::chrono::steady_clock::now();
  auto seconds = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };

  in.scf.on_cycle = [&](const qm::ScfCycle& c) { qm::write_progress_scf(os, c, in.scf); };

  // The basis belongs to one geometry; keep the one of the latest evaluation.
  std::unique_ptr<qm::Basis> basis;
  qm::ScfResult r;
  qm::Molecule at;        // the molecule the SCF saw: no dummy atoms
  qm::Molecule at_full;   // ... and with them, as the optimiser has it
  // The previous geometry's orbitals start the next SCF (optimisation steps).
  bool have_prev = false;
  // The second start belongs to the first geometry; the output is written
  // from the last one's result.
  qm::ScfResult first;
  // guess_mix: look for a lower broken-symmetry solution at the next
  // evaluation; the steps after it keep the solution found.
  bool look = true;
  if (!in.read_orbitals.empty()) {
    // Starts the first SCF from stored orbitals; run_scf orthonormalises
    // them against this geometry's overlap and ignores a set of the wrong
    // electron count.
    std::ifstream f(in.read_orbitals);
    std::string why = "the file cannot be read";
    qm::Basis b0(in.mol.without_dummies(), lib, in.basis, in.spherical);
    if (f && qm::read_orbitals(f, in, in.mol.without_dummies(), b0.nbf(), r, why)) have_prev = true;
    else std::cerr << "ecce-qm: starting orbitals " << in.read_orbitals << " not used: " << why << "\n";
  }
  bool energy_only = in.runtype == qm::RunType::Energy;
  auto evaluate = [&](const qm::Molecule& mfull) {
    const qm::Molecule m = mfull.without_dummies();
    basis.reset(new qm::Basis(m, lib, in.basis, in.spherical));
    at = m;
    at_full = mfull;
    if (r.fit && !r.fit->same_geometry(*basis)) r.fit.reset();  // not two of them in memory
    qm::ScfResult next = [&] {
      qm::ScfOptions so = in.scf;
      so.guess_mix_again = look;
      return qm::run_scf(*basis, m, so, have_prev ? &r : nullptr);
    }();
    using Broken = qm::ScfResult::Broken;
    const bool polarised = next.broken == Broken::Kept || next.broken == Broken::Given;
    if (look || !have_prev) {
      first.broken = next.broken;
      first.energy_closed = next.energy_closed;
      first.broken_by = next.broken_by;
    } else if (!polarised && (first.broken == Broken::Kept || first.broken == Broken::Given)) first.broken = Broken::Lost;
    next.broken = first.broken;
    next.energy_closed = first.energy_closed;
    next.broken_by = first.broken_by;
    look = false;
    r = std::move(next);
    if (!have_prev && r.second_start) {
      first.second_start = true;
      first.first_gap = r.first_gap;
      first.lower_by = r.lower_by;
      if (r.lower_by > 0) std::cerr << "ecce-qm: note: second SCF start: " << qm::second_start_note(r) << "\n";
    }
    r.second_start = first.second_start;
    r.first_gap = first.first_gap;
    r.lower_by = first.lower_by;
    have_prev = true;
    if (!r.converged) qm::write_progress_scf_failed(os, r.iterations);
    qm::OptEval e;
    e.energy = r.energy;
    e.scf_iterations = r.iterations;
    e.scf_converged = r.converged;
    if (!energy_only) {
      if (!r.converged) throw qm::Error("SCF did not converge");
      const std::vector<double> g = qm::scf_gradient(*basis, m, in.scf, r);
      e.grad.assign(3 * mfull.atoms.size(), 0.0);   // a dummy atom feels no force
      const std::vector<int> idx = mfull.real_atoms();
      for (size_t i = 0; i < idx.size(); ++i)
        for (int k = 0; k < 3; ++k) e.grad[3 * idx[i] + k] = g[3 * i + k];
    }
    return e;
  };
  // An optimisation that began closed-shell stays so; say so when a
  // broken-symmetry solution lies lower where it ends.
  auto check_closed = [&]() {
    if (r.broken != qm::ScfResult::Broken::None || !r.converged) return;
    qm::ScfOptions so = in.scf;
    so.guess_mix_again = true;
    so.on_cycle = nullptr;
    const qm::ScfResult c = qm::run_scf(*basis, at, so, &r);
    if (c.broken != qm::ScfResult::Broken::Kept) return;
    char b[240];
    std::snprintf(b, sizeof b, "the run began and stayed closed-shell, but at the last geometry a broken-symmetry solution lies %.6f Eh (%.1f kJ/mol) lower; "
                  "start again from this geometry", c.broken_by, c.broken_by * 2625.4996);
    os << "broken_symmetry_note " << b << "\n";
    std::cerr << "ecce-qm: note: " << b << "\n";
  };
  auto keep_orbitals = [&]() {
    if (in.write_orbitals.empty() || !r.converged) return;
    std::ofstream f(in.write_orbitals);
    qm::write_orbitals(f, in, at, r);
  };
  auto extra_charges = [&]() {
    std::unique_ptr<qm::ChargeSets> cs;
    if (in.charges.any() && r.converged) cs.reset(new qm::ChargeSets(qm::compute_charges(*basis, at, r, in.charges)));
    return cs;
  };
  // Static polarisability of the geometry the last SCF saw.
  auto polar_output = [&]() {
    std::unique_ptr<qm::PolarOutput> po;
    if ((in.polarizability || in.raman) && r.converged) {
      po.reset(new qm::PolarOutput);
      po->step = in.field_step;
      po->alpha = qm::static_polarizability(*basis, at, in.scf, r, in.field_step);
    }
    return po;
  };
  // Excited states of that geometry, kept for results.h5 too.
  std::unique_ptr<qm::ExcitedOutput> excited;
  auto excite = [&]() -> const qm::ExcitedOutput* {
    if (in.excited_states > 0 && r.converged)
      excited.reset(new qm::ExcitedOutput(qm::excited_states(*basis, at, in.scf, r, in.excited_states, in.excited_spin, in.excited_full)));
    return excited.get();
  };
  // Exchange and correlation apart and the exact exchange, for the final output only.
  auto components = [&]() {
    if (r.converged) qm::energy_components(*basis, in.scf, r);
  };
  qm::ResultsTraces traces;
  // Never fails the run: the job store writes the file from the output then.
  auto write_results = [&](const qm::FrequencyOutput* fo) {
    if (results.empty() || !r.converged) return;
    std::string why;
    if (!qm::write_results_h5(results, in, *basis, at, r, fo, excited.get(), traces, why))
      std::cerr << "ecce-qm: results.h5 not written: " << why << "\n";
  };
  auto trace_point = [](const qm::OptStep& st) {
    qm::TracePoint p;
    p.mol = st.mol;
    p.energy = st.energy;
    p.grad = st.grad;
    return p;
  };
  auto same = [](const qm::Molecule& a, const qm::Molecule& b) {
    for (size_t i = 0; i < a.atoms.size(); ++i)
      for (int k = 0; k < 3; ++k)
        if (a.atoms[i].x[k] != b.atoms[i].x[k]) return false;
    return true;
  };

  // Frequencies: finite differences of the analytic gradient around the
  // reference geometry, every displaced SCF started from the reference
  // orbitals and converged tighter than an energy needs.
  // step is the finite-difference step used, 0 for the analytic Hessian.
  // An IRC takes Hessians too, but is not a frequency run: it must not
  // leave a "freq" stage in the progress that never reaches done=yes.
  bool freq_progress = true;
  // A transition-state search ends where it computed its last Hessian; the
  // frequencies there need no second one.
  struct { qm::Molecule mol; qm::Derivatives d; double step = 0; } last;
  auto derivatives_new = [&](const qm::Molecule& ref, double& step) {
    step = in.hessian_step;
    qm::ScfResult r_ref = r;
    qm::ScfOptions so = in.scf;
    so.conv_grad = std::min(so.conv_grad, 1e-8);
    so.conv_energy = std::min(so.conv_energy, 1e-11);
    so.max_iter = std::max(so.max_iter, 200);
    so.on_cycle = [&](const qm::ScfCycle& c) { qm::write_progress_scf(os, c, so); };
    // RHF/UHF, RKS/UKS (also in CPCM, with D3): analytic Hessian and dipole derivatives (one tightly
    // converged SCF).  Raman needs polarisability derivatives, and the
    // in-core integrals may not fit; both keep the finite-difference path.
    if (!in.numeric_hessian && !std::getenv("ECCE_QM_NUMERIC_HESSIAN") && !in.raman &&
        qm::analytic_hessian_available(in.scf, r_ref)) {
      try {
        qm::ScfOptions so2 = so;
        so2.on_cycle = nullptr;
        qm::ScfResult rt = qm::run_scf(*basis, ref, so2, &r_ref);
        if (!rt.converged) throw qm::Error("SCF did not converge");
        const int np = 3 * static_cast<int>(ref.atoms.size());
        if (freq_progress) qm::write_progress_freq(os, 0, np, true);
        qm::HessianProgress hp;
        if (freq_progress)
          hp = [&](int done, int total, int pass, bool asm_) { qm::write_progress_hessian(os, done, total, pass, asm_); };
        qm::Derivatives d = qm::rhf_hessian(*basis, ref, so2, rt, hp);
        step = 0;  // no displacements
        return d;
      } catch (const qm::Error& e) {
        std::cerr << "ecce-qm: analytic Hessian unavailable (" << e.what() << "); using finite differences\n";
        os << "hessian_note finite differences: " << e.what() << "\n";
      }
    }
    // Displaced points run side by side when memory allows; the per-cycle
    // SCF lines of concurrent points would interleave, so they are dropped.
    qm::Concurrency conc;
    if (in.parallel_points) {
      qm::Basis b0(ref, lib, in.basis, in.spherical);
      conc = qm::plan_concurrency(6 * static_cast<int>(ref.atoms.size()),
                                  1.3 * (qm::functional_by_name(in.scf.method).range_separated() ? 2 : 1) *
                                          qm::EriStore::bytes_needed(b0.nbf()) + 3e8);
    }
    if (conc.workers > 1) so.on_cycle = nullptr;
    if (verbose) std::cerr << "frequency points: " << conc.workers << " at once\n";
    std::mutex os_mu;
    auto point = [&](const qm::Molecule& m) {
      qm::Basis b(m, lib, in.basis, in.spherical);
      qm::ScfResult rr = qm::run_scf(b, m, so, &r_ref);
      if (!rr.converged) {
        std::lock_guard<std::mutex> lk(os_mu);
        qm::write_progress_scf_failed(os, rr.iterations);
        throw qm::Error("SCF did not converge at a displaced geometry");
      }
      qm::PointEval pe;
      pe.grad = qm::scf_gradient(b, m, so, rr);
      for (int k = 0; k < 3; ++k) pe.dipole[k] = rr.dipole[k];
      if (in.raman) {
        const qm::Mat a = qm::static_polarizability(b, m, so, rr, in.field_step);
        for (int ij = 0; ij < 9; ++ij) pe.alpha[ij] = a(ij / 3, ij % 3);
      }
      return pe;
    };
    const int points = 6 * static_cast<int>(ref.atoms.size());
    if (freq_progress) qm::write_progress_freq(os, 0, points);
    qm::Derivatives d = qm::finite_difference_derivatives(ref, in.hessian_step, point, [&](int k, int n) {
      if (freq_progress) qm::write_progress_freq(os, k, n);
      if (verbose) std::cerr << "hessian point " << k << "/" << n << "\n";
    }, conc.workers, conc.threads);
    return d;
  };
  auto derivatives = [&](const qm::Molecule& ref, double& step) {
    if (last.mol.atoms.size() != ref.atoms.size() || !same(last.mol, ref)) {
      last.d = derivatives_new(ref, last.step);
      last.mol = ref;
    }
    step = last.step;
    return last.d;
  };
  auto frequencies = [&](const qm::Molecule& ref, const std::vector<double>& g0) {
    qm::FrequencyOutput fo;
    for (double v : g0) fo.max_gradient = std::max(fo.max_gradient, std::fabs(v));
    const qm::Derivatives d = derivatives(ref, fo.step);
    fo.vib = qm::analyse_vibrations(ref, d);
    fo.hessian = d.hessian;
    fo.thermo = qm::thermochemistry(ref, fo.vib, in.temperature, in.pressure, in.symmetry_number);
    qm::write_progress_freq_end(os, (fo.step == 0 ? 3 : 6) * static_cast<int>(ref.atoms.size()), fo);
    return fo;
  };

  if (in.runtype == qm::RunType::IRC) {
    // The editor's structure is the transition state; the path leaves it
    // along the imaginary mode in both directions.
    freq_progress = false;
    const qm::OptEval e0 = evaluate(in.mol);
    double step;
    const qm::Mat H0 = derivatives(in.mol, step).hessian;
    auto hess = [&](const qm::Molecule& m) { evaluate(m); double st; return derivatives(m, st).hessian; };
    const int dirs = in.irc_direction == 0 ? 2 : 1,
              total = dirs * qm::irc_ceiling(in.irc, static_cast<int>(in.mol.atoms.size()));
    std::vector<qm::IrcPoint> back, fwd;
    qm::IrcPoint ts;
    ts.mol = in.mol;
    ts.energy = e0.energy;
    // Taken before the Hessian's displaced SCFs replace r.
    std::vector<qm::PointOrbitals> back_orb, fwd_orb;
    const qm::PointOrbitals ts_orb = in.point_orbitals ? qm::point_orbitals(r) : qm::PointOrbitals();
    auto table = [&]() {
      std::vector<qm::IrcPoint> all(back.rbegin(), back.rend());
      all.push_back(ts);
      all.insert(all.end(), fwd.begin(), fwd.end());
      return all;
    };
    qm::write_progress_irc(os, 0, total);
    int done = 0;
    std::string ended;
    auto run = [&](int sign, std::vector<qm::IrcPoint>& into) {
      std::string why;
      std::vector<qm::PointOrbitals>& orb = sign > 0 ? fwd_orb : back_orb;
      look = true;  // the other side ended in its own state
      qm::IrcOptions irc = in.irc;
      irc.finish = in.opt;   // the soft tail optimised as an optimize run would
      qm::irc_path(in.mol, H0, sign, irc, evaluate, hess, [&](const qm::IrcPoint& p) {
        into.push_back(p);
        if (!same(at_full, p.mol)) evaluate(p.mol);
        if (in.point_orbitals) orb.push_back(qm::point_orbitals(r));
        qm::write_irc_table(os, table());
        qm::write_progress_irc(os, ++done, total);
        if (verbose) std::cerr << "irc point s = " << p.s << "  E = " << p.energy << "\n";
      }, &why);
      os << "irc_end " << (sign > 0 ? "forward" : "backward") << " " << qm::irc_end_word(why) << "\n";
      // done stays the real number of points; a shorter path is reported, not hidden.
      ended += std::string(ended.empty() ? "" : "; ") + (sign > 0 ? "forward" : "backward") + " " +
               std::to_string(into.size()) + " points, " + why;
    };
    if (in.irc_direction >= 0) run(+1, fwd);
    if (in.irc_direction <= 0) run(-1, back);
    const std::vector<qm::IrcPoint> all = table();
    qm::write_irc_table(os, all);
    qm::write_irc_geometries(os, all);
    if (in.point_orbitals) {
      std::vector<const qm::PointOrbitals*> orbs;
      for (auto it = back_orb.rbegin(); it != back_orb.rend(); ++it) orbs.push_back(&*it);
      orbs.push_back(&ts_orb);
      for (const auto& o : fwd_orb) orbs.push_back(&o);
      for (size_t i = 0; i < orbs.size(); ++i) qm::write_point_orbitals(os, static_cast<int>(i + 1), *orbs[i]);
    }
    os << "irc_points " << all.size() << "\n";
    os << "progress irc point=" << done << "/" << total << " ended: " << ended << "\n";
    components();
    auto cs = extra_charges();
    qm::write_text_output(os, in, *basis, r, seconds(), nullptr, nullptr, cs.get(), &at_full, nullptr);
    return 0;
  }
  if (in.scan.on) {
    std::vector<qm::ScanPointOut> pts;
    const bool bond = in.scan.constraint.kind == qm::GeoConstraint::Bond;
    const double to_out = bond ? qm::kBohrToAngstrom : 180.0 / qm::kPi;
    qm::Molecule cur = in.mol;
    qm::OptResult res;
    bool all = true;
    const bool rigid = in.runtype == qm::RunType::Energy;
    qm::write_progress_scan(os, 0, in.scan.points);
    for (int k = 0; k < in.scan.points; ++k) {
      qm::GeoConstraint sc = in.scan.constraint;
      sc.value = in.scan.value(k);
      look = true;  // each point may have its own broken-symmetry solution
      if (rigid) {
        // Every point from the input structure: nothing relaxes, the
        // orbitals of the point before are the SCF guess.
        res.mol = qm::set_coordinate_rigid(in.mol, sc);
        res.converged = evaluate(res.mol).scf_converged;
      } else {
        qm::OptOptions opt = in.opt;
        opt.constraints.push_back(sc);
        int last_step = 0;
        res = qm::optimize_geometry(cur, opt, evaluate, [&](const qm::OptStep& st) {
          traces.optimization.push_back(trace_point(st));
          qm::write_opt_step(os, st);
          qm::write_progress_opt(os, st, opt);
          last_step = st.index;
        });
        qm::write_progress_opt_end(os, last_step, res.converged);
      }
      if (!rigid && !same(at_full, res.mol)) evaluate(res.mol);
      all = all && res.converged;
      qm::ScanPointOut p;
      p.value = in.scan.value(k) * to_out;
      p.energy = r.energy;
      p.converged = res.converged;
      pts.push_back(p);
      qm::TracePoint tp;
      tp.mol = res.mol;
      tp.energy = r.energy;
      tp.value = in.scan.value(k);
      traces.scan.push_back(tp);
      traces.scan_unit = bond ? "bohr" : "radian";
      qm::write_scan_geometry(os, k + 1, p.value, res.mol);
      if (in.point_orbitals) qm::write_point_orbitals(os, k + 1, qm::point_orbitals(r));
      qm::write_scan_table(os, pts, bond);
      qm::write_progress_scan(os, k + 1, in.scan.points);
      if (verbose) std::cerr << "scan point " << k + 1 << "/" << in.scan.points << "  E = " << p.energy << "\n";
      cur = res.mol;
    }
    components();
    auto cs = extra_charges();
    auto po = polar_output();
    qm::write_text_output(os, in, *basis, r, seconds(), rigid ? nullptr : &res, nullptr, cs.get(), &at_full, po.get(), false, excite());
    keep_orbitals();
    if (!molden.empty()) {
      std::ofstream f(molden);
      qm::write_molden(f, in, *basis, r, nullptr);
    }
    write_results(nullptr);
    return all ? 0 : 1;
  }
  if (qm::does_optimize(in.runtype)) {
    int last_step = 0;
    int steps_before = 0;   // of an earlier search in this run
    auto on_step = [&](const qm::OptStep& one) {
      qm::OptStep st = one;
      st.index += steps_before;
      traces.optimization.push_back(trace_point(st));
      qm::write_opt_step(os, st);
      qm::write_progress_opt(os, st, in.opt);
      last_step = st.index;
      if (verbose)
        std::cerr << "step " << st.index << "  E = " << st.energy << "  max|g| = " << st.max_grad << "\n";
    };
    // The Hessian of the TS search is the one frequency runs use, at the
    // geometry of the evaluation just made.
    auto ts_hessian = [&](const qm::Molecule& m) {
      double step;
      return derivatives(m, step).hessian;
    };
    // A saddle-point walk needs the curvature at every step; that is cheap
    // when the Hessian is analytic and too dear to be the default otherwise.
    qm::OptOptions ts_opt = in.opt;
    if (ts_opt.ts_hessian_every < 0) {
      // no SCF has run yet: judge from the input's reference and electron counts
      qm::ScfResult planned;
      planned.reference = in.scf.reference;
      planned.nalpha = in.mol.nalpha();
      planned.nbeta = in.mol.nbeta();
      ts_opt.ts_hessian_every = !in.numeric_hessian && !std::getenv("ECCE_QM_NUMERIC_HESSIAN") &&
                                qm::analytic_hessian_available(in.scf, planned) ? 1 : 0;
    }
    if (in.two_ends) {
      const std::string numbering = qm::numbering_warning(in.reactant, in.product);
      if (!numbering.empty()) {
        os << "ts_warning " << numbering << "\n";
        std::cerr << "ecce-qm: warning: " << numbering << "\n";
      }
      if (in.has_guess) {
        os << "ts_start guess\n";
        ts_opt.ts_direction = qm::path_direction(in.reactant, in.product, in.mol);
      } else {
        const qm::TsPath path = qm::interpolate_path(in.reactant, in.product, in.ts_images);
        const int n = static_cast<int>(path.images.size());
        std::vector<double> energy;
        // Each point from its own guess: orbitals carried along the path can
        // hold an electronic state that is no longer the lowest.
        energy_only = true;
        qm::ScfResult top_orbitals;
        qm::write_progress_path(os, 0, n);
        for (int k = 0; k < n; ++k) {
          if (k > 0) have_prev = false;
          energy.push_back(evaluate(path.images[k]).energy);
          if (!r.converged) throw qm::Error("SCF did not converge at point " + std::to_string(k + 1) + " of the path from reactant to product");
          if (k == 0 || energy[k] > *std::max_element(energy.begin(), energy.end() - 1)) {
            top_orbitals = r;
            top_orbitals.fit.reset();   // large, and tied to that geometry
          }
          qm::write_progress_path(os, k + 1, n);
        }
        energy_only = false;
        r = std::move(top_orbitals);
        qm::write_ts_path(os, path.images, path.s, energy);
        const qm::PathTop top = qm::path_top(path, energy);
        if (!top.barrier) {
          const std::string why = std::string("no barrier on the path from reactant to product: ") +
                                  (top.highest == 0 ? "its highest point is the reactant" : top.highest == n - 1
                                   ? "its highest point is the product" : "it does not rise above its ends") +
                                  ". Check both ends, or give a TS guess";
          os << "ts_no_barrier " << why << "\n";
          std::cerr << "ecce-qm: " << why << "\n";
          return 1;
        }
        os << "ts_start path point " << top.highest + 1 << " of " << n << ", s = " << top.s << " bohr\n";
        in.mol = top.mol;
        ts_opt.ts_direction = top.tangent;
      }
    }
    qm::OptResult res = in.runtype == qm::RunType::TS
                            ? qm::optimize_ts(in.mol, ts_opt, evaluate, ts_hessian, on_step)
                            : qm::optimize_geometry(in.mol, in.opt, evaluate, on_step);
    // Ends of high symmetry can lead the search to a saddle point of higher
    // order, where no force leaves the symmetry.  Step off along the
    // imaginary modes that are not the reaction and search again.
    for (int again = 0; in.two_ends && res.converged && again < 2 && last_step < in.opt.max_steps; ++again) {
      if (!same(at_full, res.mol)) evaluate(res.mol);
      double step;
      const qm::VibResult v = qm::analyse_vibrations(res.mol, derivatives(res.mol, step));
      if (v.n_imaginary < 2) break;
      int keep = 0;
      double best = -1;
      for (int i = 0; i < v.n_imaginary; ++i) {
        const double ov = qm::mode_overlap(in.reactant, in.product, res.mol, v.modes.col(i));
        if (ov > best) { best = ov; keep = i; }
      }
      os << "ts_restart " << v.n_imaginary << " imaginary modes after step " << last_step << ": moved off and searched again\n";
      qm::Molecule off = res.mol;
      for (int i = 0; i < v.n_imaginary; ++i)
        if (i != keep)
          for (size_t a = 0; a < off.atoms.size(); ++a)
            for (int k = 0; k < 3; ++k) off.atoms[a].x[k] += 0.2 * v.modes(3 * a + k, i);
      ts_opt.ts_mode = 0;
      ts_opt.has_ts_follow = false;
      ts_opt.ts_direction = v.modes.col(keep);
      steps_before = last_step;
      ts_opt.max_steps = in.opt.max_steps - last_step;
      res = qm::optimize_ts(off, ts_opt, evaluate, ts_hessian, on_step);
    }
    qm::write_progress_opt_end(os, last_step, res.converged);
    if (!same(at_full, res.mol)) evaluate(res.mol);  // the last trial was turned down
    check_closed();
    std::unique_ptr<qm::FrequencyOutput> fo;
    const bool freqs = qm::does_frequencies(in.runtype) && res.converged;
    components();
    auto cs = extra_charges();
    auto po = polar_output();
    // The optimised structure's orbitals, charges and energies are known
    // before the frequencies, which may take hours (#602).
    qm::write_text_output(os, in, *basis, r, seconds(), &res, nullptr, cs.get(), &at_full, po.get(), freqs, excite());
    keep_orbitals();
    if (freqs) {
      fo.reset(new qm::FrequencyOutput(frequencies(res.mol.without_dummies(), res.grad)));
      qm::write_frequency_tail(os, *fo, *basis, r, seconds());
    }
    if (!molden.empty()) {
      std::ofstream f(molden);
      qm::write_molden(f, in, *basis, r, fo.get());
    }
    write_results(fo.get());
    // A converged search can still sit on another reaction's saddle or on a
    // dissociated structure; say so in the output and the run log, and still
    // end Complete.
    if (in.runtype == qm::RunType::TS && fo && fo->vib.n_imaginary == 1) {
      // With two ends the direction between them is the better question than
      // the bonds that changed since the start, hence overlap 0 there.
      std::vector<std::string> warnings = qm::check_saddle(in.mol.without_dummies(), res.mol.without_dummies(), fo->vib,
                                                           in.opt, in.two_ends && !in.opt.has_ts_follow ? 0.0 : 0.15);
      if (in.two_ends) {
        const double ov = qm::mode_overlap(in.reactant, in.product, res.mol, fo->vib.modes.col(0));
        char b[160];
        std::snprintf(b, sizeof b, "%.2f", ov);
        os << "ts_direction_overlap " << b << "\n";
        if (ov >= 0.3) os << "ts_note the imaginary mode leads from reactant to product (overlap " << b << ")\n";
        else warnings.push_back(std::string("the imaginary mode does not lead from reactant to product (overlap ") + b +
                                "): this may be the transition state of another reaction");
      }
      for (const std::string& w : warnings) {
        os << "ts_warning " << w << "\n";
        std::cerr << "ecce-qm: warning: " << w << "\n";
      }
    }
    // A saddle point of the first order has exactly one imaginary frequency.
    if (in.runtype == qm::RunType::TS && fo && fo->vib.n_imaginary != 1) {
      std::cerr << "ecce-qm: the stationary point has " << fo->vib.n_imaginary
                << " imaginary frequencies, not one: it is not a transition state\n";
      return 1;
    }
    if (out) { out->energy = r.energy; out->mol = at_full; }
    return res.converged ? 0 : kNotConverged;
  }
  qm::OptEval e = evaluate(in.mol);
  if (in.runtype == qm::RunType::Gradient || in.runtype == qm::RunType::Frequency) {
    qm::OptStep st;
    st.index = 1;
    st.mol = in.mol;
    st.energy = e.energy;
    st.scf_iterations = e.scf_iterations;
    st.scf_converged = e.scf_converged;
    st.grad = e.grad;
    for (double v : e.grad) st.max_grad = std::max(st.max_grad, std::fabs(v));
    st.rms_grad = std::sqrt(std::inner_product(e.grad.begin(), e.grad.end(), e.grad.begin(), 0.0) / e.grad.size());
    qm::write_opt_step(os, st);
  }
  std::unique_ptr<qm::FrequencyOutput> fo;
  if (in.runtype == qm::RunType::Frequency && r.converged) fo.reset(new qm::FrequencyOutput(frequencies(in.mol.without_dummies(), e.grad)));
  components();
  auto cs = extra_charges();
  auto po = polar_output();
  // MP2 on the converged HF orbitals; parse time allows it only here.
  std::unique_ptr<qm::Mp2Result> mp2;
  if (in.mp2.on && r.converged) {
    mp2.reset(new qm::Mp2Result(qm::run_mp2(*basis, at, r, in.mp2)));
    if (verbose) std::cerr << "mp2 " << mp2->seconds << " s\n";
  }
  qm::write_text_output(os, in, *basis, r, seconds(), nullptr, fo.get(), cs.get(), &at_full, po.get(), false, excite(), mp2.get());
  keep_orbitals();
  if (!molden.empty()) {
    std::ofstream f(molden);
    qm::write_molden(f, in, *basis, r, fo.get());
  }
  if (mp2) r.energy = mp2->e_total;  // results.h5 keeps the energy of the method
  write_results(fo.get());
  if (probe.size() == 3) {
    // orbital values and electron density at a point, for checking exports
    double p[3] = {probe[0] * qm::kAngstromToBohr, probe[1] * qm::kAngstromToBohr, probe[2] * qm::kAngstromToBohr};
    qm::AoValues ao;
    qm::eval_ao(*basis, p, 1, 0, ao);
    qm::Vec psi = (ao.phi * r.C_a).transpose();
    double rho = (ao.phi * (r.D_a + r.D_b) * ao.phi.transpose())(0, 0);
    std::cout << "probe_density " << rho << "\n";
    for (int i = 0; i < std::min<int>(psi.size(), 12); ++i) std::cout << "probe_mo_alpha " << i + 1 << " " << psi(i) << "\n";
  }
  if (out) { out->energy = r.energy; out->mol = at_full; }
  return r.converged ? 0 : kNotConverged;
}

// Refining an ensemble: each member is a run of its own into a buffer, so the
// run's usual output (and results.h5, Molden) can come from the lowest member
// alone and the parser never sees a second set of orbitals or energies.
namespace {
struct Refined {
  int source_rank = 0;
  double energy = 0;
  qm::Molecule mol;
};

// Keep `from` as `to` when `keep`, else remove it.
void keep_or_drop(const std::string& from, const std::string& to, bool keep) {
  if (from.empty()) return;
  if (keep) std::rename(from.c_str(), to.c_str());
  else std::remove(from.c_str());
}

// Same layout as ECCE-SE's conformer search (src/xtb/conformers.cpp), plus
// source_rank, so the Conformers panel reads either.
void write_refined(std::ostream& os, const std::vector<Refined>& out) {
  const double kj = 2625.4996, kcal = 627.5095, kT = 3.166811563e-6 * 298.15, to_a = qm::kBohrToAngstrom;
  std::vector<double> w;
  double sum = 0;
  for (const auto& c : out) { w.push_back(std::exp(-(c.energy - out[0].energy) / kT)); sum += w.back(); }
  char b[200];
  os << "# Populations: Boltzmann weights of the energies at 298.15 K. source_rank is the member's number in the input.\n"
        "begin conformer_table  # rank energy(hartree) relative(kJ/mol) relative(kcal/mol) mirror_images population source_rank\n";
  for (size_t k = 0; k < out.size(); ++k) {
    const double rel = out[k].energy - out[0].energy;
    std::snprintf(b, sizeof b, "%zu %.10f %.3f %.3f %d %.4f %d\n", k + 1, out[k].energy, rel * kj, rel * kcal, 1, w[k] / sum,
                  out[k].source_rank);
    os << b;
  }
  os << "end conformer_table\n";
  for (size_t k = 0; k < out.size(); ++k) {
    std::snprintf(b, sizeof b, "begin conformer %zu relative_kcal %.4f  # index symbol x y z (angstrom)\n", k + 1,
                  (out[k].energy - out[0].energy) * kcal);
    os << b;
    int n = 0;
    for (const auto& a : out[k].mol.atoms) {
      std::snprintf(b, sizeof b, "%d %s %.10f %.10f %.10f\n", ++n, a.Z == 0 && a.ghost_Z == 0 ? "X" : qm::element_symbol(a.basis_Z()),
                    a.x[0] * to_a, a.x[1] * to_a, a.x[2] * to_a);
      os << b;
    }
    os << "end conformer\n";
  }
}

// The lowest member's output without its optimisation steps: the parser makes
// a GEOMTRACE frame of every geometry block, and the Conformers panel needs
// exactly one frame per conformer (otherwise the final structure is the last step).
std::string without_opt_steps(const std::string& text) {
  std::istringstream in(text);
  std::string line, out;
  bool skip = false;
  while (std::getline(in, line)) {
    if (line.compare(0, 9, "opt_step ") == 0) skip = true;
    if (!skip) out += line + "\n";
    if (line == "end gradient") skip = false;
  }
  return out;
}

int refine_ensemble(qm::Input& in, qm::BasisLibrary& lib, std::ostream& os, const std::string& molden,
                    const std::string& results, bool verbose) {
  // The window is measured on the energies the source gave.
  double lowest = 1e300;
  for (const auto& m : in.ensemble) lowest = std::min(lowest, m.source_kcal);
  std::vector<const qm::EnsembleMember*> todo;
  for (const auto& m : in.ensemble)
    if (in.refine_window_kj < 0 || (m.source_kcal - lowest) * 4.184 <= in.refine_window_kj) todo.push_back(&m);
  const int n = static_cast<int>(todo.size());
  std::vector<Refined> done;
  std::string best_text;
  double best_energy = 1e300;
  const std::string tmp_res = results.empty() ? "" : results + ".member", tmp_mol = molden.empty() ? "" : molden + ".member",
                    tmp_orb = in.write_orbitals.empty() ? "" : in.write_orbitals + ".member";
  os << "progress refine member=0/" << n << std::endl;
  int rc_last = 2;
  for (int k = 0; k < n; ++k) {
    const qm::EnsembleMember& m = *todo[k];
    std::string why;
    try {
      qm::Input one = in;
      one.refine = false;
      one.ensemble.clear();
      one.mol = m.mol;
      one.write_orbitals = tmp_orb;
      lib.set_cores(one.basis, one.mol);
      one.mol.check();
      // Two atoms on one point give an infinite nuclear repulsion, not an error of their own.
      for (size_t i = 0; i < one.mol.atoms.size(); ++i)
        for (size_t j = 0; j < i; ++j) {
          double d2 = 0;
          for (int c = 0; c < 3; ++c) d2 += std::pow(one.mol.atoms[i].x[c] - one.mol.atoms[j].x[c], 2);
          if (d2 < 0.01) throw qm::Error("atoms " + std::to_string(j + 1) + " and " + std::to_string(i + 1) + " are at the same point");
        }
      std::ostringstream text;
      OneResult res;
      const int rc = run_one(one, lib, text, tmp_mol, tmp_res, verbose, {}, &res);
      rc_last = rc;
      if (rc != 0) throw qm::Error(rc == kNotConverged ? (in.runtype == qm::RunType::Energy ? "the SCF did not converge"
                                                          : "the SCF or the optimisation did not converge") : "the run failed");
      const bool best = res.energy < best_energy;
      if (best) { best_energy = res.energy; best_text = text.str(); }
      keep_or_drop(tmp_res, results, best);
      keep_or_drop(tmp_mol, molden, best);
      keep_or_drop(tmp_orb, in.write_orbitals, best);
      Refined r;
      r.source_rank = m.rank;
      r.energy = res.energy;
      r.mol = res.mol;
      done.push_back(r);
    } catch (const std::exception& e) {
      why = e.what();
      keep_or_drop(tmp_res, results, false);
      keep_or_drop(tmp_mol, molden, false);
      keep_or_drop(tmp_orb, in.write_orbitals, false);
    }
    if (!why.empty()) {
      for (char& c : why) if (c == '\n') c = ' ';
      os << "refine_failed " << m.rank << " " << why << "\n";
      std::cerr << "ecce-qm: member " << m.rank << " skipped: " << why << "\n";
    }
    os << "progress refine member=" << k + 1 << "/" << n << std::endl;
  }
  if (done.empty()) {
    std::cerr << "ecce-qm: no member of the ensemble could be refined\n";
    return rc_last == kNotConverged ? kNotConverged : 2;
  }
  std::stable_sort(done.begin(), done.end(), [](const Refined& a, const Refined& b) { return a.energy < b.energy; });
  os << without_opt_steps(best_text);
  write_refined(os, done);
  return 0;
}
}  // namespace

int main(int argc, char** argv) {
  std::string inp, outp, molden, bdir, results;
  bool verbose = false;
  std::vector<double> probe;  // x y z in angstrom
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--basis-dir" && i + 1 < argc) bdir = argv[++i];
    else if (a == "--molden" && i + 1 < argc) molden = argv[++i];
    else if (a == "--results" && i + 1 < argc) results = argv[++i];
    else if (a == "-o" && i + 1 < argc) outp = argv[++i];
    else if (a == "-v") verbose = true;
    else if (a == "--probe" && i + 3 < argc) { for (int k = 0; k < 3; ++k) probe.push_back(std::atof(argv[++i])); }
    else if (a == "-h" || a == "--help") {
      std::cout << "usage: ecce-qm [--basis-dir DIR] [--molden FILE] [--results FILE.h5] [-o OUT] [-v] input\n";
      return 0;
    } else inp = a;
  }
  if (inp.empty()) { std::cerr << "ecce-qm: no input file\n"; return 2; }
  try {
    qm::Input in = qm::parse_input_file(inp);
    in.scf.verbose = verbose;
    if (verbose) std::cerr << "grid loops: " << qm::kernels().name << "\n";
    qm::BasisLibrary lib(bdir);
    for (auto& kv : in.explicit_basis) lib.set_explicit(kv.first, kv.second);
    for (auto& kv : in.explicit_ecp) lib.set_explicit_ecp(kv.first, kv.second);
    for (qm::Molecule* m : {&in.mol, &in.reactant, &in.product}) lib.set_cores(in.basis, *m);
    in.mol.check();
    std::ofstream fout;
    if (!outp.empty()) fout.open(outp);
    std::ostream& os = outp.empty() ? std::cout : fout;
    if (in.refine) return refine_ensemble(in, lib, os, molden, results, verbose);
    return run_one(in, lib, os, molden, results, verbose, probe, nullptr);
  } catch (const std::exception& e) {
    std::cerr << "ecce-qm: " << e.what() << "\n";
    if (std::string(e.what()).rfind("SCF did not converge", 0) == 0) return kNotConverged;
    return 2;
  }
}
