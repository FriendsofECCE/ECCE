// Atoms, atom types and the periodic box.
#pragma once
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>
#include "units.hpp"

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

struct Bond { int a = 0, b = 0; double r0 = 0, k = 0; };                 // k/2 (r - r0)^2
struct Angle { int a = 0, b = 0, c = 0; double theta0 = 0, k = 0; };      // k/2 (theta - theta0)^2, b in the middle
struct Fene { int a = 0, b = 0; double r0 = 0, k = 0; };                 // -k r0^2/2 ln(1 - (r/r0)^2)
struct Constraint { int a = 0, b = 0; double d = 0; };                   // |r_ab| = d

// A molecule described once; indices are within the molecule.
struct MoleculeKind {
  std::string name;
  std::vector<int> type;
  std::vector<Vec3> x;             // a geometry, to place copies of it
  std::vector<Bond> bonds;
  std::vector<Angle> angles;
  std::vector<Fene> fene;          // of beads; finish() counts them as bonds
  std::vector<Bond> springs;       // as bonds, but not counted as such by exclude
  bool walk = false;               // scatter lays it as a random walk
  std::vector<Constraint> constraints;
  int exclude = 2;                 // pairs up to so many bonds apart do not interact
  // Derived by finish():
  std::vector<std::vector<int>> excluded;   // per atom, sorted
  std::vector<int> parent;         // an earlier-placed atom it is bonded to, -1 for the first
  std::vector<int> order;          // atoms such that the parent comes first
  // For constraints c, e: how much r_c changes along r_e per unit multiplier.
  // [0] with the inverse masses, [1] with 1 for every atom (minimisation).
  std::vector<double> coupling[2];
  void finish(const std::vector<AtomType>& types);   // throws if the atoms are not connected
};

// Consecutive atoms; a lone atom is a molecule of kind -1.
struct Molecule { int first = 0, count = 1, kind = -1; };

struct System {
  std::vector<AtomType> types;
  std::vector<MoleculeKind> kinds;
  std::vector<Molecule> molecules;   // every atom is in one, in order
  size_t constraints = 0;
  // One entry per atom.
  std::vector<int> type;
  std::vector<double> mass, charge;
  std::vector<Vec3> x, v;
  // Box lengths crossed so far: x + image * box is the unwrapped position.
  // x itself is folded back only when the neighbour list is rebuilt.
  struct Image { int64_t k[3] = {0, 0, 0}; };
  std::vector<Image> image;

  // Reduced units: Boltzmann's constant and the two factors below are 1.
  bool reduced = false;
  double kb = kBoltzmann, bar = kBarPerPressure, density_unit = kDensity;
  void use_reduced_units() { reduced = true; kb = bar = density_unit = 1; }

  bool periodic = false;
  Vec3 box;                        // edge lengths, used when periodic
  // Conserved momentum components, not counted in the temperature.
  int removed_dof = 0;

  size_t size() const { return x.size(); }
  double volume() const { return periodic ? box.x * box.y * box.z : 0.0; }
  int dof() const { return 3 * static_cast<int>(size()) - removed_dof - static_cast<int>(constraints); }
  bool molecular() const { return molecules.size() != x.size(); }
  bool charged() const { for (double q : charge) if (q != 0) return true; return false; }
  double total_charge() const { double q = 0; for (double c : charge) q += c; return q; }
  void add_atom(int t, const Vec3& pos, const Vec3& vel = Vec3());
  // As many positions as the kind has atoms.  A molecule cut by the box edge
  // is made whole; from then on x + image * box keeps it whole.
  void add_molecule(int kind, const std::vector<Vec3>& pos, const std::vector<Vec3>& vel);
  void clear_atoms();
  // x_i - x_j inside one molecule, whichever sides of the box they are on.
  Vec3 inside(int i, int j) const { return separation(x, i, j); }
  Vec3 separation(const std::vector<Vec3>& r, int i, int j) const {
    Vec3 d = r[i] - r[j];
    if (periodic) for (int k = 0; k < 3; ++k) d[k] += static_cast<double>(image[i].k[k] - image[j].k[k]) * box[k];
    return d;
  }
  Vec3 centre(const Molecule& m) const;            // relative to its first atom
  Vec3 centre_velocity(const Molecule& m) const;
  double mass_of(const Molecule& m) const;
  Vec3 unwrapped(size_t i) const;
  void wrap();                     // fold every atom into [0, box)

  double kinetic() const;          // kJ/mol
  Vec3 kinetic_diagonal() const;   // sum m v_a^2 per axis (twice the energy)
  double temperature() const;      // K
  Vec3 centre_kinetic_diagonal() const;            // the same of the molecules' centres
  Vec3 momentum() const;
  void remove_momentum();
  // Maxwell-Boltzmann velocities along the free directions, momentum removed, scaled to exactly T.
  // The same seed gives the same velocities on every platform.
  void draw_velocities(double temperature, uint64_t seed);
};

}  // namespace md
