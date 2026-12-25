// SPDX-License-Identifier: LGPL-3.0-or-later
// Numbers of the GFN2-xTB method for one element. Lengths in bohr, element
// parameters in the units of the parameter file (levels in eV, some scaled by
// 10 or 100: gfn2.cpp converts them where they are used).
#pragma once
#include <vector>

namespace eccextb {

struct Element {
  int z;
  int nshell;
  int n[3];
  double level[3], zeta[3];
  double kcn[3], poly[3], kappa[3];
  double gam, gam3, dpol, qpol, repa, repb;
  double en;         // Pauling
  double rMantina;   // Mantina et al., CRC Handbook: the radius of Eq. 19
  double rCov;       // 4/3 of Pyykkoe and Atsumi's radius, as in D3
  double hardness;   // Ghosh and Islam
  double r4r2;       // sqrt(0.5 sqrt(Z) <r4>/<r2>), as in D3
  double rAes;       // Eq. 29
  int nref;          // D4 reference systems
  double refq[7], refh[7], refCovCn[7], refCn[7], hcount[7], ascale[7];
  int refsys[7];
  double alpha[7][23];
};

struct StoExpansion {
  int n, l, ngauss;
  double alpha[4], coeff[4];
};

// nullptr when the element has no numbers here.
const Element* findElement(int z);
const StoExpansion* findSto(int n, int l);
// Polarisability of reference `ref` of an element at the 23 frequencies, the
// share of the hydrogens (or other partners) taken off.
std::vector<double> referenceAlpha(const Element& e, int ref);

}  // namespace eccextb
