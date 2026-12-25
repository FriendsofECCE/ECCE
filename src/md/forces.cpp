#include "forces.hpp"

#include <algorithm>
#ifdef _OPENMP
#include <omp.h>
#endif

#include "beads.hpp"
#include "bonded.hpp"
#include "constraints.hpp"
#include "ewald.hpp"
#include "units.hpp"

namespace md {

int max_threads() {
#ifdef _OPENMP
  return omp_get_max_threads();
#else
  return 1;
#endif
}

int this_thread() {
#ifdef _OPENMP
  return omp_get_thread_num();
#else
  return 0;
#endif
}

void ThreadForces::prepare(size_t natoms) {
  n_ = natoms;
  buf_.resize(max_threads());
}

Vec3* ThreadForces::mine() {
  auto& b = buf_[this_thread()];
  b.assign(n_, Vec3());
  return b.data();
}

void ThreadForces::sum_into(std::vector<Vec3>& f) {
  int team = 1;
#ifdef _OPENMP
  team = omp_get_num_threads();
#endif
  // The callers' last writes to their own buffers need not end in a barrier.
#pragma omp barrier
#pragma omp for schedule(static)
  for (long i = 0; i < static_cast<long>(n_); ++i)
    for (int t = 0; t < team; ++t) f[i] += buf_[t][i];
}

namespace {

// Lennard-Jones and the real-space part of the Ewald sum over the list.
class PairTerm : public ForceTerm {
 public:
  PairTerm(const System& s, const ForceOptions& o, bool ewald)
      : nt_(s.types.size()), rc_(o.cutoff), ewald_(ewald), p_(nt_ * nt_) {
    for (size_t a = 0; a < nt_; ++a)
      for (size_t b = 0; b < nt_; ++b) {
        const AtomType &A = s.types[a], &B = s.types[b];
        set(a, b, o.mixing == Mixing::Geometric ? std::sqrt(A.sigma * B.sigma) : 0.5 * (A.sigma + B.sigma),
            std::sqrt(A.epsilon * B.epsilon), o.lj);
      }
    for (auto& po : o.pairs) {
      set(po.a, po.b, po.sigma, po.epsilon, o.lj);
      set(po.b, po.a, po.sigma, po.epsilon, o.lj);
    }
    if (ewald_) table_ = ErfTable(ewald_alpha(o.cutoff, o.ewald_accuracy), o.cutoff);
    if (o.lj == LJCutoff::Tail && s.periodic) {
      std::vector<double> count(nt_, 0.0);
      for (int t : s.type) count[t] += 1;
      const double r3 = 1.0 / (rc_ * rc_ * rc_), r9 = r3 * r3 * r3;
      for (size_t a = 0; a < nt_; ++a)
        for (size_t b = 0; b < nt_; ++b) {
          const P& p = p_[a * nt_ + b];
          const double nn = 2 * kPi * count[a] * count[b];
          tail_e_ += nn * (p.c12 * r9 / 9 - p.c6 * r3 / 3);
          tail_w_ += nn * (4 * p.c12 * r9 / 3 - 2 * p.c6 * r3);
        }
    }
  }

  void add(const System& s, const NeighborList& list, ForceResult& out) override {
    if (ewald_) loop<true>(s, list, out);
    else loop<false>(s, list, out);
    if (tail_e_ != 0 || tail_w_ != 0) {
      const double v = s.volume(), w = tail_w_ / v / 3;
      out.e.lj += tail_e_ / v;
      out.virial += Vec3{w, w, w};
    }
  }

 private:
  struct P { double c6 = 0, c12 = 0, shift = 0; };
  struct Near { Vec3 d; double r2; int j; };

  void set(size_t a, size_t b, double sigma, double eps, LJCutoff lj) {
    P& p = p_[a * nt_ + b];
    const double s6 = std::pow(sigma, 6);
    p.c6 = 4 * eps * s6;
    p.c12 = p.c6 * s6;
    p.shift = 0;
    if (lj == LJCutoff::Shift && rc_ > 0) {
      const double r6 = std::pow(rc_, -6);
      p.shift = (p.c12 * r6 - p.c6) * r6;
    }
  }

  template <bool Charges>
  void loop(const System& s, const NeighborList& list, ForceResult& out) {
    const long n = static_cast<long>(s.size());
    const MinimumImage mi(s);
    const double rc2 = rc_ > 0 ? rc_ * rc_ : 1e300;
    ThreadSums sums;
    tf_.prepare(s.size());
#pragma omp parallel
    {
      double elj = 0, eq = 0, wx = 0, wy = 0, wz = 0;
      Vec3* f = tf_.mine();
      std::vector<Near> near;
#pragma omp for schedule(static)
      for (long i = 0; i < n; ++i) {
        const Vec3 xi = s.x[i];
        const P* row = &p_[s.type[i] * nt_];
        const double qi = Charges ? kCoulomb * s.charge[i] : 0.0;
        const std::vector<int>& l = list.of(i);
        if (near.size() < l.size() + 1) near.resize(l.size() + 1);
        // First the pairs inside the cutoff, without a branch that would be
        // mispredicted for every third pair.
        size_t m = 0;
        for (int j : l) {
          const Vec3 d = mi(xi, s.x[j]);
          const double r2 = dot(d, d);
          near[m] = {d, r2, j};
          m += !(r2 >= rc2);               // NaN goes on to the energy check
        }
        Vec3 fi;
        for (size_t k = 0; k < m; ++k) {
          const Vec3 d = near[k].d;
          const double r2 = near[k].r2;
          const int j = near[k].j;
          const P& p = row[s.type[j]];
          const double i2 = 1.0 / r2, i6 = i2 * i2 * i2;
          elj += (p.c12 * i6 - p.c6) * i6 - p.shift;
          double fr = (12 * p.c12 * i6 - 6 * p.c6) * i6 * i2;
          if (Charges) {
            const double qq = qi * s.charge[j];
            if (qq != 0) {
              double g, dg;
              table_.eval(r2, g, dg);
              const double ir = std::sqrt(i2);
              eq += qq * (ir - g);
              fr += qq * (ir * i2 + 2 * dg);
            }
          }
          const Vec3 fp = fr * d;
          wx += fp.x * d.x; wy += fp.y * d.y; wz += fp.z * d.z;
          fi += fp;
          f[j] -= fp;
        }
        f[i] += fi;
      }
      sums.put(elj, eq, wx, wy, wz);
      tf_.sum_into(out.f);
    }
    out.e.lj += sums.total(0);
    out.e.coulomb += sums.total(1);
    out.virial += Vec3{sums.total(2), sums.total(3), sums.total(4)};
  }

