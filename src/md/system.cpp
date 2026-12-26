#include "system.hpp"

#include <algorithm>
#include <random>

#include "constraints.hpp"
#include "units.hpp"

namespace md {

void MoleculeKind::finish(const std::vector<AtomType>& types) {
  const int n = static_cast<int>(type.size());
  std::vector<std::vector<int>> next(n);
  auto link = [&](int a, int b) { next[a].push_back(b); next[b].push_back(a); };
  for (auto& b : bonds) link(b.a, b.b);
  for (auto& b : fene) link(b.a, b.b);
  for (auto& c : constraints) link(c.a, c.b);
  parent.assign(n, -1);
  order.assign(1, 0);
  std::vector<bool> seen(n, false);
  seen[0] = true;
  for (size_t p = 0; p < order.size(); ++p)
    for (int j : next[order[p]]) if (!seen[j]) { seen[j] = true; parent[j] = order[p]; order.push_back(j); }
  for (int i = 0; i < n; ++i)
    if (!seen[i]) throw Error("molecule " + name + ": atom " + std::to_string(i + 1) + " is not bonded to the others");
  excluded.assign(n, {});
  for (int i = 0; i < n; ++i) {
    std::vector<int> far(n, -1), queue(1, i);
    far[i] = 0;
    for (size_t p = 0; p < queue.size(); ++p)
      for (int j : next[queue[p]]) if (far[j] < 0) { far[j] = far[queue[p]] + 1; queue.push_back(j); }
    for (int j = 0; j < n; ++j) if (j != i && far[j] <= exclude) excluded[i].push_back(j);
  }
  const size_t m = constraints.size();
  for (int u = 0; u < 2; ++u) {
    coupling[u].assign(m * m, 0.0);
    for (size_t c = 0; c < m; ++c)
      for (size_t e = 0; e < m; ++e) {
        const Constraint &C = constraints[c], &E = constraints[e];
        const double wa = u ? 1 : 1 / types[type[C.a]].mass, wb = u ? 1 : 1 / types[type[C.b]].mass;
        coupling[u][c * m + e] = wa * ((C.a == E.a) - (C.a == E.b)) - wb * ((C.b == E.a) - (C.b == E.b));
      }
  }
}

void System::add_molecule(int kind, const std::vector<Vec3>& pos, const std::vector<Vec3>& vel) {
  const MoleculeKind& k = kinds[kind];
  std::vector<Vec3> p = pos;
  if (periodic)
    for (int i : k.order) {
      if (k.parent[i] < 0) continue;
      const Vec3 d = p[i] - p[k.parent[i]];
      for (int a = 0; a < 3; ++a) p[i][a] -= std::round(d[a] / box[a]) * box[a];
    }
  const int first = static_cast<int>(size());
  for (size_t i = 0; i < p.size(); ++i) add_atom(k.type[i], p[i], vel[i]);
  molecules.resize(molecules.size() - p.size());
  molecules.push_back({first, static_cast<int>(p.size()), kind});
  constraints += k.constraints.size();
}

void System::clear_atoms() {
  type.clear(); mass.clear(); charge.clear(); x.clear(); v.clear(); image.clear(); molecules.clear();
  constraints = 0;
}

double System::mass_of(const Molecule& m) const {
  double t = 0;
  for (int i = m.first; i < m.first + m.count; ++i) t += mass[i];
  return t;
}

Vec3 System::centre(const Molecule& m) const {
  Vec3 c;
  for (int i = m.first + 1; i < m.first + m.count; ++i) c += mass[i] * inside(i, m.first);
  return (1 / mass_of(m)) * c;
}

Vec3 System::centre_velocity(const Molecule& m) const {
  if (m.count == 1) return v[m.first];
  Vec3 p;
  for (int i = m.first; i < m.first + m.count; ++i) p += mass[i] * v[i];
  return (1 / mass_of(m)) * p;
}

Vec3 System::centre_kinetic_diagonal() const {
  Vec3 k;
  for (auto& m : molecules) {
    const Vec3 u = centre_velocity(m);
    const double w = mass_of(m);
    for (int a = 0; a < 3; ++a) k[a] += w * u[a] * u[a];
  }
  return k;
}

void System::add_atom(int t, const Vec3& pos, const Vec3& vel) {
  molecules.push_back({static_cast<int>(size()), 1, -1});
  type.push_back(t);
  mass.push_back(types[t].mass);
  charge.push_back(types[t].charge);
  x.push_back(pos);
  v.push_back(vel);
  image.push_back(Image());
}

Vec3 System::unwrapped(size_t i) const {
  Vec3 r = x[i];
  if (periodic) for (int k = 0; k < 3; ++k) r[k] += static_cast<double>(image[i].k[k]) * box[k];
  return r;
}

void System::wrap() {
  if (!periodic) return;
  for (size_t i = 0; i < size(); ++i)
    for (int k = 0; k < 3; ++k) {
      const double n = std::floor(x[i][k] / box[k]);
      if (n == 0) continue;
      x[i][k] -= n * box[k];
      image[i].k[k] += static_cast<int64_t>(n);
      // -1e-20 + L rounds to L itself.
      if (x[i][k] >= box[k]) { x[i][k] = 0; ++image[i].k[k]; }
    }
}

Vec3 System::kinetic_diagonal() const {
  Vec3 k;
  for (size_t i = 0; i < size(); ++i)
    for (int a = 0; a < 3; ++a) k[a] += mass[i] * v[i][a] * v[i][a];
  return k;
}

double System::kinetic() const {
  const Vec3 k = kinetic_diagonal();
  return 0.5 * (k.x + k.y + k.z);
}

double System::temperature() const {
  return dof() > 0 ? 2.0 * kinetic() / (dof() * kb) : 0.0;
}

Vec3 System::momentum() const {
  Vec3 p;
  for (size_t i = 0; i < size(); ++i) p += mass[i] * v[i];
  return p;
}

void System::remove_momentum() {
  if (size() < 2) return;       // a single atom would be stopped
  double m = 0;
  for (double mi : mass) m += mi;
  const Vec3 vc = (1.0 / m) * momentum();
  for (auto& vi : v) vi -= vc;
  removed_dof = 3;
}

void System::draw_velocities(double temperature, uint64_t seed) {
  // std::normal_distribution differs between standard libraries, hence
  // Box-Muller on the (portable) generator itself.
  std::mt19937_64 rng(seed);
  auto uniform = [&] { return (static_cast<double>(rng() >> 11) + 0.5) * 0x1.0p-53; };
  for (size_t i = 0; i < size(); ++i) {
    const double s = std::sqrt(kb * temperature / mass[i]);
    for (int k = 0; k < 3; ++k) {
      const double r = std::sqrt(-2.0 * std::log(uniform()));
      v[i][k] = s * r * std::cos(2.0 * kPi * uniform());
    }
  }
  // Projected in the metric of the masses, a Maxwell distribution stays one.
  constrain_velocities(*this);
  remove_momentum();
  const double now = this->temperature();
  if (now > 0) {
    const double f = std::sqrt(temperature / now);
    for (auto& vi : v) vi = f * vi;
  }
}

}  // namespace md
