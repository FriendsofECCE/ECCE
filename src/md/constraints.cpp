#include "constraints.hpp"

#include <algorithm>

namespace md {
namespace {

// Gaussian elimination with pivoting; the matrix of one molecule is small.
bool solve(std::vector<double>& a, std::vector<double>& b) {
  const size_t n = b.size();
  for (size_t c = 0; c < n; ++c) {
    size_t p = c;
    for (size_t r = c + 1; r < n; ++r) if (std::fabs(a[r * n + c]) > std::fabs(a[p * n + c])) p = r;
    if (!(std::fabs(a[p * n + c]) > 1e-12 * std::fabs(a[c * n + c]) && a[p * n + c] != 0)) return false;
    if (p != c) {
      for (size_t k = c; k < n; ++k) std::swap(a[c * n + k], a[p * n + k]);
      std::swap(b[c], b[p]);
    }
    for (size_t r = c + 1; r < n; ++r) {
      const double f = a[r * n + c] / a[c * n + c];
      for (size_t k = c + 1; k < n; ++k) a[r * n + k] -= f * a[c * n + k];
      b[r] -= f * b[c];
    }
  }
  for (size_t c = n; c-- > 0;) {
    for (size_t k = c + 1; k < n; ++k) b[c] -= a[c * n + k] * b[k];
    b[c] /= a[c * n + c];
  }
  return true;
}

struct Work {
  std::vector<double> a, b;
  std::vector<Vec3> r0, r, d;
};

// one(molecule, kind, work) for every molecule with constraints, false if it
// has no solution.  Molecules are independent: any number of threads gives
// the same bits.
template <class F>
void each(const System& s, const char* what, F one) {
  if (s.constraints == 0) return;
  const long n = static_cast<long>(s.molecules.size());
  long bad = n;
#pragma omp parallel
  {
    Work w;
#pragma omp for schedule(static) reduction(min : bad)
    for (long m = 0; m < n; ++m) {
      const Molecule& mol = s.molecules[m];
      if (mol.kind < 0 || s.kinds[mol.kind].constraints.empty()) continue;
      if (!one(mol, s.kinds[mol.kind], w)) bad = std::min(bad, m);
    }
  }
  if (bad < n)
    throw Error(std::string(what) + " of molecule " + std::to_string(bad + 1) + " (" + s.kinds[s.molecules[bad].kind].name +
                ") cannot be kept rigid: the time step is too long, atoms overlap at the start (minimise first), or the "
                "rigid bonds and angles are more than it has degrees of freedom");
}

double weight(const System& s, int i, Weights w) { return w == Weights::Unit ? 1.0 : 1.0 / s.mass[i]; }

// Multipliers l with sum_e coupling_ce (r_c . r_e) l_e = b_c, in w.b.
bool multipliers(const MoleculeKind& k, Weights u, Work& w) {
  const size_t m = k.constraints.size();
  const std::vector<double>& c = k.coupling[u == Weights::Unit];
  w.a.resize(m * m);
  for (size_t i = 0; i < m; ++i)
    for (size_t j = 0; j < m; ++j) w.a[i * m + j] = c[i * m + j] * dot(w.r[i], w.r[j]);
  return solve(w.a, w.b);
}

void vectors(const System& s, const Molecule& mol, const MoleculeKind& k, Work& w) {
  const size_t m = k.constraints.size();
  w.r.resize(m);
  w.b.resize(m);
  for (size_t c = 0; c < m; ++c) w.r[c] = s.inside(mol.first + k.constraints[c].a, mol.first + k.constraints[c].b);
}

void remove_along(const System& s, std::vector<Vec3>& v, Weights u, const char* what) {
  each(s, what, [&](const Molecule& mol, const MoleculeKind& k, Work& w) {
    vectors(s, mol, k, w);
    const size_t m = k.constraints.size();
    for (size_t c = 0; c < m; ++c)
      w.b[c] = -dot(w.r[c], v[mol.first + k.constraints[c].a] - v[mol.first + k.constraints[c].b]);
    if (!multipliers(k, u, w)) return false;
    for (size_t c = 0; c < m; ++c) {
      const int a = mol.first + k.constraints[c].a, b = mol.first + k.constraints[c].b;
      v[a] += (w.b[c] * weight(s, a, u)) * w.r[c];
      v[b] -= (w.b[c] * weight(s, b, u)) * w.r[c];
    }
    return true;
  });
}

}  // namespace

void constrain_positions(System& s, const std::vector<Vec3>& x0, Weights u, std::vector<Vec3>* v, double h) {
  each(s, "the geometry", [&](const Molecule& mol, const MoleculeKind& k, Work& w) {
    const size_t m = k.constraints.size();
    const std::vector<double>& cp = k.coupling[u == Weights::Unit];
    vectors(s, mol, k, w);
    w.r0.resize(m);
    for (size_t c = 0; c < m; ++c)
      w.r0[c] = s.separation(x0, mol.first + k.constraints[c].a, mol.first + k.constraints[c].b);
    w.d.assign(mol.count, Vec3());
    w.a.resize(m * m);
    for (int round = 0;; ++round) {
      double worst = 0;
      for (size_t c = 0; c < m; ++c) {
        const Constraint& C = k.constraints[c];
        const Vec3 r = w.r[c] + (w.d[C.a] - w.d[C.b]);
        const double off = dot(r, r) - C.d * C.d;
        worst = std::max(worst, std::fabs(off) / (C.d * C.d));
        if (!(std::fabs(off) < 1e6)) return false;
        w.b[c] = -off;
        for (size_t e = 0; e < m; ++e) w.a[c * m + e] = 2 * cp[c * m + e] * dot(r, w.r0[e]);
      }
      if (worst < 1e-13) break;
      if (round == 30 || !solve(w.a, w.b)) return false;
      for (size_t c = 0; c < m; ++c) {
        const Constraint& C = k.constraints[c];
        w.d[C.a] += (w.b[c] * weight(s, mol.first + C.a, u)) * w.r0[c];
        w.d[C.b] -= (w.b[c] * weight(s, mol.first + C.b, u)) * w.r0[c];
      }
    }
    for (int i = 0; i < mol.count; ++i) {
      s.x[mol.first + i] += w.d[i];
      if (v) (*v)[mol.first + i] += (1 / h) * w.d[i];
    }
    return true;
  });
}

void constrain_velocities(System& s) { remove_along(s, s.v, Weights::Masses, "the velocities"); }

void project(const System& s, std::vector<Vec3>& f) { remove_along(s, f, Weights::Unit, "the forces"); }

Vec3 constraint_virial(const System& s, const std::vector<Vec3>& f) {
  std::vector<Vec3> part(s.constraints ? s.molecules.size() : 0);
  each(s, "the forces", [&](const Molecule& mol, const MoleculeKind& k, Work& w) {
    vectors(s, mol, k, w);
    const size_t m = k.constraints.size();
    // The second derivative of every length is zero.
    for (size_t c = 0; c < m; ++c) {
      const int a = mol.first + k.constraints[c].a, b = mol.first + k.constraints[c].b;
      const Vec3 dv = s.v[a] - s.v[b];
      w.b[c] = -dot(w.r[c], (1 / s.mass[a]) * f[a] - (1 / s.mass[b]) * f[b]) - dot(dv, dv);
    }
    if (!multipliers(k, Weights::Masses, w)) return false;
    Vec3& p = part[&mol - s.molecules.data()];
    for (size_t c = 0; c < m; ++c)
      for (int q = 0; q < 3; ++q) p[q] += w.b[c] * w.r[c][q] * w.r[c][q];
    return true;
  });
  Vec3 sum;
  for (auto& p : part) sum += p;
  return sum;
}

}  // namespace md