  size_t nt_;
  double rc_;
  bool ewald_;
  std::vector<P> p_;
  ErfTable table_;
  double tail_e_ = 0, tail_w_ = 0;   // times 1/V
  ThreadForces tf_;
};

}  // namespace

ForceField::ForceField(const System& s, const ForceOptions& opt) : opt_(opt), list_(opt.cutoff, opt.skin) {
  if (opt.cutoff < 0 || opt.skin < 0) throw Error("cutoff and skin must not be negative");
  check_box(s);
  const bool q = s.charged();
  if (opt.lj == LJCutoff::Wca) {
    if (q) throw Error("beads (lj_cutoff wca) cannot carry charges");
    if (opt.cutoff < bead_range(s, opt)) throw Error("the cutoff is shorter than the reach of the beads");
  } else {
    if (!opt.attractions.empty()) throw Error("an attraction needs lj_cutoff wca");
    for (auto& k : s.kinds) if (!k.fene.empty()) throw Error("fene bonds need lj_cutoff wca");
  }
  if (q && s.periodic && !(opt.ewald_accuracy > 1e-14 && opt.ewald_accuracy < 0.1))
    throw Error("ewald_accuracy must lie between 1e-14 and 0.1");
  if (opt.lj == LJCutoff::Wca) terms_.emplace_back(beads_ = new BeadTerm(s, opt_));
  else terms_.emplace_back(new PairTerm(s, opt_, q && s.periodic));
  if (q && s.periodic) terms_.emplace_back(new EwaldReciprocal(opt.cutoff, opt.ewald_accuracy));
  if (q && !s.periodic) terms_.emplace_back(new DirectCoulomb);
  if (!s.molecular()) return;
  if (q) terms_.emplace_back(new ExclusionTerm(s.periodic ? ewald_alpha(opt.cutoff, opt.ewald_accuracy) : 0.0));
  for (auto& m : s.molecules)
    if (m.kind >= 0 && !(s.kinds[m.kind].bonds.empty() && s.kinds[m.kind].angles.empty() && s.kinds[m.kind].springs.empty())) {
      terms_.emplace_back(new BondedTerm);
      break;
    }
}

void ForceField::soften(double height) {
  if (!beads_) throw Error("only beads can be made soft");
  beads_->soften(height);
}

void ForceField::check_box(const System& s) const {
  if (!s.periodic) return;
  const double l = std::min(s.box.x, std::min(s.box.y, s.box.z));
  if (opt_.cutoff <= 0) throw Error("a periodic box needs a cutoff");
  if (opt_.cutoff > 0.5 * l)
    throw Error("the cutoff (" + std::to_string(opt_.cutoff) + " nm) is longer than half the shortest box edge (" +
                std::to_string(0.5 * l) + " nm): use a larger box or a shorter cutoff");
  if (opt_.skin > 0.5 * l) throw Error("the skin is longer than half the shortest box edge");
}

const ForceResult& ForceField::compute(System& s) {
  check_box(s);                    // a barostat may have shrunk it
  list_.update(s);
  r_.e = Energies();
  r_.virial = Vec3();
  r_.f.assign(s.size(), Vec3());
  for (auto& t : terms_) t->add(s, list_, r_);
  if (!std::isfinite(r_.e.total()))
    throw Error("the energy is not finite: two atoms are at the same place, or the time step is too long");
  return r_;
}

Vec3 pressure_diagonal(const System& s, const ForceResult& r) {
  if (!s.periodic) return Vec3();
  if (!s.molecular()) return (s.bar / s.volume()) * (s.kinetic_diagonal() + r.virial);
  Vec3 w = s.centre_kinetic_diagonal() + r.virial;
  for (auto& m : s.molecules) {
    if (m.count == 1) continue;
    const Vec3 c = s.centre(m);
    for (int i = m.first; i < m.first + m.count; ++i) {
      const Vec3 d = s.inside(i, m.first) - c;
      for (int a = 0; a < 3; ++a) w[a] -= d[a] * r.f[i][a];
    }
  }
  return (s.bar / s.volume()) * w;
}

double atomic_pressure(const System& s, const ForceResult& r) {
  if (!s.periodic) return 0;
  const Vec3 w = s.kinetic_diagonal() + r.virial + constraint_virial(s, r.f);
  return s.bar / s.volume() * (w.x + w.y + w.z) / 3;
}

double pressure(const System& s, const ForceResult& r) {
  const Vec3 p = pressure_diagonal(s, r);
  return (p.x + p.y + p.z) / 3;
}

}  // namespace md
