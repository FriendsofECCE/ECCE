// Atoms, atom types and the periodic box.
#pragma once
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace md {

struct Error : std::runtime_error { using std::runtime_error::runtime_error; };

struct Vec3 {
  double x = 0, y = 0, z = 0;
  double& operator[](int k) { return k == 0 ? x : k == 1 ? y : z; }
  double operator[](int k) const { return k == 0 ? x : k == 1 ? y : z; }
  Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
  Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
};
inline Vec3 operator+(Vec3 a, const Vec3& b) { return a += b; }
inline Vec3 operator-(Vec3 a, const Vec3& b) { return a -= b; }
inline Vec3 operator*(double s, const Vec3& a) { return {s * a.x, s * a.y, s * a.z}; }
inline double dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

struct AtomType {
  std::string name;
  double mass = 0, charge = 0, sigma = 0, epsilon = 0;
};

struct System {
  std::vector<AtomType> types;
  // One entry per atom.
  std::vector<int> type;
  std::vector<double> mass, charge;
  std::vector<Vec3> x, v;
  // Box lengths crossed so far: x + image * box is the unwrapped position.
  // x itself is folded back only when the neighbour list is rebuilt.
  struct Image { int64_t k[3] = {0, 0, 0}; };
  std::vector<Image> image;

  bool periodic = false;
  Vec3 box;                        // edge lengths, used when periodic
  // Conserved momentum components, not counted in the temperature.
  int removed_dof = 0;

  size_t size() const { return x.size(); }
  double volume() const { return periodic ? box.x * box.y * box.z : 0.0; }
  int dof() const { return 3 * static_cast<int>(size()) - removed_dof; }
  bool charged() const { for (double q : charge) if (q != 0) return true; return false; }
  double total_charge() const { double q = 0; for (double c : charge) q += c; return q; }
  void add_atom(int t, const Vec3& pos, const Vec3& vel = Vec3());
  Vec3 unwrapped(size_t i) const;
  void wrap();                     // fold every atom into [0, box)

  double kinetic() const;          // kJ/mol
  Vec3 kinetic_diagonal() const;   // sum m v_a^2 per axis (twice the energy)
  double temperature() const;      // K
  Vec3 momentum() const;
  void remove_momentum();
  // Maxwell-Boltzmann velocities, momentum removed, scaled to exactly T.
  // The same seed gives the same velocities on every platform.
  void draw_velocities(double temperature, uint64_t seed);
};

}  // namespace md
