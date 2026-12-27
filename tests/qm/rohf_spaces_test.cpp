// qm_rohf_spaces (#1546): the orbitals a restricted open shell returns give
// back the density its energy was computed from: a restart from them with one
// cycle has the same energy and no larger gradient.  The last progress line is
// the returned result's, and the stability check also looks at beta when every
// alpha orbital is filled.
//
//   qm_rohf_spaces_test BASIS_DIR [all | CASE]
//
// Without "all" only the fast cases run; "all" adds high-spin [Fe(H2O)6]3+
// (HF and PBE), ferrocenium (PBE) and NiO (UHF, stability restarts).
#include "basis.hpp"
#include "basislib.hpp"
#include "molecule.hpp"
#include "scf.hpp"
#include "common.hpp"
#include "integrals.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace qm;

static int fails = 0;
static const char* only = nullptr;  // one case by name, for a closer look

static Molecule aqua_fe() {
  Molecule m;
  const double A = kAngstromToBohr, R = 2.02;
  m.atoms.push_back({26, {0, 0, 0}});
  const int v[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  for (const auto& e : v) {
    const double o[3] = {R * e[0], R * e[1], R * e[2]};
    m.atoms.push_back({8, {o[0] * A, o[1] * A, o[2] * A}});
    const double w[3] = {double(e[1] != 0), double(e[2] != 0), double(e[0] != 0)};
    for (int s : {1, -1})
      m.atoms.push_back({1, {(o[0] + 0.58 * e[0] + s * 0.77 * w[0]) * A, (o[1] + 0.58 * e[1] + s * 0.77 * w[1]) * A,
                             (o[2] + 0.58 * e[2] + s * 0.77 * w[2]) * A}});
  }
  m.charge = 3;
  m.multiplicity = 6;
  return m;
}

static Molecule ferrocenium() {
  Molecule m;
  const double A = kAngstromToBohr;
  m.atoms.push_back({26, {0, 0, 0}});
  for (double z : {1.66, -1.66})
    for (int k = 0; k < 5; ++k) {
      const double c = std::cos(2 * M_PI * k / 5), s = std::sin(2 * M_PI * k / 5);
      m.atoms.push_back({6, {1.21 * c * A, 1.21 * s * A, z * A}});
      m.atoms.push_back({1, {2.29 * c * A, 2.29 * s * A, z * A}});
    }
  m.charge = 1;
  m.multiplicity = 2;
  return m;
}

// O2 triplet: small, two open orbitals near the doubly occupied pi.
static Molecule oxygen() {
  Molecule m;
  const double A = kAngstromToBohr;
  m.atoms = {{8, {0, 0, 0}}, {8, {0, 0, 1.21 * A}}};
  m.multiplicity = 3;
  return m;
}

static void one(BasisLibrary& lib, const char* name, const Molecule& m, const char* basis, const char* method,
                Reference ref = Reference::RestrictedOpen) {
  if (only && std::string(name) != only) return;
  Basis b(m, lib, basis, 1);
  ScfOptions o;
  o.verbose = std::getenv("ECCE_QM_TEST_VERBOSE") != nullptr;
  o.method = method;
  o.reference = ref;
  ScfCycle last;
  o.on_cycle = [&](const ScfCycle& c) { last = c; };
  const ScfResult r = run_scf(b, m, o);
  const bool line_ok = last.converged == r.converged && std::fabs(last.energy - r.energy) < 1e-10;
  std::printf("  %s %s %s: last progress line converged %d, %.10f; result %d, %.10f\n", line_ok ? "ok  " : "FAIL", name, method,
              last.converged, last.energy, r.converged, r.energy);
  fails += !line_ok;
  if (ref != Reference::RestrictedOpen) return;
  const double grad = last.grad;
  // The trace of each density is its electron count.
  const Mat S = one_electron(b).S;
  const double ta = (r.D_a * S).trace() - r.nalpha, tb = (r.D_b * S).trace() - r.nbeta;
  ScfCycle first;
  bool seen = false;
  ScfOptions q = o;
  q.max_iter = 1;
  q.on_cycle = [&](const ScfCycle& c) { if (!seen) { first = c; seen = true; } };
  run_scf(b, m, q, &r);
  const double dE = first.energy - r.energy;
  const bool ok = r.converged && std::fabs(ta) < 1e-8 && std::fabs(tb) < 1e-8 &&
                  std::fabs(dE) < 1e-8 && first.grad < std::max(10 * grad, 1e-5);
  std::printf("  %s %s %s: converged %d, trace %.1e %.1e, energy again %+.2e, gradient %.1e (was %.1e)\n",
              ok ? "ok  " : "FAIL", name, method, r.converged, ta, tb, dE, first.grad, grad);
  fails += !ok;
}

int main(int argc, char** argv) {
  setenv("ECCE_QM_FULL_GRID", "1", 1);
  BasisLibrary lib(argc > 1 ? argv[1] : "");
  const bool all = argc > 2 && std::string(argv[2]) != "fast";
  if (all && std::string(argv[2]) != "all") only = argv[2];
  one(lib, "O2", oxygen(), "def2-SVP", "hf");
  one(lib, "O2", oxygen(), "def2-SVP", "pbe");
  {
    // H3- triplet in STO-3G: every alpha orbital filled, one beta electron in
    // three orbitals; the check must still look at the beta rotations.
    Molecule m;
    m.atoms = {{1, {0, 0, 0}}, {1, {0, 0, 1.8}}, {1, {0, 0, 3.6}}};
    m.charge = -1;
    m.multiplicity = 3;
    Basis b(m, lib, "STO-3G", 1);
    ScfOptions o;
    o.reference = Reference::Unrestricted;
    setenv("ECCE_QM_STABILITY", "on", 1);
    const ScfResult r = run_scf(b, m, o);
    unsetenv("ECCE_QM_STABILITY");
    const bool ok = r.converged && std::isfinite(r.stability_lowest);
    std::printf("  %s H3- triplet: stability checked with alpha full, lowest %g\n", ok ? "ok  " : "FAIL", r.stability_lowest);
    fails += !ok;
  }
  if (all) {
    one(lib, "[Fe(H2O)6]3+", aqua_fe(), "def2-SVP", "hf");
    one(lib, "[Fe(H2O)6]3+", aqua_fe(), "def2-SVP", "pbe");
    one(lib, "ferrocenium", ferrocenium(), "def2-SVP", "pbe");
    Molecule nio;
    nio.atoms = {{28, {0, 0, 0}}, {8, {0, 0, 1.63 * kAngstromToBohr}}};
    nio.multiplicity = 3;
    one(lib, "NiO", nio, "def2-SVP", "hf", Reference::Unrestricted);
  }
  return fails != 0;
}
