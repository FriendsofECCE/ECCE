// What a plane-wave calculation takes from a pseudopotential: its parts in
// reciprocal space as functions of q = |G| or |k+G|, in Hartree atomic units.
//
// No cell volume is included.  With cell volume V and structure factor S(G):
//   local potential   V_loc(G) = S(G) local(|G|) / V
//   nonlocal          <k+G|V_nl|k+G'> = 1/V sum_ij beta_i(|k+G|) D_ij beta_j(|k+G'|)
//                                       sum_m Y_lm(k+G) Y_lm(k+G')*  (per atom, times phases)
//   density           rho(G) = S(G) rhoAtom(|G|) / V, likewise the core density
#pragma once
#include "upf.hpp"

namespace pw {

class FormFactors {
 public:
  // Local integrals stop at localCutoff (bohr): beyond about 9.5 bohr some
  // PseudoDojo files (Cu, Ni, Zn, Fe) leave -Z/r by up to 0.004 Hartree bohr,
  // an error of the generator that r^2 would amplify.  10 bohr is Quantum
  // ESPRESSO's choice too, so that total energies can be compared.
  explicit FormFactors(const Pseudopotential& p, double localCutoff = 10.0);

  // V_loc = [V_loc + Z erf(r)/r] - Z erf(r)/r: the first part is short-ranged
  // and integrated on the mesh, the second is known exactly.
  double localShort(double q) const;
  double localLong(double q) const;     // -4 pi Z exp(-q^2/4) / q^2; throws at q = 0
  double local(double q) const { return localShort(q) + localLong(q); }
  // Limit of local(q) + 4 pi Z / q^2 for q -> 0: the G = 0 term of a neutral
  // cell, whose divergence cancels against the Hartree and ion-ion terms.
  double localZero() const;

  double projector(std::size_t i, double q) const;  // 4 pi int r^2 beta_i j_l(qr) dr
  double orbital(std::size_t i, double q) const;    // the same for an atomic orbital
  double rhoAtom(double q) const;                   // q = 0: number of electrons
  double rhoCore(double q) const;                   // 0 without core correction
  // Derivatives with respect to q.
  double localSlope(double q) const;                // q > 0
  double rhoAtomSlope(double q) const;
  double rhoCoreSlope(double q) const;

 private:
  const Pseudopotential p_;
  std::size_t nLocal_;
  std::vector<double> shortRange_;   // 4 pi r (r V + Z erf(r))
  std::vector<double> coreRadial_;   // 4 pi r^2 rho_core
  double transform(const std::vector<double>& f, int l, double q, std::size_t n) const;
  double slope(const std::vector<double>& f, double q, std::size_t n) const;   // of transform with l = 0
  double transformR(const std::vector<double>& rf, int l, double q) const;
};

}  // namespace pw
