// qm_fitted_hessian (#1472): second derivatives and dipole derivatives of the
// fitted energy against central differences of the fitted gradient, which
// qm_gradient_fitted holds to the fitted energy.  All geometries are off
// equilibrium and without symmetry.
#include <cmath>
#include <iostream>
#include "gradient.hpp"
#include "hessian.hpp"
#include "scf.hpp"
#include "vibration.hpp"

using namespace qm;

int main(int argc, char** argv) {
  BasisLibrary lib(argc > 1 ? argv[1] : "");
  int fails = 0;
  struct Case { const char *name, *method, *basis; bool open; std::vector<Atom> atoms; };
  const std::vector<Atom> h2o = {{8, {0, 0, 0.2216}}, {1, {0, 1.4309, -0.8867}}, {1, {0.1, -1.37, -0.9}}};
  const std::vector<Atom> nh2 = {{7, {0, 0, 0.25}}, {1, {0, 1.55, -0.95}}, {1, {0.1, -1.5, -1.0}}};
  const std::vector<Atom> hcooh = {{6, {0, 0.8, 0}}, {8, {2.2, 0.1, 0.1}}, {8, {-2.1, -0.7, 0}}, {1, {0.1, 2.85, -0.1}}, {1, {-1.5, -2.45, 0.2}}};
  for (const Case& c : {Case{"H2O", "hf", "STO-3G", false, h2o}, Case{"H2O", "hf", "6-31G*", false, h2o}, Case{"H2O", "pbe", "6-31G*", false, h2o},
                        Case{"H2O", "b3lyp", "def2-TZVP", false, h2o}, Case{"NH2", "hf", "6-31G*", true, nh2}, Case{"NH2", "pbe0", "def2-SVP", true, nh2},
                        Case{"HCOOH", "hf", "6-31G*", false, hcooh}}) {
    Molecule m;
    m.atoms = c.atoms;
    if (c.open) m.multiplicity = 2;
    ScfOptions so;
    so.method = c.method;
    so.fit = true;
    if (c.open) so.reference = Reference::Unrestricted;
    so.conv_grad = 1e-10;  // the plateau rule accepts ten times this
    so.conv_energy = 1e-11;
    Basis b0(m, lib, c.basis, 1);
    const ScfResult ref = run_scf(b0, m, so);
    auto point = [&](const Molecule& mm) {
      Basis b(mm, lib, c.basis, 1);
      const ScfResult r = run_scf(b, mm, so, &ref);
      PointEval pe;
      pe.grad = scf_gradient(b, mm, so, r);
      for (int k = 0; k < 3; ++k) pe.dipole[k] = r.dipole[k];
      return pe;
    };
    const Derivatives num = finite_difference_derivatives(m, 0.002, point), ana = rhf_hessian(b0, m, so, ref);
    ScfOptions ex = so;
    ex.fit = false;
    const double shift = (rhf_hessian(b0, m, ex, run_scf(b0, m, ex)).hessian - ana.hessian).cwiseAbs().maxCoeff();
    const double dh = (ana.hessian - num.hessian).cwiseAbs().maxCoeff(), dd = (ana.dmu - num.dmu).cwiseAbs().maxCoeff();
    // the exact Hessian must not pass for the fitted one
    const double tol = std::string(c.method) == "hf" ? 1e-5 : 2e-5;
    const bool ok = ref.converged && !ref.fitting_set.empty() && dh < tol && dd < 1e-5 && shift > 0;
    fails += !ok;
    std::cout << (ok ? "ok    " : "FAIL  ") << c.name << " " << c.method << "/" << c.basis << (c.open ? " unrestricted" : "")
              << "  max |dH| " << dh << "  dipole derivatives " << dd << "  (exact - fitted Hessian " << shift << ")" << std::endl;
  }
  return fails != 0;
}
