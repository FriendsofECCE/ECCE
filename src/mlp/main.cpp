// ecce-mlp-driver <deck> [python ecce-mlp.py]
//
// Runs an ecce-mlp deck (see scripts/ecce-mlp) with ECCE's own optimisers
// and dynamics.  engine=ecce-ml in the deck: ECCE-ML computes the potential in
// this process, without Python.  Otherwise scripts/ecce-mlp starts the driver
// with its own interpreter and path, so that the worker is the same script.  ECCE_MLP_MOCK=lj uses
// the built-in Lennard-Jones and needs no Python at all.  The output is
// what scripts/parsers/mlp.desc reads.
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>

#include "mlpdriver.hpp"
#ifdef ECCE_MLP_WITH_ML
#include "device.hpp"
#include "dispersion.hpp"
#include "published.hpp"
#endif

namespace {

const double EV_TO_HARTREE = 1.0 / 27.211386245988;
const double EV_A3_TO_KBAR = 1602.1766208;
const double GPA_TO_EV_A3 = 1.0 / 160.21766208;

[[noreturn]] void fail(const std::string& text) {
  std::printf("ecce-mlp: ERROR: %s\n", text.c_str());
  std::fflush(stdout);
  std::exit(2);
}

void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void say(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  std::vprintf(fmt, ap);
  va_end(ap);
  std::printf("\n");
  std::fflush(stdout);
}

std::map<std::string, std::string> opts;

std::string opt(const std::string& key, const std::string& def) {
  auto it = opts.find(key);
  return it == opts.end() ? def : it->second;
}
double num(const std::string& key, double def) {
  auto it = opts.find(key);
  if (it == opts.end()) return def;
  char* end = nullptr;
  double v = std::strtod(it->second.c_str(), &end);
  if (end == it->second.c_str() || *end) fail(key + "=" + it->second + " is not a number");
  return v;
}

void frame_block(int index, const mlp::Structure& s, double energy, double time_ps = -1) {
  say("ECCE-MLP-FRAME %d %d", index, s.natoms());
  say("energy: %.10f", energy);
  if (time_ps >= 0) say("time: %.6f", time_ps);
  if (s.periodic) {
    std::string c = "cell:";
    char buf[32];
    for (double v : s.cell) std::snprintf(buf, sizeof buf, " %.10f", v), c += buf;
    say("%s", c.c_str());
  }
  for (int a = 0; a < s.natoms(); ++a)
    say("%-2s %16.10f %16.10f %16.10f", s.symbols[a].c_str(), s.pos[3 * a], s.pos[3 * a + 1],
        s.pos[3 * a + 2]);
  say("ECCE-MLP-ENDFRAME");
}

#ifdef ECCE_MLP_WITH_ML
// The functional whose D3 parameters the deck needs, "" without dispersion;
// published is that of a published model, "" for a file of one's own, which
// does not say what it was trained on.
std::string d3_functional(const std::string& published) {
  const std::string disp = opt("dispersion", "off");
  if (disp == "off") return "";
  if (disp != "on") throw std::runtime_error("dispersion must be on or off");
  const std::string functional = published.empty() ? opt("functional", "") : published;
  if (functional.empty())
    throw std::runtime_error("dispersion=on with a model file of your own needs functional=pbe or functional=r2scan in line 1 of the input: "
                             "the functional of the training data. Leave D3 off when these data contain dispersion.");
  return functional;
}

// The published model of the deck; "s" gives the elements and whether the
// structure is a crystal.  d3 is set when the deck asks for dispersion.
eccml::Published open_native(const mlp::Structure& s, std::unique_ptr<eccml::Dispersion>& d3) {
  const std::string precision = opt("dtype", "float32");
  if (precision != "float32" && precision != "float64") throw std::runtime_error("dtype must be float32 or float64");
  std::vector<int> z;
  for (const std::string& symbol : s.symbols) {
    z.push_back(eccml::atomicNumber(symbol));
    if (!z.back()) throw std::runtime_error("unknown element: " + symbol);
  }
  eccml::Published p = eccml::openPublished(opt("model", "medium-mpa-0"), precision == "float32", z);
  const std::string functional = d3_functional(p.functional);
  if (!functional.empty()) d3.reset(new eccml::Dispersion(functional, z));
  return p;
}

mlp::Result native(eccml::Evaluator& e, const eccml::Dispersion* d3, const mlp::Structure& s) {
  eccml::Structure t;
  for (int a = 0; a < s.natoms(); ++a) {
    t.z.push_back(eccml::atomicNumber(s.symbols[a]));
    t.x.push_back({s.pos[3 * a], s.pos[3 * a + 1], s.pos[3 * a + 2]});
  }
  if (s.periodic) {
    t.periodic = {{true, true, true}};
    for (int i = 0; i < 9; ++i) t.cell[i / 3][i % 3] = s.cell[i];
  }
  eccml::Result q = e.compute(t, true);
  if (d3) d3->add(t, q);
  mlp::Result r;
  r.energy = q.energy;
  for (const auto& f : q.forces) r.forces.insert(r.forces.end(), f.begin(), f.end());
  r.has_stress = s.periodic;
  const auto& v = q.stress;
  if (s.periodic) r.stress = {v[0][0], v[1][1], v[2][2], v[1][2], v[0][2], v[0][1]};
  return r;
}

// ECCE-ML on the processor or a graphics card (docs/ml/gpu.md).  A card that
// cannot do it is told in one sentence, and the processor computes.
class Native {
 public:
  // An optimisation with a lower force threshold (eV/A) ends in double
  // precision: 30 times the largest rounding error measured, 6e-6 eV/A.
  static constexpr double kSingleLimit = 2e-4;

