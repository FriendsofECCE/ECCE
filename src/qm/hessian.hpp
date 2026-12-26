// Analytic second derivatives of the RHF/UHF and RKS/UKS energy
// (coupled-perturbed HF/KS; LDA, GGA and global hybrids), and the dipole
// derivatives that go with them, with CPCM solvent and D3(BJ).  ROHF/ROKS,
// meta-GGAs, range-separated hybrids, a field and IVO virtuals use the
// finite-difference path in vibration.hpp.
#pragma once
#include <functional>

#include "basis.hpp"
#include "molecule.hpp"
#include "scf.hpp"
#include "vibration.hpp"

namespace qm {

// True when rhf_hessian applies: restricted closed shell or unrestricted, HF
// or a functional xc_analytic_hessian_supported accepts, no field or IVOs.
bool analytic_hessian_available(const ScfOptions& opt, const ScfResult& r);

// Hessian (hartree/bohr^2, 3N x 3N) and dipole derivatives (a.u., 3 x 3N) at
// the geometry r was converged for.  For DFT the grid moves with the atoms,
// as in the gradient, so this is the gradient's derivative.  Needs the two-electron integrals in
// core (throws qm::Error when they do not fit).  dalpha is left empty.
// on_progress(done, total, pass, assembling): the CPHF solves all total
// perturbations together, so done counts those already converged and pass is
// the CG iteration; assembling is true once the response terms are summed.
using HessianProgress = std::function<void(int done, int total, int pass, bool assembling)>;
Derivatives rhf_hessian(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult& r,
                        const HessianProgress& on_progress = nullptr);

}  // namespace qm
