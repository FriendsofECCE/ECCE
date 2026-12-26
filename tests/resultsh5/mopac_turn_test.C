// The same molecule run by MOPAC in two orientations: the first result turned
// onto the second must give the second's density matrix, gradient and dipole.
#include <cstdio>
#include "tdat/ResultsH5.H"
using namespace resultsh5;

static vector<double> density(const Model& m) {
  const size_t n = m.basis.nao();
  vector<double> P(n*n, 0.0);
  for (const Mos& o : m.mos) for (size_t i = 0; i < o.nmo; i++)
    for (size_t a = 0; a < n; a++) for (size_t b = 0; b < n; b++)
      P[a*n+b] += o.occupation[i]*o.coef[i*n+a]*o.coef[i*n+b];
  return P;
}
static double worst(const vector<double>& a, const vector<double>& b) {
  double w = a.size() == b.size() && !a.empty() ? 0 : 1e9;
  for (size_t i = 0; i < a.size() && i < b.size(); i++) w = std::max(w, std::fabs(a[i]-b[i]));
  return w;
}
int main(int argc, char** argv) {
  Model a, b;
  string err;
  if (argc < 3 || !readMopacAux(argv[1], a, err) || !readMopacAux(argv[2], b, err)) { printf("FAIL %s\n", err.c_str()); return 1; }
  const double before = worst(density(a), density(b));
  if (!reorient(a, b.coord, err)) { printf("FAIL %s\n", err.c_str()); return 1; }
  const double p = worst(density(a), density(b)), g = worst(a.gradient[0].g, b.gradient[0].g),
               d = worst(a.multipoles[0].dipole, b.multipoles[0].dipole);
  printf("density %.1e (before the turn %.1e), gradient %.1e, dipole %.1e\n", p, before, g, d);
  Model c = b;
  c.coord[0] += 0.1;
  const bool refused = !reorient(a, c.coord, err);
  const bool ok = before > 0.05 && p < 1e-5 && g < 1e-5 && d < 1e-5 && refused;
  printf(ok ? "OK\n" : "FAIL\n");
  return ok ? 0 : 1;
}
