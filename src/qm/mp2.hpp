// Second-order Moller-Plesset energy (MP2) after an RHF or UHF SCF: energies
// only, with the four-centre integrals or density-fitted (RI-MP2).
#pragma once
#include <string>
#include "basis.hpp"
#include "molecule.hpp"
#include "scf.hpp"

namespace qm {

enum class Mp2Fitting { Auto, Yes, No };

struct Mp2Options {
  bool on = false;
  bool frozen_core = true;
  // Auto: fitted when the library has a correlation-fitting set made for the
  // orbital basis, exact otherwise.
  Mp2Fitting fitting = Mp2Fitting::Auto;
};

struct Mp2Result {
  bool unrestricted = false;
  double e_scf = 0, e_ss = 0, e_os = 0, e_corr = 0, e_total = 0;
  int frozen = 0;                // orbitals per spin left out of the correlation
  int occ_a = 0, occ_b = 0;      // correlated occupied orbitals
  int virt_a = 0, virt_b = 0;
  std::string fitting_set;       // empty: exact four-centre integrals
  int fitting_functions = 0;
  std::string exact_why;         // Auto chose exact integrals: why
  double seconds = 0;
};

// The correlation-fitting (RI) set made for an orbital basis; empty if none.
std::string mp2_fitting_set_for(const std::string& orbital_basis);

// Orbitals of the noble-gas cores of the atoms, less those an effective core
// potential already replaces; ghost and dummy centres have none.
int frozen_core_orbitals(const Molecule& mol);

// Throws qm::Error for a restricted open-shell or unconverged reference.
Mp2Result run_mp2(Basis& b, const Molecule& mol, const ScfResult& r, const Mp2Options& o);

}  // namespace qm
