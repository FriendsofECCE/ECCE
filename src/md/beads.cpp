#include "beads.hpp"

#include <algorithm>
#include <limits>

#include "units.hpp"

namespace md {

double BeadPair::contact() const { return std::pow(2.0, 1.0 / 6) * sigma; }

std::vector<BeadPair> bead_pairs(const System& s, const ForceOptions& o) {
  const size_t n = s.types.size();
  std::vector<BeadPair> p(n * n);
  for (size_t a = 0; a < n; ++a)
    for (size_t b = 0; b < n; ++b) {
      const AtomType &A = s.types[a], &B = s.types[b];
      p[a * n + b].sigma = o.mixing == Mixing::Geometric ? std::sqrt(A.sigma * B.sigma) : 0.5 * (A.sigma + B.sigma);
      p[a * n + b].epsilon = std::sqrt(A.epsilon * B.epsilon);
    }
  for (auto& q : o.pairs)
    for (size_t k : {q.a * n + q.b, q.b * n + q.a}) { p[k].sigma = q.sigma; p[k].epsilon = q.epsilon; }
  for (auto& q : o.attractions)
    for (size_t k : {q.a * n + q.b, q.b * n + q.a}) { p[k].attraction = q.epsilon; p[k].width = q.width; }
  return p;
}

double bead_range(const System& s, const ForceOptions& o) {
  double r = 0;
  for (auto& p : bead_pairs(s, o)) r = std::max(r, p.range());
  return r;
}

BeadTerm::BeadTerm(const System& s, const ForceOptions& o) : nt_(s.types.size()) {
  for (auto& q : bead_pairs(s, o)) {
    const double s6 = std::pow(q.sigma, 6), c = q.contact(), r = q.range();
    p_.push_back({4 * q.epsilon * s6, 4 * q.epsilon * s6 * s6, q.epsilon, c, c * c, r * r, q.attraction, q.width});
  }
  for (auto& m : s.molecules)
    if (m.kind >= 0)
      for (auto& b : s.kinds[m.kind].fene) bonds_.push_back({m.first + b.a, m.first + b.b, b.k, b.r0 * b.r0});
}

// Repulsion; fr is the force over the distance.
inline double BeadTerm::pair(const P& p, double r2, double& attraction, double& fr) {
  if (r2 < p.contact2) {
    const double i2 = 1.0 / r2, i6 = i2 * i2 * i2;
    fr = (12 * p.c12 * i6 - 6 * p.c6) * i6 * i2;
    attraction -= p.attraction;
    return (p.c12 * i6 - p.c6) * i6 + p.shift;
  }
  fr = 0;
  if (p.attraction <= 0 || r2 >= p.range2) return 0;
  // cos^2(u/2) = (1 + cos u)/2, u from 0 to pi; about the middle, where the
  // series are short enough to beat the library's sin and cos.
  const double r = std::sqrt(r2), g = kPi / p.width, x = g * (r - p.contact) - 0.5 * kPi, y = x * x;
  const double sn = x * (1 - y / 6 * (1 - y / 20 * (1 - y / 42 * (1 - y / 72 * (1 - y / 110 * (1 - y / 156 *
                        (1 - y / 210 * (1 - y / 272 * (1 - y / 342)))))))));
  const double cs = 1 - y / 2 * (1 - y / 12 * (1 - y / 30 * (1 - y / 56 * (1 - y / 90 * (1 - y / 132 *
                        (1 - y / 182 * (1 - y / 240 * (1 - y / 306 * (1 - y / 380)))))))));
  attraction -= 0.5 * p.attraction * (1 - sn);
  fr = -0.5 * p.attraction * g * cs / r;
  return 0;
}

void BeadTerm::add(const System& s, const NeighborList& list, ForceResult& out) {
  const long n = static_cast<long>(s.size()), nb = static_cast<long>(bonds_.size());
  const MinimumImage mi(s);
  ThreadSums sums, bond_sums;
  tf_.prepare(s.size());
#pragma omp parallel
  {
    double e = 0, ea = 0, eb = 0, wx = 0, wy = 0, wz = 0;
    Vec3* f = tf_.mine();
#pragma omp for schedule(static) nowait
    for (long i = 0; i < n; ++i) {
      const Vec3 xi = s.x[i];
      const P* row = &p_[s.type[i] * nt_];
      Vec3 fi;
      for (int j : list.of(i)) {
        const Vec3 d = mi(xi, s.x[j]);
        const double r2 = dot(d, d);
        const P& p = row[s.type[j]];
        if (r2 >= p.range2) continue;
        double fr;
        if (soft_ >= 0) {
          if (r2 >= p.contact2) continue;
          const double r = std::sqrt(std::max(r2, 1e-12)), g = kPi / p.contact;
          e += soft_ * (1 + std::cos(g * r));
          fr = soft_ * g * std::sin(g * r) / r;
        } else {
          e += pair(p, r2, ea, fr);
        }
        const Vec3 fp = fr * d;
        wx += fp.x * d.x; wy += fp.y * d.y; wz += fp.z * d.z;
        fi += fp;
        f[j] -= fp;
      }
      f[i] += fi;
    }
#pragma omp for schedule(static) nowait
    for (long k = 0; k < nb; ++k) {
      const Fene& b = bonds_[k];
      const Vec3 d = mi(s.x[b.i], s.x[b.j]);
      const double r2 = dot(d, d), left = 1 - r2 / b.r02;
      double fr;
      e += pair(p_[s.type[b.i] * nt_ + s.type[b.j]], r2, ea, fr);
      // Nothing may be thrown in here.
      eb += left > 0 ? -0.5 * b.k * b.r02 * std::log(left) : std::numeric_limits<double>::quiet_NaN();
      fr -= b.k / left;
      const Vec3 fp = fr * d;
      wx += fp.x * d.x; wy += fp.y * d.y; wz += fp.z * d.z;
      f[b.i] += fp;
      f[b.j] -= fp;
    }
    sums.put(e, ea, wx, wy, wz);
    bond_sums.put(eb, 0, 0, 0, 0);
    tf_.sum_into(out.f);
  }
  if (std::isnan(bond_sums.total(0)))
    throw Error("a bond between two beads is longer than it can be: the time step is too long, or beads overlap at the "
                "start (use push_steps, or minimise first)");
  out.e.lj += sums.total(0);
  out.e.attraction += sums.total(1);
  out.e.bond += bond_sums.total(0);
  out.virial += Vec3{sums.total(2), sums.total(3), sums.total(4)};
}

Langevin::Langevin(double dt, const EnsembleOptions& o, uint64_t seed, long step, double exchanged, double max_move)
    : dt_(dt), c_(std::exp(-dt / o.thermostat_tau)), kt_(o.kb * o.temperature), exchanged_(exchanged),
      max_move_(max_move), seed_(seed), step_(step) {}

// The finaliser of splitmix64 (Steele, Lea and Flood, 2014).
static uint64_t scramble(uint64_t z) {
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}

void Langevin::step(System& s, ForceField& ff) {
  const long n = static_cast<long>(s.size());
  const std::vector<Vec3>& f0 = ff.last().f;
  const uint64_t golden = 0x9e3779b97f4a7c15ull;
  const uint64_t key = scramble(scramble(seed_ + golden) + static_cast<uint64_t>(++step_) * golden);
  const double h = 0.5 * dt_, top = max_move_ / dt_, noise = std::sqrt((1 - c_ * c_) * kt_);
  // A normal number replaced by 0 (two thirds) or +-sqrt(3).
  const auto kick = [](uint64_t w) {
    const uint32_t u = static_cast<uint32_t>(w & 0x1fffff);
    return 1.7320508075688772 * ((u >= 1747627u) - (u < 349525u));
  };
  ThreadSums heat;
#pragma omp parallel
  {
    double q = 0;
#pragma omp for schedule(static)
    for (long i = 0; i < n; ++i) {
      const double m = s.mass[i], a = noise / std::sqrt(m);
      Vec3 v = s.v[i] + (h / m) * f0[i];
      if (max_move_ > 0) {
        const double u = std::sqrt(dot(v, v));
        if (u > top) v = (top / u) * v;
      }
      const uint64_t w = scramble(key + static_cast<uint64_t>(i + 1) * golden);
      const Vec3 u{c_ * v.x + a * kick(w), c_ * v.y + a * kick(w >> 21), c_ * v.z + a * kick(w >> 42)};
      q += 0.5 * m * (dot(u, u) - dot(v, v));
      s.x[i] += h * (v + u);
      s.v[i] = u;
    }
    heat.put(q, 0, 0, 0, 0);
  }
  exchanged_ += heat.total(0);
  const std::vector<Vec3>& f1 = ff.compute(s).f;
  for (long i = 0; i < n; ++i) s.v[i] += (h / s.mass[i]) * f1[i];
}

void push_apart(System& s, const ForceOptions& o, long steps, double temperature, uint64_t seed) {
  // As the melts ECCE sets up for LAMMPS: up to 60 epsilon, friction time 0.5.
  EnsembleOptions e;
  e.temperature = temperature;
  e.thermostat_tau = 0.5;
  e.kb = s.kb;
  ForceField ff(s, o);
  Langevin run(0.005, e, seed ^ 0x70757368u, 0, 0, 0.05);
  for (long n = 0; n < steps; ++n) {
    ff.soften(60.0 * static_cast<double>(n) / static_cast<double>(steps));
    if (n == 0) ff.compute(s);
    run.step(s, ff);
  }
}

void ChainSize::add(const System& s) {
  ++samples;
  for (auto& m : s.molecules) {
    if (m.kind < 0 || s.kinds[m.kind].fene.empty()) continue;
    for (auto& b : s.kinds[m.kind].fene) {
      const Vec3 d = s.inside(m.first + b.a, m.first + b.b);
      bond += std::sqrt(dot(d, d));
      ++bonds;
    }
    const Vec3 c = s.centre(m), e = s.inside(m.first + m.count - 1, m.first);
    double g = 0;
    for (int i = m.first; i < m.first + m.count; ++i) {
      const Vec3 d = s.inside(i, m.first) - c;
      g += s.mass[i] * dot(d, d);
    }
    gyration2 += g / s.mass_of(m);
    end2 += dot(e, e);
    ++chains;
  }
}

}  // namespace md
