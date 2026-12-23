// Excited states of a closed shell by single excitations: CIS for HF, TDA
// (the Tamm-Dancoff approximation of TD-DFT) for LDA, GGA and global hybrids.
#pragma once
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
};

struct ExcitedState {
  bool triplet = false;
  double energy = 0;             // above the ground state, hartree
  double dipole[3] = {0, 0, 0};  // transition dipole, a.u.; 0 for a triplet
  double strength = 0;           // oscillator strength, length gauge
  std::vector<ExcitedPair> pairs;  // the leading ones, largest first
  Mat X;                         // empty orbitals x occupied, normalised to 1
};

struct ExcitedOutput {
  std::string method;                // "CIS" or "TDA"
  std::vector<ExcitedState> states;  // singlets, then triplets, by energy
  bool converged = true;
  int iterations = 0;                // of the slower of the two spins
};

// Empty when excited_states can treat this calculation, else the reason.
std::string excited_states_refusal(const ScfOptions& opt);

// The n lowest states of each spin asked for (fewer when the basis has fewer),
// at the geometry r was converged for, all electrons correlated.
ExcitedOutput excited_states(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult& r, int n,
                             ExcitedSpin spin);

}  // namespace qm
