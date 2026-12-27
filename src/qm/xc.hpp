// Exchange-correlation functionals (libxc) integrated on a molecular grid.
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "basis.hpp"
#include "common.hpp"
#include "grid.hpp"

namespace qm {

struct FunctionalSpec {
  std::string name;           // lower case: hf, svwn, pbe, r2scan, tpss, b3lyp, pbe0, tpssh, cam-b3lyp, wb97x, lc-wpbe
  std::vector<int> libxc_ids; // empty for HF
  double exx = 1.0;           // fraction of exact exchange (1 for HF)
  // Range separation: exact exchange with exx/r + lr erf(omega r)/r, so exx is
  // the fraction at short range and exx + lr that at long range.
  double lr = 0.0;
  double omega = 0.0;         // 1/bohr
  bool range_separated() const { return lr != 0.0; }
  bool gga = false;
  bool mgga = false;          // also the kinetic-energy density tau; implies gga
  bool fine_kernel = false;   // second derivatives that 194 directions do not integrate
  bool is_hf() const { return libxc_ids.empty(); }
};

// Throws on unknown names.  b3lyp = libxc HYB_GGA_XC_B3LYP5 (VWN5 local
// correlation, as ORCA/GAMESS); svwn = Slater + VWN5; lc-wpbe = the form of
// Weintraub, Henderson and Scuseria (2009), omega 0.4.
FunctionalSpec functional_by_name(const std::string& name);

// One part of a functional as libxc composes it: weight times the energy of the
// functional with this libxc number.
struct XcPart {
  double weight = 1.0;
  int id = 0;
  std::string kind;  // exchange, correlation or exchange-correlation
  std::string name;  // libxc's own words
};

// The parts of a functional, every number from libxc; one part of weight 1 for
// a functional libxc evaluates whole (wB97X).  Empty for HF.
std::vector<XcPart> xc_composition(const FunctionalSpec& f);

// True where XcIntegrator::kernel works: every libxc part LDA or GGA with fxc
// available, so no meta-GGA.  HF too.  The exact exchange is the caller's.
bool xc_kernel_supported(const FunctionalSpec& f);

// The same without the range-separated ones, for the analytic Hessian.
bool xc_analytic_hessian_supported(const FunctionalSpec& f);

// Exchange and correlation parts of E_xc, each at the weight the functional
// gives it.  split is false when libxc evaluates the functional only whole
// (wB97X); x and c are then not meaningful.
struct XcEnergyParts {
  double x = 0, c = 0;
  bool split = true;
};

class XcIntegrator {
 public:
  XcIntegrator(const Basis& b, const FunctionalSpec& f, Grid grid);
  ~XcIntegrator();
  // Da, Db: spin densities.  closed_shell: Da == Db is assumed and only Va
  // is computed (Vb = Va).  Returns E_xc; also reports the integrated electron count.
  double compute(const Mat& Da, const Mat& Db, bool closed_shell, Mat& Va, Mat& Vb, double* nelec = nullptr);
  // Gradient of E_xc with respect to the nuclei (3 per atom, bohr) of the
  // energy compute() returns: basis functions, grid points and weights all
  // move with the atoms, so the net force is zero on any grid.  Same density
  // arguments as compute().
  void gradient(const Mat& Da, const Mat& Db, bool closed_shell, std::vector<double>& grad);
  // E_xc of the same densities split into its exchange and correlation parts
  // (energy only, no potential).
  XcEnergyParts energy_parts(const Mat& Da, const Mat& Db, bool closed_shell);
  // Pieces of the analytic Hessian of the same energy.  P: one density, the total, for a closed shell (unpolarised libxc),
  // or the alpha and beta densities (polarised).  H += d2Exc/dx dy at fixed P,
  // and Vx[s][3A+c] += dVxc_s/dx at fixed P, basis functions,
  // points and weights moving with their atoms (x runs over 3 per atom).
  void hessian_terms(const std::vector<Mat>& P, Mat& H, std::vector<std::vector<Mat>>& Vx);
  // Linear response of Vxc_s to the first-order densities W[s][k] C[s]^T +
  // C[s] W[s][k]^T, through the libxc kernel fxc, multiplied by C[s]: the
  // occupied columns are all the CPHF equations use.  C[s]: occupied orbitals;
  // one channel stands for both spins of a closed shell.
  std::vector<std::vector<Mat>> kernel(const std::vector<Mat>& C, const std::vector<std::vector<Mat>>& W);
  size_t npoints() const { return grid_.size(); }

 private:
  struct Impl;
  const Basis& basis_;
  FunctionalSpec spec_;
  Grid grid_;
  std::unique_ptr<Impl> impl_;
};

}  // namespace qm
