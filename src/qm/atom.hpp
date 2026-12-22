// Starting densities for a free atom, one per occupation of the valence shell.
//
// The energy of an atom with an open p or d shell does not change when the shell
// is turned, and which member of the shell is filled first is left to rounding.
// Both go away when every orbital is even or odd in x, y and z: no rotation
// keeps that, and the lowest determinants of p^n and d^n can be written so
// (docs/qm/README.md, "Free atoms").
#pragma once
#include <string>
#include <vector>
#include "basis.hpp"
#include "common.hpp"
#include "integrals.hpp"
#include "scf.hpp"

namespace qm {

// Per AO: bit 0, 1, 2 set when it changes sign with x, y, z.  All shells must
// sit on one centre.
std::vector<int> ao_parity(const Basis& basis);

// F without the elements between functions of different parity.
void keep_parity(const std::vector<int>& parity, Mat& F);

// Largest element of D between functions of different parity.
double parity_mixing(const std::vector<int>& parity, const Mat& D);

// Eigenvectors in the orthonormal basis X, one parity at a time, by energy.
void diagonalize_parity(const std::vector<int>& parity, const Mat& F, const Mat& X, Vec& eps, Mat& C);

// Puts first the lowest orbitals of each parity, as many as D1 holds of it, and
// then those D2 holds.  C comes from diagonalize_parity.
void lowest_by_parity(const std::vector<int>& parity, const Mat& S, const Mat& D1, const Mat& D2, Mat& C, Vec& eps);

// Orbitals of the spherically averaged atom.
struct AtomShells {
  std::vector<int> parity;
  Mat C;        // 1s 2s 3s 4s | 2p 3p | 3d (xy xz yz z2 x2-y2) | 4p, p as x y z
  std::vector<bool> have;  // the basis has this orbital
};

struct AtomStart {
  Mat D_a, D_b;
};

AtomShells atom_shells(const Basis& basis, const TwoElectron& eri, const Mat& H, const Mat& S, const Mat& X, int electrons);

// One start per distinct occupation of the valence shell; empty when there are
// more electrons of one spin than the shells up to 4p hold.
std::vector<AtomStart> atom_starts(const AtomShells& shells, Reference ref, int na, int nb);

// The solution with one of the highest occupied orbitals that are even in x, y
// and z turned by 45 degrees, either way, into one of the lowest empty ones.
// Only where 4s and 3d compete.
std::vector<AtomStart> mixed_valence(const std::vector<int>& parity, const ScfResult& r);

// "3d3 4s2", from the overlap with the shells of the averaged atom.
std::string atom_configuration(const AtomShells& shells, const Mat& S, const Mat& D);

}  // namespace qm
