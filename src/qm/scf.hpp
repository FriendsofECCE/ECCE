// Self-consistent field: RHF/UHF/ROHF and the Kohn-Sham equivalents.
#pragma once
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "basis.hpp"
#include "common.hpp"
#include "integrals.hpp"
#include "molecule.hpp"
#include "xc.hpp"

namespace qm {

class DfStore;

enum class Reference { Restricted, Unrestricted, RestrictedOpen };

// One SCF cycle, for progress reports.  dE is NaN on the first cycle.
struct ScfCycle {
  int cycle = 0;
  double energy = 0, dE = 0, grad = 0;
  bool converged = false;
  bool by_plateau = false;  // converged on the energy-plateau rule
};

// One SCF step as kept for teaching: the energy of the density the step began
// with, and the orbitals its Fock matrix gives.  The seven terms add up to energy.
struct ScfStep {
  double e_one = 0, e_coulomb = 0, e_exchange_hf = 0, e_xc = 0, e_nuc = 0, e_solvent = 0, e_disp = 0;
  double energy = 0, dE = 0, grad = 0;   // dE is NaN in the first step
  Vec eps_a, eps_b;                      // hartree; equal unless unrestricted
  Mat C_a, C_b;                          // only up to kStepOrbitals functions
};
constexpr int kStepOrbitals = 30;

struct ScfOptions {
  std::string method = "hf";      // hf, svwn, pbe, b3lyp, pbe0, cam-b3lyp, wb97x, lc-wpbe
  Reference reference = Reference::Restricted;
  int max_iter = 150;
  double conv_energy = 1e-10;     // hartree
  double conv_grad = 1e-7;        // max |orbital gradient|
  int grid_radial = 99;
  int grid_angular = 590;
  bool grid_prune = true;         // thin the angular grid near the nuclei
  // Closed shells: a small grid carries the SCF to near convergence; the
  // converged result is the full grid's (off: ECCE_QM_FULL_GRID, for tests).
  bool small_grid_cycles = !std::getenv("ECCE_QM_FULL_GRID");
  // Orbitals of equal energy lined up with the symmetry axes (align.hpp; off:
  // ECCE_QM_RAW_ORBITALS, for tests).
  bool align = !std::getenv("ECCE_QM_RAW_ORBITALS");
  bool verbose = false;
  // Unrestricted singlet: look for a spin-polarised (broken-symmetry) solution
  // below the closed-shell one (see run_scf).
  bool guess_mix = false;
  // With guess_mix and closed-shell orbitals given: look again, as at a new
  // scan point.  Otherwise given orbitals keep their state.
  bool guess_mix_again = false;
  // Improved virtual orbitals (Hunt-Goddard) for a converged closed-shell run.
  bool ivo = false;
  // Uniform electric field (a.u.): H += F.r.  Used by the finite-field
  // polarisability; the dipole printed is unchanged in definition.
  double field[3] = {0, 0, 0};
  // Implicit solvent (CPCM): static dielectric constant, 0 = vacuum.  The
  // cavity spheres are cavity_scale times the Bondi radii.
  double solvent_eps = 0;
  double cavity_scale = 1.2;
  // Coulomb and exact exchange by density fitting (df.hpp) instead of the
  // stored four-centre integrals.
  bool fit = false;
  // Dispersion correction: "" none, "d3bj" Grimme D3 with BJ damping.
  std::string dispersion;
  bool keep_steps = false;        // fill ScfResult::steps
  // Beyond Ar, start with ADIIS and a level shift (off: Pulay's method alone).
  bool adiis_start = !std::getenv("ECCE_QM_NO_ADIIS");
  std::function<void(const ScfCycle&)> on_cycle;  // called after every cycle
};

struct ScfResult {
  bool converged = false;
  std::string convergence_note;  // set when the energy-plateau rule ended the run
  int iterations = 0;
  double energy = 0, e_nuc = 0, e_one = 0, e_coulomb = 0, e_exchange_hf = 0, e_xc = 0;
  // Set by energy_components(): the functional's exchange and correlation
  // (xc_split false where libxc has no split) and the exact exchange at weight 1.
  bool have_components = false, xc_split = false;
  double e_x_dft = 0, e_c_dft = 0, e_exchange_exact = 0;
  Reference reference = Reference::Restricted;
  // Orbitals.  Restricted and restricted-open: eps_b = eps_a, C_b = C_a.
  Vec eps_a, eps_b;
  Mat C_a, C_b;
  Vec occ_a, occ_b;               // 0 or 1 per spin orbital
  Mat D_a, D_b;
  Mat F_a, F_b;                   // Fock matrices of the last iteration (gradient)
  Mat S;
  std::vector<double> mulliken;   // net atomic charges
  double dipole[3] = {0, 0, 0};   // a.u., origin at the coordinate origin (derivatives use this)
  // The dipole as reported: about the centre of mass for an ion, where the
  // value depends on the origin; unchanged for a neutral system.
  double dipole_rep[3] = {0, 0, 0};
  double dipole_origin[3] = {0, 0, 0};  // bohr
  std::string dipole_origin_kind;       // "centre_of_mass" | "independent"
  double s2 = 0;                  // <S^2> (UHF/UKS; S(S+1) otherwise)
  double xc_electrons = 0;        // grid integral of the density (DFT)
  int nalpha = 0, nbeta = 0;
  double e_solvent = 0;           // CPCM: polarisation energy q.V/2, part of energy
  double e_disp = 0;              // D3(BJ) dispersion energy, part of energy
  bool ivo_applied = false;       // virtuals are IVOs, not canonical
  std::string fitting_set;        // name of the fitting set, empty: exact integrals
  int fitting_functions = 0;
  // The fitted integrals of this geometry, for its gradient and Hessian.
  std::shared_ptr<const DfStore> fit;
  // The smallest gap between an occupied and an empty orbital of one spin,
  // before IVOs; infinite if there is none or the SCF did not converge.
  double frontier_gap = INFINITY;
  // The SCF was started again (see run_scf) from a solution with first_gap, and
  // found one lower by lower_by; 0: none.
  bool second_start = false;
  // Lowest eigenvalue of the orbital Hessian (hartree; INFINITY: not checked)
  // and the Fock matrices the check took.
  double stability_lowest = INFINITY, stability_lower_by = 0;
  int stability_builds = 0;
  double first_gap = 0, lower_by = 0;
  // guess_mix.  Lost: polarised orbitals were given and the SCF came back to
  // the closed shell.  Given: polarised orbitals were given and still are.
  enum class Broken { NotAsked, Kept, None, NotConverged, Given, Lost, NotSinglet };
  Broken broken = Broken::NotAsked;
  double energy_closed = NAN;     // the closed-shell solution compared with,
  double broken_by = 0;           // and how far below it the one kept lies
  // Free atom: the shells filled ("1s2 2s2 2p4") and the number
  // of occupations of the valence shell compared.  Empty for anything else.
  std::string atom_configuration;
  int atom_starts = 0;
  std::vector<ScfStep> steps;     // of the start that was kept; empty unless keep_steps
  std::string ivo_note;           // why IVOs were asked for but not made
};

// Virtuals of F' = F - J_h + 2 K_h (h = HOMO, singlet-coupled hole), solved in
// the space orthogonal to the nocc occupied columns of C.  C and eps are
// updated in place for columns nocc..n-1; the occupied ones are untouched.
// Fprime, if given, receives F' (AO basis).
void ivo_virtuals(const Mat& F, const Mat& S, const TwoElectron& eri, int nocc, Mat& C, Vec& eps,
                  Mat* Fprime = nullptr);

// Below this gap (hartree) a second SCF solution is within reach.  Exact
// exchange widens the gap, so the limit grows with it.
double small_gap_limit(const std::string& method);

// Started from the atomic densities, an SCF that ends with a small gap is
// started again with the occupied and the empty orbital turned by 45 degrees,
// and the lower solution is kept.
// guess_mix (unrestricted singlet): the closed-shell solution first; then its
// HOMO and LUMO, turned by 45 degrees one way for alpha and the other for beta,
// start an unrestricted SCF, kept if it ends lower.
// guess: the converged result of a nearby geometry of the same molecule and
// basis, used instead of the atomic-density guess (ignored if it does not fit).
ScfResult run_scf(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult* guess = nullptr);

// Fills r's energy components for the converged densities D_a, D_b: E_xc split
// into exchange and correlation (DFT), and the exact exchange of the occupied
// orbitals at weight 1 over the full 1/r, fitted where the SCF was.
void energy_components(Basis& basis, const ScfOptions& opt, ScfResult& r);

// The integrals over erf(omega r)/r of a range-separated functional.  Throws when
// they and the plain ones together are too large.
std::shared_ptr<const EriStore> long_range_store(Basis& basis, const FunctionalSpec& fs);

}  // namespace qm
