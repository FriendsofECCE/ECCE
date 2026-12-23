// Excited states by single excitations, for LDA, GGA and global hybrids: CIS for
// HF and TDA (the Tamm-Dancoff approximation of TD-DFT), or the full equations
// with the de-excitations (TD-HF, TD-DFT).
#pragma once
#include <cmath>
#include <string>
#include <vector>

#include "basis.hpp"
#include "molecule.hpp"
#include "scf.hpp"

namespace qm {

enum class ExcitedSpin { Singlet, Triplet, Both };

struct ExcitedPair {
  int from = 0, to = 0;    // orbitals, counted from 0
  double coefficient = 0;  // of the normalised state; its square is the weight
  int spin = 0;            // 0: alpha, or both of a closed shell; 1: beta
};

struct ExcitedState {
  bool triplet = false;
  double energy = 0;             // above the ground state, hartree
  double dipole[3] = {0, 0, 0};  // transition dipole, a.u.; 0 for a triplet
  double strength = 0;           // oscillator strength, length gauge
  double s2 = NAN;               // <S^2>, of an open shell by CIS or TDA only
  std::vector<ExcitedPair> pairs;  // the leading ones, largest first
  // Empty orbitals x occupied, one matrix per spin, or the first alone for a
  // closed shell; the squares add up to 1 together.  Y: the de-excitations of the
  // full equations (else empty); the squares of X less those of Y add up to 1.
  Mat X[2], Y[2];
};

struct ExcitedOutput {
  bool unrestricted = false;         // states of an open shell: neither singlets nor triplets
  std::string method;                // "CIS", "TDA", "TDHF" or "TDDFT"
  std::vector<ExcitedState> states;  // singlets, then triplets, by energy
  bool converged = true;
  int iterations = 0;                // of the slower of the two spins
  // The lowest singlet or triplet of the full equations has an imaginary
  // energy: the ground state is not a minimum, and there are no states.
  bool unstable = false, unstable_triplet = false;
};

// Empty when excited_states can treat this calculation, else the reason.
std::string excited_states_refusal(const ScfOptions& opt);

// The n lowest states of each spin asked for (fewer when the basis has fewer),
// at the geometry r was converged for, all electrons correlated.  full: with
// the B matrix, else CIS or TDA.  An unrestricted reference has one list of
// states, whatever spin says.
ExcitedOutput excited_states(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult& r, int n,
                             ExcitedSpin spin, bool full);

}  // namespace qm
