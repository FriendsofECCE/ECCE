// SPDX-License-Identifier: LGPL-3.0-or-later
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

const StoExpansion* findSto(int n, int l) {
  for (const StoExpansion& s : kSto)
    if (s.n == n && s.l == l) return &s;
  return nullptr;
}

std::vector<double> referenceAlpha(const Element& e, int ref) {
  const int s = e.refsys[ref] - 1;
  // The partner (a sixth of benzene, half of H2) was itself charged in the
  // reference molecule: its share is scaled like any other atom's.
  const double z = chargeScale(kHardness[s], s + 1.0, 0.0, e.refh[ref]).first;
  std::vector<double> a(23);
  for (int w = 0; w < 23; ++w)
    a[w] = std::max(0.0, e.ascale[ref] *
                             (e.alpha[ref][w] - e.hcount[ref] * kSecScale[s] * kSecAlpha[s][w] * z));
  return a;
}
}  // namespace eccextb