  Native(eccml::Published& p, const eccml::Dispersion* d3, bool single) : ml_(p), d3_(d3), single_(single) {}

  // "several": the run has many structures, so that a comparison pays.
  void choose(const std::string& device, bool several, const mlp::Structure& s) {
    if (device == "cpu" || (device == "auto" && (!single_ || !several))) return;
    if (!single_) return say("Graphics card: it computes in single precision only, and double precision is selected. The processor computes.");
    try {
      card_ = eccml::createOnCard(ml_.model, test_);
      const double onCard = fastest(*card_, s, 3, test_ ? 0 : 0.4);  // a card at rest needs a moment to reach its clock rate
      if (device == "card") return;
      const double here = fastest(*ml_.evaluator, s, 2, 0);
      say("Time per energy and forces: graphics card %.4f s, processor %.4f s. The %s computes.", onCard, here, onCard < here ? "graphics card" : "processor");
      if (onCard >= here) card_.reset();
    } catch (const eccegpu::Error& e) {
      // Without a card "Automatic" has nothing to tell.
      if (device == "card" || !e.absent) refuse(e.what());
      card_.reset();
    }
  }
  bool onCard() const { return card_ != nullptr; }
  bool single() const { return single_; }
  std::string place() const { return card_ ? card_->simd() : "the processor"; }
  // From now on on the processor in double precision.
  void exact() {
    report();
    card_.reset();
    if (single_) ml_.evaluator = eccml::Evaluator::create(ml_.model, false);
    single_ = false;
  }
  mlp::Result compute(const mlp::Structure& s) {
    const auto t0 = std::chrono::steady_clock::now();
    mlp::Result r;
    bool done = false;
    if (card_) try {
      r = native(*card_, d3_, s);
      done = true;
    } catch (const eccegpu::Error& e) {
      report();
      refuse(e.what());
      card_.reset();
    }
    if (!done) r = native(*ml_.evaluator, d3_, s);
    time_ += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    ++calls_;
    return r;
  }
  // What the structures since the last report took.
  void report() {
    if (calls_) say("Time per energy and forces: %.4f s (mean of %d) on %s, %s precision", time_ / calls_, calls_, place().c_str(), single_ ? "single" : "double");
    calls_ = 0, time_ = 0;
  }

 private:
  static void refuse(const std::string& why) { say("Graphics card: %s The processor computes.", why.c_str()); }
  double fastest(eccml::Evaluator& e, const mlp::Structure& s, int calls, double seconds) {
    double best = 1e300, all = 0;
    for (int k = 0; k < calls || all < seconds; ++k) {
      const auto t0 = std::chrono::steady_clock::now();
      native(e, d3_, s);
      const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      best = std::min(best, t), all += t;
    }
    return best;
  }
  eccml::Published& ml_;
  const eccml::Dispersion* d3_;  // added in double precision on the processor
  bool single_;
  // The card's kernels on the processor, for the tests.
  const bool test_ = std::getenv("ECCE_ML_CARD_ON_PROCESSOR") != nullptr;
  std::unique_ptr<eccml::Evaluator> card_;
  double time_ = 0;
  int calls_ = 0;
};
#endif

}  // namespace


