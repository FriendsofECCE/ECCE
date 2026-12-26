// ecce-pw: runs an input file; "check" and "form" look at pseudopotential files.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <fstream>
#include <iostream>
#ifdef _OPENMP
#include <omp.h>
#endif

#include "formfactor.hpp"
#include "output.hpp"
#include "radial.hpp"

using namespace pw;

static const char* usage =
    "usage: ecce-pw [-o OUT] [--threads N] INPUT   self-consistent calculation (docs/pw/README.md)\n"
    "       ecce-pw check FILE.upf ...        what the file holds, and whether ecce-pw can use it\n"
    "       ecce-pw form FILE.upf Q [Q ...]   its form factors at |G| = Q (1/bohr), Hartree atomic units\n";

static int check(const char* path) {
  const Pseudopotential p = readUpf(path);
  const FormFactors f(p);
  const char* xc[] = {"PBE", "LDA (Perdew-Wang)", "LDA (Perdew-Zunger)", "not one ecce-pw does"};
  std::printf("%s\n", path);
  std::printf("  element            %s, %g valence electrons, %s relativistic\n", p.element.c_str(), p.zValence,
              p.relativistic.empty() ? "?" : p.relativistic.c_str());
  std::printf("  functional         %s (%s)\n", p.functionalText.c_str(), xc[static_cast<int>(p.functional)]);
  std::printf("  mesh               %zu points to %g bohr\n", p.r.size(), p.r.back());
  std::printf("  projectors        ");
  for (const Projector& b : p.projectors) std::printf(" %c", "spdf"[b.l]);
  std::printf("\n  atomic orbitals   ");
  for (const AtomicOrbital& o : p.orbitals) std::printf(" %s(%g)", o.label.c_str(), o.occupation);
  std::printf(p.orbitals.empty() ? " none\n" : "\n");
  std::printf("  core correction    ");
  if (p.coreCorrection) std::printf("yes, %.6f electrons\n", f.rhoCore(0));
  else std::printf("no\n");
  const double charge = f.rhoAtom(0);
  std::printf("  atomic density     %.6f electrons\n", charge);
  std::printf("  local, G=0 term    %.6f Hartree bohr^3\n", f.localZero());
  bool good = true;
  auto warn = [&](const char* text) { std::printf("  WARNING            %s\n", text); good = false; };
  if (p.functional == Functional::Other) warn("made for a functional other than PBE and LDA");
  if (std::fabs(charge - p.zValence) > 0.01) warn("the atomic density does not hold z_valence electrons");
  for (std::size_t i = 0; i < p.orbitals.size(); ++i) {
    std::vector<double> square = p.orbitals[i].rchi;
    for (double& x : square) x *= x;
    if (std::fabs(integrate(square, p.rab, square.size()) - 1) > 0.01) warn("an atomic orbital is not normalised");
  }
  std::printf("  result             %s\n", good ? "ok" : "usable, see the warnings");
  return 0;
}

static int form(int argc, char** argv) {
  const Pseudopotential p = readUpf(argv[0]);
  const FormFactors f(p);
  std::printf("# q local_short local_long rho_atom rho_core");
  for (std::size_t i = 0; i < p.projectors.size(); ++i) std::printf(" beta%zu_%c", i + 1, "spdf"[p.projectors[i].l]);
  for (std::size_t i = 0; i < p.orbitals.size(); ++i) std::printf(" chi%zu_%c", i + 1, "spdf"[p.orbitals[i].l]);
  std::printf("\n");
  for (int a = 1; a < argc; ++a) {
    char* end = nullptr;
    const double q = std::strtod(argv[a], &end);
    if (*end || end == argv[a] || !(q >= 0) || !std::isfinite(q)) throw Error(std::string("Q is not a number >= 0: ") + argv[a]);
    // At q = 0 the finite part, so that short + long is localZero().
    const double lr = q > 0 ? f.localLong(q) : f.localZero() - f.localShort(0);
    std::printf("%.12g %.12e %.12e %.12e %.12e", q, f.localShort(q), lr, f.rhoAtom(q), f.rhoCore(q));
    for (std::size_t i = 0; i < p.projectors.size(); ++i) std::printf(" %.12e", f.projector(i, q));
    for (std::size_t i = 0; i < p.orbitals.size(); ++i) std::printf(" %.12e", f.orbital(i, q));
    std::printf("\n");
  }
  return 0;
}

// The exit status of the other built-in codes for a run that did not converge.
static const int kNotConverged = 241;

