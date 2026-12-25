// ecce-md: command line driver.
//   ecce-md [-o OUT] [--threads N] input.md
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#ifdef _OPENMP
#include <omp.h>
#endif
#include "constraints.hpp"
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
#include "output.hpp"

// As ecce-qm: gensub's X_NOT_CONVERGED.
static const int kNotConverged = 241;

static std::ofstream create(const std::string& path) {
  std::ofstream f(path);
  if (!f) throw md::Error("cannot write " + path);
  return f;
}

// std::filesystem needs macOS 10.15, and rename() replaces a file only on POSIX.
static bool replace_file(const std::string& from, const std::string& to) {
#ifdef _WIN32
  return MoveFileExA(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
  return std::rename(from.c_str(), to.c_str()) == 0;
#endif
}

int main(int argc, char** argv) {
  std::string inp, outp;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "-o" && i + 1 < argc) outp = argv[++i];
    else if (a == "--threads" && i + 1 < argc) {
      const int n = std::atoi(argv[++i]);
      if (n < 1) { std::cerr << "ecce-md: --threads needs a number above 0\n"; return 2; }
#ifdef _OPENMP
      omp_set_num_threads(n);
#endif
    } else if (a == "-h" || a == "--help") {
      std::cout << "usage: ecce-md [-o OUT] [--threads N] input\n";
      return 0;
    } else inp = a;
  }
  if (inp.empty()) { std::cerr << "ecce-md: no input file\n"; return 2; }

  std::ofstream fout;
  try {
    md::Input in = md::parse_input_file(inp);
    if (!outp.empty()) fout = create(outp);
    std::ostream& os = outp.empty() ? std::cout : fout;
    md::System& s = in.system;
    const bool dynamics = in.runtype == md::RunType::Dynamics;
    md::ForceField ff(s, in.force);
    md::write_header(os, in, md::max_threads());
    if (in.pushes() && in.read_restart.empty()) md::push_apart(s, in.force, in.push_steps, in.temperature, in.seed);
    if (dynamics && in.minimize_first && in.read_restart.empty()) {
      const md::MinimizeResult r = md::minimize(s, ff, in.min, [](int, double) {});
      os << "minimised first: " << r.steps << " steps to " << ff.last().e.total() << " kJ/mol, largest force " << r.fmax
         << " kJ/mol/nm" << (r.converged ? "" : " (NOT converged)") << "\n\n";
      md::constrain_velocities(s);
    }
    if (in.draw_velocities) s.draw_velocities(in.temperature, in.seed);
    // Not again after a restart: it would change the last digits.
    const bool bath = dynamics && in.ensemble.langevin && in.ensemble.kind != md::Ensemble::NVE;
    if (in.remove_momentum && s.removed_dof == 0 && !bath) s.remove_momentum();
    // Friction and noise act on the centre of mass too.
    if (bath) s.removed_dof = 0;

    std::ofstream traj;
    if (!in.trajectory.empty()) traj = create(in.trajectory);
    auto save = [&](long at, double t, double exchanged) {
      // By way of a second file: a crash while writing leaves the last good one.
      const std::string part = in.write_restart + ".part";
      std::ofstream f = create(part);
      md::write_restart(f, s, at, t, in.seed, exchanged);
      f.close();
      if (!f || !replace_file(part, in.write_restart)) throw md::Error("cannot write " + in.write_restart);
    };
    long step = in.first_step;
    double time = in.start_time;
    bool converged = true;
    const auto t0 = std::chrono::steady_clock::now();

    if (in.runtype == md::RunType::Minimize) {
      os << "      step        potential             fmax\n";
      const auto show = [&](int n, double fmax, bool line, bool frame) {
        if (line) {
          char b[80];
          std::snprintf(b, sizeof b, "%10d %16.6f %16.6f\n", n, ff.last().e.total(), fmax);
          os << b << std::flush;
        }
        if (traj.is_open() && frame) md::write_frame(traj, s, in.title, n, in.trajectory_decimals);
      };
      const md::MinimizeResult r = md::minimize(s, ff, in.min, [&](int n, double fmax) {
        show(n, fmax, n % in.thermo_every == 0, n % in.trajectory_every == 0);
      });
      // The result itself, whatever the intervals.
      show(r.steps, r.fmax, r.steps % in.thermo_every != 0, r.steps % in.trajectory_every != 0);
      converged = r.converged;
      os << "\nminimisation " << (r.converged ? "converged" : "NOT converged") << " after " << r.steps
         << " steps, largest force " << r.fmax << " kJ/mol/nm\n";
    } else {
      ff.compute(s);
      const md::Ensemble kind = in.ensemble.kind;
      const long production = dynamics ? in.production_start() : step;
      const bool equilibrate = step < production;
      // One table, so one set of columns: those of the ensemble with more.
      const md::Ensemble columns = equilibrate ? std::max(kind, in.equilibration.kind) : kind;
      md::write_thermo_head(os, s, columns);
      md::Averages avg(kind);
      md::ChainSize chains;
      const long last = dynamics ? production + in.steps : step;
      std::unique_ptr<md::Integrator> run;
      const auto start = [&](const md::EnsembleOptions& o, double exchanged) {
        // One with friction may leave a drift behind, which nve would keep.
        if (o.kind == md::Ensemble::NVE && s.removed_dof == 0 && in.remove_momentum) s.remove_momentum();
        if (o.kind == md::Ensemble::NVE) run.reset(new md::VelocityVerlet(in.timestep, exchanged));
        else if (o.langevin) run.reset(new md::Langevin(in.timestep, o, in.seed, step, exchanged));
        else run.reset(new md::EnsembleVerlet(in.timestep, o, in.seed, step, exchanged));
      };
      start(equilibrate ? in.equilibration : in.ensemble, in.exchanged);
      for (;; ++step) {
        time = in.time_at(step);
        if (equilibrate && step == production) {
          start(in.ensemble, run->exchanged());
          md::write_production(os, in);
        }
        if (in.restart_every > 0 && step % in.restart_every == 0 && step > in.first_step) {
          ff.compute_afresh(s);
          save(step, time, run->exchanged());
        }
        const bool line = step % in.thermo_every == 0 || step == last;
        if (line || step % in.average_every == 0) {
          const md::Thermo t = md::measure(s, ff.last(), step, time, run->exchanged());
          if (step >= production && step % in.average_every == 0) {
            avg.add(t);
            if (s.reduced) chains.add(s);
          }
          if (line) md::write_thermo(os, t, s, columns);
        }
        if (traj.is_open() && (step % in.trajectory_every == 0 || (dynamics && step == last)))
          md::write_frame(traj, s, in.title, time, in.trajectory_decimals);
        if (step >= last) break;
        run->step(s, ff);
      }
      in.exchanged = run->exchanged();
      if (dynamics) {
        avg.write(os, s, in);
        md::write_chains(os, chains);
        if (kind == md::Ensemble::NPT)
          os << "  barostat steps accepted " << 100 * static_cast<md::EnsembleVerlet&>(*run).barostat_acceptance() << " %\n";
      }
    }

    md::write_final(os, in, s, ff.last());
    if (!in.write_restart.empty()) save(step, time, in.exchanged);
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    char b[200];
    std::snprintf(b, sizeof b, "\nneighbour list built %ld times, %.1f pairs per atom\nwall time %.3f s",
                  ff.neighbors().builds(), static_cast<double>(ff.neighbors().pairs()) / static_cast<double>(s.size()), sec);
    os << b;
    if (dynamics && sec > 0) {
      std::snprintf(b, sizeof b, ", %.0f steps/s", static_cast<double>(in.equilibration_steps + in.steps) / sec);
      os << b;
    }
    os << "\n" << (converged ? "ecce-md finished normally" : "ecce-md stopped without converging") << "\n";
    return converged ? 0 : kNotConverged;
  } catch (const std::exception& e) {
    if (fout.is_open()) fout << "\necce-md: error: " << e.what() << "\n";
    std::cerr << "ecce-md: error: " << e.what() << "\n";
    return 1;
  }
}