int main(int argc, char** argv) {
  // An exception inside a parallel loop of the model ends here, and it is the memory.
  std::set_terminate([] {
    std::printf("ecce-mlp: ERROR: the calculation stopped; there is probably not enough memory for this structure\n");
    std::fflush(stdout);
    std::_Exit(2);
  });
  // --check DECK, for ECCE before a launch: says on standard output what is
  // missing on this machine, and runs nothing.
  const bool check = argc == 3 && std::string(argv[1]) == "--check";
  if (check) { ++argv; --argc; }
  if (argc < 2 || argc > 4) fail("usage: ecce-mlp-driver <deck> [python ecce-mlp.py]");
  std::ifstream in(argv[1]);
  if (!in) fail(std::string("cannot read ") + argv[1]);
  std::string first, body, line;
  std::getline(in, first);
  while (std::getline(in, line)) body += line + "\n";
  {
    std::istringstream words(first);
    std::string w;
    words >> w;
    if (w != "mlp") fail("line 1 of the deck must start with \"mlp\" followed by key=value options");
    while (words >> w) {
      size_t eq = w.find('=');
      opts[w.substr(0, eq)] = eq == std::string::npos ? "" : w.substr(eq + 1);
    }
  }
  if (check) {
#ifdef ECCE_MLP_WITH_ML
    if (opt("engine", "ecce") == "ecce-ml") {
      const std::string model = opt("model", "medium-mpa-0");
      std::string missing = eccml::missingModel(model);
      try {
        if (missing.empty()) d3_functional(eccml::functionalOf(model));
      } catch (const std::exception& e) {
        missing = e.what();
      }
      if (!missing.empty()) {
        say("%s", missing.c_str());
        return 1;
      }
    }
#endif
    return 0;
  }
  const std::string runtype = opt("runtype", "Energy");
  if (runtype != "Energy" && runtype != "Geometry" && runtype != "Vibration" && runtype != "MD")
    fail("runtype must be Energy, Geometry, Vibration or MD");
  const double delta = num("delta", 0.01);
  if (!(delta > 0 && delta <= 0.1)) fail("delta must be between 0 and 0.1 A");
  mlp::OptOptions oo;
  oo.fmax = num("fmax", 0.05);
  oo.steps = static_cast<int>(num("steps", 200));
  oo.timelimit = num("timelimit", 0) * 60;
  oo.method = opt("optimizer", "FIRE");
  if (oo.method != "FIRE" && oo.method != "BFGS") fail("optimizer must be FIRE or BFGS");
  oo.cell = opt("relax", "atoms") == "cell";
  const double pressure_gpa = num("pressure", 0);
  oo.pressure = pressure_gpa * GPA_TO_EV_A3;
  mlp::MDOptions mo;
  mo.ensemble = opt("ensemble", "NVE");
  if (mo.ensemble != "NVE" && mo.ensemble != "NVT") fail("ensemble must be NVE or NVT");
  mo.dt_fs = num("timestep", 1.0);
  mo.temperature = num("temperature", 300);
  mo.tau_fs = num("tau", 100);
  mo.steps = static_cast<int>(num("mdsteps", 1000));
  mo.every = std::max(1, static_cast<int>(num("every", 10)));
  mo.seed = static_cast<unsigned>(num("seed", 1));
  mo.timelimit = oo.timelimit;
  if (runtype == "MD" && !(mo.dt_fs > 0 && mo.dt_fs <= 10)) fail("timestep must be between 0 and 10 fs");
  if (runtype == "MD" && mo.temperature < 0) fail("temperature must not be negative");
  if (runtype == "MD" && mo.steps < 1) fail("mdsteps must be at least 1");

  mlp::Structure s;
  try {
    s = mlp::read_extxyz(body);
    mlp::check_apart(s);
  } catch (const std::exception& e) {
    fail(std::string("cannot read the structure in the deck: ") + e.what());
  }
  if (oo.cell && runtype == "Geometry" && !s.periodic)
    fail("relax=cell needs a periodic structure; this one has no cell");

  const auto start = std::chrono::steady_clock::now();
  auto elapsed = [&] {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  };

  const char* mock = std::getenv("ECCE_MLP_MOCK");
#ifndef _WIN32
  std::unique_ptr<mlp::Worker> worker;
#endif
#ifdef ECCE_MLP_WITH_ML
  eccml::Published ml;
  std::unique_ptr<Native> engine;
  std::unique_ptr<eccml::Dispersion> d3;
#endif
  const std::string device = opt("device", "auto");
  if (device != "auto" && device != "cpu" && device != "card") fail("device must be auto, cpu or card");
  const bool in_process = opt("engine", "ecce") == "ecce-ml";
  mlp::Evaluator eval;
  std::string name, version, licence, weights = "-";
  std::string dispersion = opt("dispersion", "off");
  if (mock && std::string(mock) == "lj") {
    eval = [](const mlp::Structure& t) { return mlp::lennard_jones(t); };
    name = "mock (Lennard-Jones, built in)";
    version = "ecce-mlp-driver";
    licence = "none (test calculator)";
  } else if (in_process) {
#ifdef ECCE_MLP_WITH_ML
    say("Loading the model %s", opt("model", "medium-mpa-0").c_str());
    try {
      ml = open_native(s, d3);
    } catch (const std::exception& e) {
      fail(e.what());
    }
    engine.reset(new Native(ml, d3.get(), opt("dtype", "float32") == "float32"));
    try {
      engine->choose(device, runtype == "Geometry" || runtype == "MD" || runtype == "Vibration", s);
    } catch (const std::exception& e) {
      fail(e.what());
    }
    eval = [&](const mlp::Structure& t) { return engine->compute(t); };
    name = "MACE " + opt("model", "medium-mpa-0") + (ml.own ? " (own model file, not a published model)" : ""), version = "ECCE-ML 1.0", licence = ml.licence,
    weights = ml.folder;
    if (d3) dispersion = "on, " + d3->describe();
#else
    fail("this ecce-mlp-driver was built without ECCE-ML (engine=ecce-ml). It is part of an ECCE "
         "installation on the machine that runs the calculation; the driver that ecce-mlp-setup builds "
         "works with the Python environment only.");
#endif
  } else {
#ifdef _WIN32
    fail("the Python environment cannot be used on Windows. Select \"ECCE-ML (included)\" as the program.");
#else
    if (argc < 3) fail("the potential needs a worker: ecce-mlp-driver <deck> <python> <ecce-mlp.py>, or engine=ecce-ml in the deck");
    std::vector<std::string> command(argv + 2, argv + argc);
    command.push_back("--worker");
    // Loading takes from seconds to minutes; without a line the run looks dead.
    say("Loading the model %s", opt("model", "medium-mpa-0").c_str());
    try {
      worker.reset(new mlp::Worker(command, s, opt("model", "medium-mpa-0"),
                                   opt("dtype", "float32"), opt("dispersion", "off")));
    } catch (const std::exception& e) {
      fail(e.what());
    }
    eval = [&](const mlp::Structure& t) { return worker->evaluate(t); };
    name = worker->name, version = worker->version, licence = worker->licence,
    weights = worker->weights;
#endif
  }

  eval = mlp::checked(eval);

  say("ecce-mlp 1.0");
  if (in_process) {
    say("ECCE-ML uses the MACE potentials [1]; the MACE-MP models are described in [2].");
    say("  [1] I. Batatia, D. P. Kovacs, G. N. C. Simm, C. Ortner, G. Csanyi, Adv. Neural Inf. Process. Syst. 35 (2022).");
    say("  [2] I. Batatia et al., arXiv:2401.00096.");
    if (dispersion != "off") {
      say("D3(BJ) dispersion is described in [3] and [4], the parameters of r2SCAN in [5].");
      say("  [3] S. Grimme, J. Antony, S. Ehrlich, H. Krieg, J. Chem. Phys. 132, 154104 (2010).");
      say("  [4] S. Grimme, S. Ehrlich, L. Goerigk, J. Comput. Chem. 32, 1456 (2011).");
      say("  [5] S. Ehlert et al., J. Chem. Phys. 154, 061101 (2021).");
    }
  }
  say("Model:        %s", name.c_str());
  say("Version:      %s", version.c_str());
  say("Licence:      %s", licence.c_str());
  if (licence == "ASL")
    say("Notice:       This model is under the Academic Software License (no commercial use).");
  std::string precision = opt("dtype", "float32");
#ifdef ECCE_MLP_WITH_ML
  if (engine && engine->onCard() && runtype == "Geometry" && oo.fmax < Native::kSingleLimit) precision += ", the last steps in float64";
#endif
  say("Precision:    %s", precision.c_str());
#ifdef ECCE_MLP_WITH_ML
  if (engine) say("Computed on:  %s", engine->place().c_str());
#endif
  say("Dispersion:   %s", dispersion.c_str());
  say("Engine:       ECCE (ecce-mlp-driver)");
  say("Run type:     %s", runtype.c_str());
  say("Atoms:        %d   periodic: %s", s.natoms(), s.periodic ? "yes" : "no");
  if (runtype == "Geometry") {
    say("Optimiser:    %s%s", oo.method.c_str(),
        oo.cell ? ", atoms and cell (exponential cell parametrisation)" : ", atoms only");
    if (oo.cell && pressure_gpa != 0) say("Pressure:     %g GPa", pressure_gpa);
    say("convergence: fmax %g eV/A", oo.fmax);
    if (oo.timelimit > 0)
      say("Limits:       %d steps, %g minutes", oo.steps, oo.timelimit / 60);
    else
      say("Limits:       %d steps", oo.steps);
  }
  if (runtype == "MD") {
    say("Dynamics:     %s, velocity Verlet, time step %g fs, %d steps, a frame every %d steps",
        mo.ensemble.c_str(), mo.dt_fs, mo.steps, mo.every);
    if (mo.ensemble == "NVT")
      say("Temperature:  %g K (Bussi thermostat, time constant %g fs)", mo.temperature, mo.tau_fs);
    else
      say("Temperature:  %g K (initial velocities only)", mo.temperature);
    if (mo.timelimit > 0) say("Limits:       %g minutes", mo.timelimit / 60);
  }
  if (runtype == "Vibration")
    say("Hessian:      central differences of the forces, step %g A, %d force calls", delta,
        6 * s.natoms());
  if (weights != "-") say("Weights:      %s %s", in_process ? "in" : "cached in", weights.c_str());
  say("Note:         energies are for screening, not for reporting.");
  say("%s", "");

  std::remove("ecce-mlp.extxyz");
  std::ofstream traj("ecce-mlp.extxyz");
  int frames = 0;
  auto record = [&](const mlp::Structure& t, const mlp::Result& r, double fm) {
    ++frames;
    traj << mlp::extxyz_frame(t, r.energy) << std::flush;
    // Only an optimisation has steps: an Energy or Vibration run printing a
    // Step block would show an Optimisation in the Progress box.  The Eh
    // value is what the box reads (it shows every energy in Eh).
    if (runtype == "Geometry") {
      say("Step %4d", frames - 1);
      say("  Energy %.8f eV  %.8f Eh", r.energy, r.energy * EV_TO_HARTREE);
      say("  Fmax   %.5f eV/A", fm);
      say("  Time   %.1f s", elapsed());
    } else {
      say("Energy:       %.8f eV", r.energy);
      say("Fmax:         %.5f eV/A", fm);
    }
    frame_block(frames, t, r.energy);
  };

  mlp::Structure last = s;
  mlp::Result result;
  std::string stopped;
  bool converged = true;
  int opt_steps = 0;
  try {
    if (runtype == "Energy" || runtype == "Vibration") {
      result = eval(s);
      double fm = mlp::max_row_norm(result.forces);
      record(s, result, fm);
      if (runtype == "Vibration") {
        if (fm > 0.05)
          say("Warning:      the forces are not small (Fmax %.3f eV/A); the frequencies are only "
              "meaningful at a minimum.", fm);
        mlp::Vibrations v = mlp::vibrations(s, delta, eval, [&](int i, int n) {
          say("Displacement %d of %d   Time %.1f s", i, n, elapsed());
        });
        const int N = 3 * s.natoms();
        say("%s", "");
        say("ECCE-MLP-VIB %d %d", N, s.natoms());
        for (int k = 0; k < N; ++k) {
          say("mode %d %.4f", k + 1, v.freq[k]);
          for (int a = 0; a < s.natoms(); ++a)
            say("%16.10f %16.10f %16.10f", v.modes[N * k + 3 * a], v.modes[N * k + 3 * a + 1],
                v.modes[N * k + 3 * a + 2]);
        }
        say("ECCE-MLP-ENDVIB");
        say("%s", "");
        say("Frequencies (cm-1; negative = imaginary), %d rigid motions removed:", v.rigid);
        int nimag = 0;
        for (int k = v.rigid; k < N; k += 6) {
          std::string row = " ";
          char buf[32];
          for (int j = k; j < std::min(N, k + 6); ++j) {
            std::snprintf(buf, sizeof buf, " %10.2f", v.freq[j]), row += buf;
          }
          say("%s", row.c_str());
        }
        for (int k = v.rigid; k < N; ++k) nimag += v.freq[k] < -1e-6;
        if (nimag) say("Imaginary frequencies: %d", nimag);
      }
    } else if (runtype == "Geometry") {
      const auto step = [&](int, const mlp::Structure& t, const mlp::Result& r, double fm) { record(t, r, fm); };
      mlp::OptOutcome o;
#ifdef ECCE_MLP_WITH_ML
      if (engine && engine->onCard() && oo.fmax < Native::kSingleLimit) {
        mlp::OptOptions rough = oo;
        rough.fmax = Native::kSingleLimit;
        o = mlp::optimize(s, rough, eval, step, elapsed);
        const int before = o.steps;
        if (o.converged && before < oo.steps) {
          engine->exact();
          say("The forces are below %g eV/A; the processor finishes in double precision.", Native::kSingleLimit);
          rough = oo;
          rough.steps -= before;
          o = mlp::optimize(o.s, rough, eval, step, elapsed);
          o.steps += before;
          if (o.stopped.compare(0, 10, "step limit") == 0) o.stopped = "step limit of " + std::to_string(oo.steps);
        } else if (o.converged) {
          o.converged = false, o.stopped = "step limit of " + std::to_string(oo.steps);
        }
      } else
#endif
        o = mlp::optimize(s, oo, eval, step, elapsed);
      last = o.s, result = o.r, converged = o.converged, stopped = o.stopped, opt_steps = o.steps;
    } else {
      mlp::MDOutcome o = mlp::molecular_dynamics(
          s, mo, eval,
          [&](const mlp::MDFrame& f, const mlp::Structure& t, const mlp::Result& r) {
            ++frames;
            char extra[64];
            std::snprintf(extra, sizeof extra, " time=%.6f", f.time_ps);
            traj << mlp::extxyz_frame(t, r.energy, extra) << std::flush;
            say("MD step %6d  time %.4f ps  Epot %.8f eV  Ekin %.8f eV  T %.2f K  Etot %.8f eV  "
                "Etot %.8f Eh  Time %.1f s", f.step, f.time_ps, f.epot, f.ekin, f.temperature,
                f.epot + f.ekin, (f.epot + f.ekin) * EV_TO_HARTREE, elapsed());
            frame_block(frames, t, r.energy, f.time_ps);
          },
          elapsed);
      last = o.s, result = o.r, stopped = o.stopped;
      say("%s", "");
      say("MD finished: %d steps, mean temperature %.2f K, total energy drift %.3e eV/atom/ps",
          o.steps, o.mean_temperature, o.drift_ev_atom_ps);
      if (o.highest_temperature > std::max(10000.0, 10 * mo.temperature))
        say("WARNING: the temperature reached %.3g K. The results are not usable: atoms were too close at the "
            "start (optimise the geometry first) or the time step of %g fs is too long.", o.highest_temperature, mo.dt_fs);
    }
  } catch (const std::exception& e) {
    fail(e.what());
  }
  if (runtype == "Energy" || runtype == "Vibration") last = s;

  say("%s", "");
  say("ECCE-MLP-FINAL");
  say("energy: %.10f", result.energy);
  say("forces:");
  for (int a = 0; a < last.natoms(); ++a)
    say("%-2s %16.10f %16.10f %16.10f", last.symbols[a].c_str(), result.forces[3 * a],
        result.forces[3 * a + 1], result.forces[3 * a + 2]);
  if (last.periodic && result.has_stress) {
    say("stress (kbar):");
    const auto& v = result.stress;
    double full[9] = {v[0], v[5], v[4], v[5], v[1], v[3], v[4], v[3], v[2]};
    for (int i = 0; i < 3; ++i)
      say("%16.8f %16.8f %16.8f", -full[3 * i] * EV_A3_TO_KBAR, -full[3 * i + 1] * EV_A3_TO_KBAR,
          -full[3 * i + 2] * EV_A3_TO_KBAR);
  }
  say("ECCE-MLP-ENDFINAL");
  say("%s", "");
  if (runtype == "Geometry") {
    if (converged)
      say("Optimisation converged after %d steps.", opt_steps);
    else
      say("ecce-mlp: NOT CONVERGED: stopped at the %s; the last structure is kept.", stopped.c_str());
  }
  if (runtype == "MD" && !stopped.empty())
    say("ecce-mlp: STOPPED: the %s was reached; the last structure is kept.", stopped.c_str());
#ifdef ECCE_MLP_WITH_ML
  if (engine) engine->report();
#endif
  say("Total energy: %.8f eV (%.8f Hartree)", result.energy, result.energy * EV_TO_HARTREE);
#ifndef _WIN32
  worker.reset();
#endif
  say("ecce-mlp terminated normally");
  return 0;
}
