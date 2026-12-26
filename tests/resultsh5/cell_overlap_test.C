// cellOverlap against a plain sum over many images: an oblique cell, atoms in
// different cells, and one, two or three periodic directions.
#include <cstdio>
#include "tdat/ResultsH5.H"
#include "tdat/EspField.H"
using namespace resultsh5;

int main() {
  Model m;
  m.atomicNumber = {1, 8};
  m.coord = {0.3, -0.2, 0.1, 17.0, -9.0, 12.5};     // the second atom several cells away
  Shell h, o, d;
  h.atom = 0; h.l = 0; h.exponent = {0.15}; h.coef = {1.0};
  o.atom = 1; o.l = 1; o.exponent = {0.9, 0.12}; o.coef = {0.4, 0.7};
  d.atom = 1; d.l = 2; d.exponent = {0.3}; d.coef = {1.0};
  m.basis.type = "GTO";
  m.basis.shells = {h, o, d};
  vector<EspBasisFunction> aos;
  string err;
  if (!buildAos(m, 0, aos, err)) { printf("FAIL %s\n", err.c_str()); return 1; }
  const double L[9] = {5.0, 0, 0, 1.7, 4.6, 0, -0.8, 1.1, 6.2};
  std::copy(L, L + 9, m.lattice);
  double worst = 0, wrap = 0;
  for (int bits = 0; bits < 8; bits++) {
    m.hasCell = true;
    for (int k = 0; k < 3; k++) m.pbc[k] = bits >> k & 1;
    int r[3];
    for (int k = 0; k < 3; k++) r[k] = m.pbc[k] ? 11 : 0;
    for (size_t a = 0; a < aos.size(); a++) for (size_t b = 0; b < aos.size(); b++) {
      double s = 0;
      for (int i = -r[0]; i <= r[0]; i++) for (int j = -r[1]; j <= r[1]; j++) for (int k = -r[2]; k <= r[2]; k++) {
        EspBasisFunction f = aos[b];
        for (int q = 0; q < 3; q++) f.center[q] += i*L[q] + j*L[3+q] + k*L[6+q];
        s += EspField::overlapOf(aos[a], f);
      }
      worst = std::max(worst, std::fabs(s - cellOverlap(m, aos[a], aos[b])));
      if (bits == 7 && a == b) wrap = std::max(wrap, std::fabs(s - 1));
    }
  }
  const bool ok = worst < 1e-10 && wrap > 0.01;
  printf("%s: worst difference %.1e, a function meets its own images with %.2f\n", ok ? "OK" : "FAIL", worst, wrap);
  return ok ? 0 : 1;
}
