#include "ensemble.hpp"

#include "units.hpp"

namespace md {

StepRandom::StepRandom(uint64_t seed, long step, uint32_t stream) {
  const uint64_t n = static_cast<uint64_t>(step);
  std::seed_seq q{static_cast<uint32_t>(seed), static_cast<uint32_t>(seed >> 32), static_cast<uint32_t>(n),
                  static_cast<uint32_t>(n >> 32), stream};
  rng_.seed(q);
}

double StepRandom::uniform() { return (static_cast<double>(rng_() >> 11) + 0.5) * 0x1.0p-53; }

double StepRandom::normal() {
  const double r = std::sqrt(-2.0 * std::log(uniform()));
  return r * std::cos(2.0 * kPi * uniform());
}

double StepRandom::sum_of_squares(int n) {
  if (n < 10) {
    double s = 0;
    for (int i = 0; i < n; ++i) { const double r = normal(); s += r * r; }
    return s;
  }
  // Twice a gamma variate of shape n/2: Marsaglia and Tsang, ACM Trans. Math.
  // Softw. 26, 363 (2000).
  const double d = 0.5 * n - 1.0 / 3.0, c = 1.0 / std::sqrt(9.0 * d);
  for (;;) {
    const double x = normal(), t = 1.0 + c * x;
    if (t <= 0) continue;
    const double v = t * t * t;
    if (std::log(uniform()) < 0.5 * x * x + d - d * v + d * std::log(v)) return 2.0 * d * v;
  }
}

EnsembleVerlet::EnsembleVerlet(double dt, const EnsembleOptions& o, uint64_t seed, long step, double exchanged)
    : VelocityVerlet(dt), o_(o), seed_(seed), step_(step), exchanged_(exchanged), kt_(kBoltzmann * o.temperature) {}

void EnsembleVerlet::step(System& s, ForceField& ff) {
  VelocityVerlet::step(s, ff);
  ++step_;
  thermostat(s);
  if (o_.kind == Ensemble::NPT && step_ % o_.barostat_every == 0) barostat(s, ff);
}

void EnsembleVerlet::thermostat(System& s) {
  const int nf = s.dof();
  const double k = s.kinetic();
  if (nf < 1 || k <= 0) return;
  // The exact solution over one step of the stochastic equation for the
  // kinetic energy, so that the canonical distribution is its fixed point
  // whatever the step.
  StepRandom rng(seed_, step_, 1);
  const double c = std::exp(-dt_ / o_.thermostat_tau), g = (1 - c) * kt_ / (2 * k);
  const double r = rng.normal(), rest = rng.sum_of_squares(nf - 1);
  const double root = std::sqrt(c) + r * std::sqrt(g);
  const double a2 = root * root + g * rest;
  const double a = std::copysign(std::sqrt(a2), root);
  for (auto& v : s.v) v = a * v;
  exchanged_ += (a2 - 1) * k;
}

void EnsembleVerlet::barostat(System& s, ForceField& ff) {
  // In lambda = sqrt(V) the noise does not depend on the volume and an Euler
  // step is enough.  The centres of the molecules scale with the box and their
  // velocities against it, shapes and rotation stay (a lone atom is its own centre);
  // that map keeps the phase-space volume, so the weight of lambda is
  // lambda exp(-(H + P V)/kT).
  const double h = dt_ * o_.barostat_every, p0 = o_.pressure / kBarPerPressure;
  const double mobility = o_.compressibility * kBarPerPressure / (4 * o_.barostat_tau) * h;
  auto force = [&](double l) { return 2 * l * (pressure(s, ff.last()) / kBarPerPressure - p0) + kt_ / l; };
  const double v0 = s.volume(), l0 = std::sqrt(v0), f0 = force(l0);
  const double e0 = ff.last().e.total() + s.kinetic();
  StepRandom rng(seed_, step_, 2);
  const double push = mobility * f0;
  const double dl = push + std::sqrt(2 * kt_ * mobility) * rng.normal(), l1 = l0 + dl;
  // Only the push of the pressure is judged: the noise is large in a small box.
  if (!(std::fabs(push) < 0.05 * l0 && std::fabs(dl) < 0.5 * l0))
    throw Error("step " + std::to_string(step_) + ": the barostat wants to change the volume by more than 10% at once ("
                "pressure " + std::to_string(pressure(s, ff.last())) +
                " bar): minimise or run nvt first, or use a longer barostat_tau");
  const Vec3 box0 = s.box;
  const auto x0 = s.x, u0 = s.v;
  const auto image0 = s.image;
  const double scale = std::cbrt(l1 * l1 / v0);
  if (s.molecular()) {
    for (auto& m : s.molecules) {
      const Vec3 c = s.centre(m), u = (1 / scale - 1) * s.centre_velocity(m);
      const Vec3 first = s.x[m.first];
      for (int i = m.first; i < m.first + m.count; ++i) {
        // The centre as seen from the image this atom is in.
        Vec3 r = first + c;
        for (int a = 0; a < 3; ++a)
          r[a] += static_cast<double>(s.image[m.first].k[a] - s.image[i].k[a]) * s.box[a];
        s.x[i] += (scale - 1) * r;
        s.v[i] += u;
      }
    }
  } else {
    for (auto& x : s.x) x = scale * x;
    for (auto& v : s.v) v = (1 / scale) * v;
  }
  s.box = scale * s.box;
  ff.compute(s);
  const double f1 = force(l1);
  // kT times the logarithm of forward over backward probability, plus the
  // change of the potential of lambda: zero for an infinitely short step.
  // Without the Metropolis test volumes fluctuate visibly too much already at
  // ten steps between barostat steps.
  const double left = ff.last().e.total() + s.kinetic() - e0 + p0 * (s.volume() - v0) - kt_ * std::log(l1 / l0) +
                      0.5 * dl * (f0 + f1) + 0.25 * mobility * (f1 * f1 - f0 * f0);
  ++tried_;
  if (left <= 0 || rng.uniform() < std::exp(-left / kt_)) {
    exchanged_ += ff.last().e.total() + s.kinetic() - e0;
    ++accepted_;
    refused_ = 0;
    return;
  }
  if (++refused_ >= 100)
    throw Error("step " + std::to_string(step_) + ": 100 barostat steps in a row were refused: the volume is far from "
                "equilibrium or the step too long; run nvt first, or use a longer barostat_tau or a smaller barostat_every");
  s.box = box0;
  s.x = x0;
  s.v = u0;
  s.image = image0;
  ff.compute(s);
}

}  // namespace md
