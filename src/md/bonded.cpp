#include "bonded.hpp"

#include <algorithm>

#include "units.hpp"

namespace md {

// Force f on i and -f on j, whose separation is d.
static void pull(ForceResult& out, int i, int j, const Vec3& d, const Vec3& f) {
  out.f[i] += f;
  out.f[j] -= f;
  out.virial += Vec3{f.x * d.x, f.y * d.y, f.z * d.z};
}

void BondedTerm::add(const System& s, const NeighborList&, ForceResult& out) {
  for (auto& m : s.molecules) {
    if (m.kind < 0) continue;
    const MoleculeKind& k = s.kinds[m.kind];
    for (auto* list : {&k.bonds, &k.springs}) for (auto& b : *list) {
      const int i = m.first + b.a, j = m.first + b.b;
      const Vec3 d = s.inside(i, j);
      const double r = std::sqrt(dot(d, d)), u = r - b.r0;
      out.e.bond += 0.5 * b.k * u * u;
      pull(out, i, j, d, (-b.k * u / r) * d);
    }
    for (auto& a : k.angles) {
      const int i = m.first + a.a, j = m.first + a.b, l = m.first + a.c;
      const Vec3 p = s.inside(i, j), q = s.inside(l, j);
      const double p2 = dot(p, p), q2 = dot(q, q), pq = std::sqrt(p2 * q2);
      const double c = std::min(1.0, std::max(-1.0, dot(p, q) / pq));
      const double u = std::acos(c) - a.theta0;
      out.e.angle += 0.5 * a.k * u * u;
      // dE/dcos.  At a straight angle the direction of the force is
      // undefined; it goes to zero there if theta0 is 180 degrees.
      const double g = a.k * u / std::max(std::sqrt(1 - c * c), 1e-8);
      pull(out, i, j, p, g * ((1 / pq) * q - (c / p2) * p));
      pull(out, l, j, q, g * ((1 / pq) * p - (c / q2) * q));
    }
  }
}

void ExclusionTerm::add(const System& s, const NeighborList&, ForceResult& out) {
  for (auto& m : s.molecules) {
    if (m.kind < 0) continue;
    const MoleculeKind& k = s.kinds[m.kind];
    for (int a = 0; a < m.count; ++a)
      for (int b : k.excluded[a]) {
        if (b < a) continue;
        const int i = m.first + a, j = m.first + b;
        const double qq = kCoulomb * s.charge[i] * s.charge[j];
        if (qq == 0) continue;
        const Vec3 d = s.inside(i, j);
        const double r2 = dot(d, d), r = std::sqrt(r2);
        double g = 1 / r, slope = -g / r2;           // slope: dg/dr / r
        if (alpha_ > 0) {
          g = std::erf(alpha_ * r) / r;
          slope = (2 * alpha_ / std::sqrt(kPi) * std::exp(-alpha_ * alpha_ * r2) - g) / r2;
        }
        out.e.coulomb -= qq * g;
        pull(out, i, j, d, (qq * slope) * d);
      }
  }
}

}  // namespace md
