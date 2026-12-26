// SPDX-License-Identifier: ECL-2.0
// Numbers of the GFN2-xTB method for one element. Lengths in bohr, levels and
// their shift by the coordination number in eV, everything else in atomic units.
#pragma once
#include <vector>

namespace eccextb {

struct Element {
  int z;
  int nshell;
  int n[3], l[3], ngauss[3];
  double level[3], zeta[3];
  double kcn[3], poly[3], hard[3];  // hard: a shell's factor on gam
  double occupation[3];             // of the neutral atom
  double gam, gam3, dpol, qpol, repa, repb;
  double en;         // Pauling
  double rAes, nVal; // Eq. 29
  double rMantina;   // Mantina et al., CRC Handbook: the radius of Eq. 19
  double rCov;       // 4/3 of Pyykkoe and Atsumi's radius, as in D3
  double hardness;   // Ghosh and Islam
  double r4r2;       // sqrt(0.5 sqrt(Z) <r4>/<r2>), as in D3
  double zeff;       // charge without the core of the def2 potentials, for D4
  int nref;          // D4 reference systems
  double refq[7], refh[7], refCovCn[7], hcount[7], ascale[7];
  int gaussians[7];  // k of the sum in Eq. 35
  int refsys[7];
  double alpha[7][23];
};

struct StoExpansion {
  int n, l, ngauss;
  double alpha[6], coeff[6];
};

// nullptr when the element has no numbers here.
const Element* findElement(int z);
const StoExpansion* findSto(int n, int l, int ngauss);
// Polarisability of reference `ref` of an element at the 23 frequencies, the
// share of the hydrogens (or other partners) taken off.
std::vector<double> referenceAlpha(const Element& e, int ref);

}  // namespace eccextb
