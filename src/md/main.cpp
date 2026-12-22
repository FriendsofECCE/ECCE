// ecce-md: command line driver.
//   ecce-md [-o OUT] [--threads N] input.md
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#ifdef _OPENMP
#include <omp.h>
#endif
#include "output.hpp"

// As ecce-qm: gensub's X_NOT_CONVERGED.
static const int kNotConverged = 241;

static std::ofstream create(const std::string& path) {
  std::ofstream f(path);
  if (!f) throw md::Error("cannot write " + path);
  return f;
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
    if (in.temperature >= 0) s.draw_velocities(in.temperature, in.seed);
    if (in.remove_momentum) s.remove_momentum();
    else if (in.temperature < 0) s.removed_dof = 0;

    md::ForceField ff(s, in.force);
    md::write_header(os, in, md::max_threads());
    std::ofstream traj;
    if (!in.trajectory.empty()) traj = create(in.trajectory);
    long step = in.first_step;
    double time = in.start_time;
    bool converged = true;
    const auto t0 = std::chrono::steady_clock::now();

    if (in.runtype == md::RunType::Minimize) {
      os << "      step        potential             fmax\n";
      auto report = [&](int n, double fmax) {
        if (n % in.thermo_every == 0) {
          char b[80];
          std::snprintf(b, sizeof b, "%10d %16.6f %16.6f\n", n, ff.last().e.total(), fmax);
          os << b << std::flush;
        }
        if (traj.is_open() && n % in.trajectory_every == 0)
          md::write_frame(traj, s, in.title, n, in.trajectory_decimals);
      };
      const md::MinimizeResult r = md::minimize(s, ff, in.min, report);
      converged = r.converged;
      os << "\nminimisation " << (r.converged ? "converged" : "NOT converged") << " after " << r.steps
         << " steps, largest force " << r.fmax << " kJ/mol/nm\n";
    } else {
      ff.compute(s);
      md::write_thermo_head(os, s.periodic);
      md::Averages avg;
      const long last = dynamics ? step + in.steps : step;
      md::VelocityVerlet vv(in.timestep);
      for (;; ++step) {
        time = in.start_time + static_cast<double>(step - in.first_step) * in.timestep;
        const md::Thermo t = md::measure(s, ff.last(), step, time);
        avg.add(t);
        if (step % in.thermo_every == 0 || step == last) md::write_thermo(os, t, s.periodic);
        if (traj.is_open() && (step % in.trajectory_every == 0))
          md::write_frame(traj, s, in.title, time, in.trajectory_decimals);
        if (step >= last) break;
        vv.step(s, ff);
      }
      if (dynamics) avg.write(os, s);
    }

    md::write_final(os, in, s, ff.last());
    if (!in.write_restart.empty()) {
      std::ofstream f = create(in.write_restart);
      md::write_restart(f, s, step, time);
      if (!f.flush()) throw md::Error("cannot write " + in.write_restart);
    }
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    char b[200];
    std::snprintf(b, sizeof b, "\nneighbour list built %ld times, %.1f pairs per atom\nwall time %.3f s",
                  ff.neighbors().builds(), static_cast<double>(ff.neighbors().pairs()) / static_cast<double>(s.size()), sec);
    os << b;
    if (dynamics && sec > 0) {
      std::snprintf(b, sizeof b, ", %.0f steps/s", static_cast<double>(in.steps) / sec);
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
