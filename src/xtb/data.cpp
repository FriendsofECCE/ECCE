// SPDX-License-Identifier: ECL-2.0
#include "data.hpp"
#include "d4.hpp"

#include <algorithm>

namespace eccextb {
#include "data.inc"

const Element* findElement(int z) {
  for (const Element& e : kElements)
    if (e.z == z) return &e;
  return nullptr;
}

const StoExpansion* findSto(int n, int l, int ngauss) {
  for (const StoExpansion& s : kSto)
    if (s.n == n && s.l == l && s.ngauss == ngauss) return &s;
  return nullptr;
}

std::vector<double> referenceAlpha(const Element& e, int ref) {
  const int s = e.refsys[ref];
  // The partner (a sixth of benzene, half of H2) was itself charged in the
  // reference molecule: its share is scaled like any other atom's.
  const double z = chargeScale(findElement(s)->hardness, findElement(s)->zeff, 0.0, e.refh[ref]).first;
  std::vector<double> a(23);
  for (int w = 0; w < 23; ++w)
    a[w] = std::max(0.0, e.ascale[ref] *
                             (e.alpha[ref][w] - e.hcount[ref] * kSecScale[s] * kSecAlpha[s][w] * z));
  return a;
}
}  // namespace eccextb
