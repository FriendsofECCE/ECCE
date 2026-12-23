// Starting densities for a free atom, one per occupation of the valence shell.
//
// The energy of an atom with an open p or d shell does not change when the shell
// is turned, and which member of the shell is filled first is left to rounding.
// Both go away when every orbital is even or odd in x, y and z: no rotation
// keeps that, and the lowest determinants of p^n and d^n can be written so
// (docs/qm/README.md, "Free atoms").
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "basis.hpp"
#include "common.hpp"
#include "integrals.hpp"
#include "scf.hpp"

namespace qm {

// A basis in which every function carries a label (0 to 7) and the Fock matrix
// has no element between functions of different label.
struct AtomFrame {
  std::vector<int> label;
  Mat T;  // orthogonal, new functions in columns; empty: the AOs themselves
};

// The AOs, bit 0, 1, 2 of the label set when one changes sign with x, y, z.
// All shells must sit on one centre.
AtomFrame parity_frame(const Basis& basis);

// Threefold axis along (1,1,1) and inversion: the irreducible representations
// of D3d, the two members of an e pair with labels of their own.  Open 4s-3d
// shells can end lower here than with fixed parity (Co and Ti with PBE).
AtomFrame trigonal_frame(const Basis& basis);

// F without the elements between functions of different label.
void keep_labels(const AtomFrame& frame, Mat& F);

// Largest element of D between functions of different label.
double label_mixing(const AtomFrame& frame, const Mat& D);

// Eigenvectors in the orthonormal basis X, one label at a time, by energy.
void diagonalize_labels(const AtomFrame& frame, const Mat& F, const Mat& X, Vec& eps, Mat& C);

// Orbitals of the spherically averaged atom.
struct AtomShells {
  AtomFrame frame;         // parity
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

// 4s and 3d compete for the electrons of this spin.
inline bool open_4s3d(int electrons) { return electrons > 9 && electrons < 15; }

// The same for trigonal_frame, 4s-3d mixtures included; empty unless 4s and 3d
// compete.
std::vector<AtomStart> trigonal_starts(const AtomShells& shells, const Mat& S, Reference ref, int na, int nb);

// The solution with one of the highest occupied orbitals that are even in x, y
// and z turned by 45 degrees, either way, into one of the lowest empty ones.
// Only where 4s and 3d compete.
std::vector<AtomStart> mixed_valence(const AtomFrame& parity, const ScfResult& r);

// Energy of the densities, and their Fock matrices.
using AtomFock = std::function<double(const Mat& Da, const Mat& Db, Mat& Fa, Mat& Fb)>;

// Turns the orbitals downhill in energy, at most max_steps times or until the
// gradient is below conv_grad.  DIIS jumps between 4s and 3d when they are close,
// and rounding then decides where it ends; this cannot.
double descend(const AtomFrame& frame, const Mat& S, const Mat& X, Reference ref, int na, int nb, const AtomFock& fock,
               int max_steps, double conv_grad, AtomStart& at);

// "3d3 4s2", from the overlap with the shells of the averaged atom.
std::string atom_configuration(const AtomShells& shells, const Mat& S, const Mat& D);

}  // namespace qm
