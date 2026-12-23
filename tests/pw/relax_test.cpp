// The minimiser on functions with a known minimum.
#include <cmath>
#include <cstdio>

#include "relax.hpp"

using namespace pw;

static int failures = 0;
static void check(const char* what, bool ok) {
  std::printf("%-60s %s\n", what, ok ? "ok" : "FAIL");
  if (!ok) ++failures;
}

int main() {
  {
    // A curved valley: many rejected steps, a model that must not lose its convexity.
    TrustBfgs m(Eigen::Vector2d(-1.2, 1), Eigen::Vector2d(1, 1), 0.3, 0.6, 1e-14);
    int steps = 0;
    double best = 1e300, last = 0;
    bool falls = true;
    for (; steps < 200; ++steps) {
      const Eigen::Vector2d x = m.trial();
      const double u = x[1] - x[0] * x[0], v = 1 - x[0];
      last = 100 * u * u + v * v;
      const bool better = m.report(last, Eigen::Vector2d(-400 * x[0] * u - 2 * v, 200 * u));
      if (better) { falls = falls && last <= best + 1e-14; best = last; }
      if (best < 1e-16) break;
    }
    std::printf("Rosenbrock: %d steps, %.1e\n", steps, best);
    check("Rosenbrock's valley is followed to its end", best < 1e-16 && falls);
  }
  {
    TrustBfgs m(Eigen::Vector3d(0.1, 0, 0.2), Eigen::Vector3d(0.3, 0.3, 0.3), 0.3, 0.6, 1e-14);
    Eigen::Vector3d x;
    int steps = 0;
    for (; steps < 30; ++steps) {
      x = m.trial();
      const Eigen::Vector3d g(2 * (x[0] - 1), 0, 0.02 * x[2]);
      if (g.norm() < 1e-8) break;
      m.report((x[0] - 1) * (x[0] - 1) + 0.01 * x[2] * x[2], g);
    }
    std::printf("Quadratic: %d steps\n", steps);
    check("a stiff and a soft direction", steps < 30 && std::fabs(x[0] - 1) < 1e-7);
    check("a direction without force is never moved", x[1] == 0);
  }
  return failures ? 1 : 0;
}
