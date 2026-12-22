// ecce-pw, stage 1 (#1184): reads and checks pseudopotential files.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "formfactor.hpp"
#include "radial.hpp"

using namespace pw;

static const char* usage =
    "usage: ecce-pw check FILE.upf ...        what the file holds, and whether ecce-pw can use it\n"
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
  std::fputs(usage, stderr);
  return 2;
}
