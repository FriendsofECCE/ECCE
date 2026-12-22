#include "integrate.hpp"

#include <algorithm>

#include "constraints.hpp"

namespace md {

void VelocityVerlet::kick(System& s, const std::vector<Vec3>& f, double h) {
  for (size_t i = 0; i < s.size(); ++i) s.v[i] += (h / s.mass[i]) * f[i];
}

void VelocityVerlet::drift(System& s, double h) {
  for (size_t i = 0; i < s.size(); ++i) s.x[i] += h * s.v[i];
}

void VelocityVerlet::step(System& s, ForceField& ff) {
  kick(s, ff.last().f, 0.5 * dt_);
  if (s.constraints == 0) {
    drift(s, dt_);
    kick(s, ff.compute(s).f, 0.5 * dt_);
    return;
  }
  const std::vector<Vec3> x0 = s.x;
  drift(s, dt_);
  constrain_positions(s, x0, Weights::Masses, &s.v, dt_);
  kick(s, ff.compute(s).f, 0.5 * dt_);
  constrain_velocities(s);
}

double largest_force(const std::vector<Vec3>& f) {
  double m = 0;
  for (auto& a : f) m = std::max(m, dot(a, a));
  return std::sqrt(m);
}

// Scales a set of moves so that none is longer than limit.
static void limit_moves(std::vector<Vec3>& d, double limit) {
  const double m = largest_force(d);
  if (m > limit) for (auto& a : d) a = (limit / m) * a;
}

// Forces without what rigid bonds hold.
static std::vector<Vec3> free_forces(const System& s, const ForceField& ff) {
  std::vector<Vec3> f = ff.last().f;
  project(s, f);
  return f;
}

static void move(System& s, const std::vector<Vec3>& d) {
  const std::vector<Vec3> x0 = s.x;
  for (size_t i = 0; i < d.size(); ++i) s.x[i] += d[i];
  constrain_positions(s, x0, Weights::Unit);
}

static MinimizeResult fire(System& s, ForceField& ff, const MinimizeOptions& o,
                           const std::function<void(int, double)>& report) {
  // Bitzek et al., Phys. Rev. Lett. 97, 170201 (2006), their parameters; every
  // atom has mass 1 u, since only the path depends on the masses.
  const double dt0 = 0.002, dtmax = 0.02, a0 = 0.1;
  double dt = dt0, a = a0;
  int downhill = 0;
  std::vector<Vec3> v(s.size()), d(s.size());
  MinimizeResult r;
  std::vector<Vec3> f = free_forces(s, ff);
  r.fmax = largest_force(f);
  report(0, r.fmax);
  while (!(r.converged = r.fmax <= o.fmax) && r.steps < o.max_steps) {
    project(s, v);                 // the rigid directions have turned
    double p = 0, vv = 0, fsq = 0;
    for (size_t i = 0; i < v.size(); ++i) { p += dot(f[i], v[i]); vv += dot(v[i], v[i]); fsq += dot(f[i], f[i]); }
    if (p > 0) {
      const double mix = a * std::sqrt(vv / fsq);
      for (size_t i = 0; i < v.size(); ++i) v[i] = (1 - a) * v[i] + mix * f[i];
      if (++downhill > 5) { dt = std::min(1.1 * dt, dtmax); a *= 0.99; }
    } else if (r.steps > 0) {
      std::fill(v.begin(), v.end(), Vec3());
      dt *= 0.5;
      a = a0;
      downhill = 0;
    }
    for (size_t i = 0; i < v.size(); ++i) { v[i] += dt * f[i]; d[i] = dt * v[i]; }
    limit_moves(d, o.max_move);
    move(s, d);
    ff.compute(s);
    f = free_forces(s, ff);
    r.fmax = largest_force(f);
    report(++r.steps, r.fmax);
  }
  return r;
}

static MinimizeResult descent(System& s, ForceField& ff, const MinimizeOptions& o,
                              const std::function<void(int, double)>& report) {
  double h = o.max_move;           // the longest move; grows and shrinks
  MinimizeResult r;
  std::vector<Vec3> f0 = free_forces(s, ff), d(s.size());
  r.fmax = largest_force(f0);
  report(0, r.fmax);
  while (!(r.converged = r.fmax <= o.fmax) && r.steps < o.max_steps && h > 1e-12) {
    const double e0 = ff.last().e.total();
    const auto x0 = s.x;
    const auto image0 = s.image;
    for (size_t i = 0; i < x0.size(); ++i) d[i] = (h / r.fmax) * f0[i];
    move(s, d);
    ++r.steps;
    if (ff.compute(s).e.total() < e0) {
      h = std::min(1.2 * h, o.max_move);
      f0 = free_forces(s, ff);
      r.fmax = largest_force(f0);
    } else {
      h *= 0.2;
      s.x = x0;
      s.image = image0;
      ff.compute(s);
    }
    report(r.steps, r.fmax);
  }
  return r;
}

MinimizeResult minimize(System& s, ForceField& ff, const MinimizeOptions& o,
                        const std::function<void(int, double)>& report) {
  ff.compute(s);
  return o.method == Minimizer::Fire ? fire(s, ff, o, report) : descent(s, ff, o, report);
}

}  // namespace md
