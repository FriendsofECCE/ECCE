#include "system.hpp"

#include <random>

#include "units.hpp"

namespace md {

void System::add_atom(int t, const Vec3& pos, const Vec3& vel) {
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
  return dof() > 0 ? 2.0 * kinetic() / (dof() * kBoltzmann) : 0.0;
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
    const double s = std::sqrt(kBoltzmann * temperature / mass[i]);
    for (int k = 0; k < 3; ++k) {
      const double r = std::sqrt(-2.0 * std::log(uniform()));
      v[i][k] = s * r * std::cos(2.0 * kPi * uniform());
    }
  }
  remove_momentum();
  const double now = this->temperature();
  if (now > 0) {
    const double f = std::sqrt(temperature / now);
    for (auto& vi : v) vi = f * vi;
  }
}

}  // namespace md