static int calculate(int argc, char** argv) {
  std::string input, output;
  for (int a = 1; a < argc; ++a) {
    const std::string w = argv[a];
    if (w == "-o" && a + 1 < argc) output = argv[++a];
    else if (w == "--threads" && a + 1 < argc) {
      const int n = std::atoi(argv[++a]);
      if (n < 1) throw Error("--threads needs a number from 1");
#ifdef _OPENMP
      omp_set_num_threads(n);
#endif
    } else if (!w.empty() && w[0] == '-') throw Error("unknown option " + w);
    else if (input.empty()) input = w;
    else throw Error("two input files: " + input + " and " + w);
  }
  std::ifstream is(input);
  if (!is) throw Error("cannot read " + input);
  std::ofstream file;
  if (!output.empty()) {
    file.open(output);
    if (!file) throw Error("cannot write " + output);
  }
  std::ostream& os = output.empty() ? std::cout : file;
  const auto t0 = std::chrono::steady_clock::now();
  int threads = 1;
#ifdef _OPENMP
  threads = omp_get_max_threads();
#endif
  try {
    const Input in = parseInput(is, folderOf(input));
    auto first = std::make_unique<PlaneWaveSystem>(in.crystal, in.scf);
    writeHead(os, in, *first, threads);
    const auto iteration = [&](const Iteration& i) { writeIteration(os, i); };
    Relaxation done;
    bool sensible = true;
    if (in.relax.atoms) {
      done = relax(std::move(first), in.scf, in.relax, {[&] { writeIterationHead(os, in.scf.spin); }, iteration, [&](const RelaxStep& s) { writeRelaxStep(os, in, s); }});
      sensible = writeRelaxEnd(os, in, done);
    } else {
      writeIterationHead(os, in.scf.spin);
      done.scf = first->run(iteration);
      done.system = std::move(first);
      done.converged = done.scf.converged;
    }
    const PlaneWaveSystem& system = *done.system;
    const ScfResult& r = done.scf;
    writeResult(os, system, r);
    // A relaxation has made them already.
    if (!done.forces.total.empty()) writeForces(os, system, done.forces);
    else if (in.forces) writeForces(os, system, forces(system, r));
    if (done.stress) writeStress(os, *done.stress);
    else if (in.stress) writeStress(os, stress(system, r));
    bool good = done.converged;
    if (in.vibrations.wanted && good) {
      writeVibrationHead(os, in, done.forces.total.empty() ? forces(system, r) : done.forces);
      const Vibrations v = vibrations(system, r, in.vibrations, [&](const Displacement& d) { writeDisplacement(os, system, d); });
      writeVibrations(os, system, v);
    } else if (in.vibrations.wanted) os << "\nNo vibrations: the calculation of the structure did not converge\n";
    if (!in.path.empty() && r.converged) {
      const int most = std::max(system.occupied(0), system.occupied(1)), least = most + 1;
      const int bands = in.pathBands ? in.pathBands : std::max(most + 4, system.bands());
      if (bands < least) throw Error("path_bands: " + std::to_string(least) + " are needed, one of them empty");
      for (int s = 0; s < system.spins(); ++s) {
        const BandPath path = bandsAlong(system, s ? r.potentialDown : r.potential, in.path, bands);
        writePath(os, in, system, r, path, s);
        good = good && std::count(path.converged.begin(), path.converged.end(), false) == 0;
      }
    } else if (!in.path.empty()) os << "\nNo band structure: the self-consistent field did not converge\n";
    if (in.dos.wanted && r.converged) {
      const int least = system.occupied() + 1;
      const int bands = in.dos.bands ? in.dos.bands : std::max(system.occupied() + 4, system.bands());
      if (bands < least) throw Error("dos_bands: " + std::to_string(least) + " are needed, one of them empty");
      const Dos dos = densityOfStates(system, r, in.dos, bands);
      writeDos(os, in, system, r, dos);
      good = good && !dos.unconverged;
    } else if (in.dos.wanted) os << "\nNo density of states: the self-consistent field did not converge\n";
    char b[80];
    std::snprintf(b, sizeof b, "Wall time %.2f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    os << b << (good ? sensible ? "ecce-pw finished normally\n" : "ecce-pw finished normally, but the relaxed cell is doubtful: see WARNING above\n" : "ecce-pw stopped without converging\n");
    return good ? 0 : kNotConverged;
  } catch (const std::exception& e) {
    if (file.is_open()) file << "\necce-pw: error: " << e.what() << "\n";
    throw;
  }
}

int main(int argc, char** argv) {
  if (argc >= 4 && !std::strcmp(argv[1], "form")) {
    try { return form(argc - 2, argv + 2); }
    catch (const Error& e) { std::fprintf(stderr, "ecce-pw: %s\n", e.what()); return 1; }
  }
  if (argc >= 3 && !std::strcmp(argv[1], "check")) {
    int status = 0;
    for (int a = 2; a < argc; ++a) {
      try { check(argv[a]); }
      catch (const Error& e) { std::fprintf(stderr, "ecce-pw: %s\n", e.what()); status = 1; }
    }
    return status;
  }
  if (argc < 2 || !std::strcmp(argv[1], "check") || !std::strcmp(argv[1], "form")) {
    std::fputs(usage, stderr);
    return 2;
  }
  if (!std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h")) {
    std::fputs(usage, stdout);
    return 0;
  }
  try { return calculate(argc, argv); }
  catch (const std::exception& e) { std::fprintf(stderr, "ecce-pw: error: %s\n", e.what()); return 1; }
}
