// D3(BJ) for atoms given by element and position, in a molecule or a crystal:
// what ECCE-QM (d3.hpp), ECCE-PW (src/pw/dispersion.hpp) and ECCE-ML
// (src/ml/dispersion.hpp) have in common.
#pragma once
#include <string>
#include <vector>

namespace d3 {

struct Params {
  double s6 = 1, s8 = 0, a1 = 0, a2 = 0;  // a2 in bohr
};

// The published D3(BJ) parameters of a functional or method, by its name in
// small letters; false when there are none.
bool bj_params(const std::string& method, Params& p);

int max_element();   // atomic numbers 1 to this have reference data

// The crystal: three lattice vectors (rows) and how far apart atoms may be to
// count, bohr.  The defaults are those of the DFT-D3 in Quantum ESPRESSO.
struct Lattice {
  double a[3][3];
  double pair_cutoff = 94.86832980505138;   // sqrt(9000)
  double cn_cutoff = 40.0;
  // Over this distance before each cutoff a pair fades out; 0: it stops at the
  // cutoff, a jump of the energy when atoms or the cell move.
  double switch_width = 0;
};

struct Derivatives {
  std::vector<double> gradient;                             // dE/dx, 3 per atom, hartree/bohr
  double strain[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};  // dE/d(strain), hartree
};

// Two-body dispersion energy, hartree, per cell with a lattice; x holds three
// coordinates (bohr) per atom.  Without a lattice there is no distance cutoff.
// cn, if given, receives the coordination numbers.
double bj_energy(const std::vector<int>& Z, const std::vector<double>& x, const Params& p, const Lattice* lattice = nullptr,
                 Derivatives* derivatives = nullptr, std::vector<double>* cn = nullptr);

}  // namespace d3
