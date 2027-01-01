// SPDX-License-Identifier: ECL-2.0
#include "conformers.hpp"

#include "../qm/molecule.hpp"
#include "../qm/vibration.hpp"
#include "data.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <iomanip>
#include <map>
#include <queue>
#include <random>
#include <set>
#include <stdexcept>
#include <utility>
#ifdef _OPENMP
#include <omp.h>
#endif

namespace eccextb {
namespace {
const double kDegree = 3.14159265358979323846 / 180;
const double kKjPerHartree = 2625.4996;
const double kKcalPerHartree = 627.5094740631;
const double kSameRmsd = 0.2;      // angstrom, of two results that are one conformer
const double kSameEnergy = 0.4;    // kJ/mol
const double kCoarseMargin = 15;   // kJ/mol above the window that a rough structure may lie

double covalentSum(int zi, int zj) {  // bohr; the table holds 4/3 of the radii
  const Element *a = findElement(zi), *b = findElement(zj);
  if (!a || !b) throw std::runtime_error(std::string("no parameters for ") + qm::element_symbol(a ? zj : zi));
  return 0.75 * (a->rCov + b->rCov);
}
double distance(const Molecule& m, int i, int j) { return (m.xyz.col(i) - m.xyz.col(j)).norm(); }
double angle(const Molecule& m, int i, int j, int k) {
  const Eigen::Vector3d u = m.xyz.col(i) - m.xyz.col(j), v = m.xyz.col(k) - m.xyz.col(j);
  return std::acos(std::clamp(u.dot(v) / (u.norm() * v.norm()), -1.0, 1.0)) / kDegree;
}
bool chalcogen(int z) { return z == 8 || z == 16 || z == 34; }

// The bonds from every atom; -1 where no path leads (or none without a-b).
std::vector<int> steps(const Graph& g, int from, int a = -1, int b = -1) {
  std::vector<int> d(g.bonds.size(), -1);
  std::queue<int> todo;
  d[from] = 0;
  todo.push(from);
  while (!todo.empty()) {
    const int i = todo.front();
    todo.pop();
    for (int j : g.bonds[i]) {
      if (d[j] >= 0 || (i == a && j == b) || (i == b && j == a)) continue;
      d[j] = d[i] + 1;
      todo.push(j);
    }
  }
  return d;
}

enum Shape { Round, Flat, Rod, Other };  // sp3-like, sp2-like, sp

class Shapes {
 public:
  Shapes(const Molecule& m, const Graph& g) : mol(m), graph(g) {
    for (int i = 0; i < m.size(); ++i) shape.push_back(own(i));
    // The lone pair of N next to a flat carbon belongs to it (amide, aniline).
    const auto first = shape;
    for (int i = 0; i < m.size(); ++i)
      if (m.z[i] == 7 && g.bonds[i].size() == 3 && first[i] == Round)
        for (int j : g.bonds[i])
          if (m.z[j] == 6 && first[j] == Flat) shape[i] = Flat;
  }
  Shape operator[](int i) const { return shape[i]; }
  // Of O and S with two bonds: flat towards a flat neighbour (ester, phenol).
  bool conjugated(int i, int j) const {
    const auto takes = [&](int a, int b) {
      return shape[a] == Flat || (chalcogen(mol.z[a]) && graph.bonds[a].size() == 2 && shape[b] == Flat);
    };
    return takes(i, j) && takes(j, i);
  }
  bool doubleBond(int i, int j) const {
    if (shape[i] != Flat || shape[j] != Flat) return false;
    const double d = distance(mol, i, j) * kBohrInAngstrom;
    if (mol.z[i] == 6 && mol.z[j] == 6) return d < 1.40;
    const bool longer = (mol.z[i] == 7 && graph.bonds[i].size() == 3) || (mol.z[j] == 7 && graph.bonds[j].size() == 3);
    return d < (longer ? 1.31 : 1.33);
  }

 private:
  Shape own(int i) const {
    const auto& n = graph.bonds[i];
    const int z = mol.z[i];
    if (n.size() < 2 || n.size() > 4) return Other;
    if (n.size() == 2) {
      if (angle(mol, n[0], i, n[1]) > 165) return Rod;
      return z == 6 || z == 7 ? Flat : Round;
    }
    if (n.size() == 3 && (z == 5 || z == 6 || z == 7)) {
      const double sum = angle(mol, n[0], i, n[1]) + angle(mol, n[1], i, n[2]) + angle(mol, n[2], i, n[0]);
      return sum > 350 ? Flat : Round;
    }
    return Round;
  }
  const Molecule& mol;
  const Graph& graph;
  std::vector<Shape> shape;
};

// The heaviest neighbour of end that is not on the axis.
int reference(const Molecule& m, const Graph& g, int end, int axis) {
  int best = -1;
  for (int j : g.bonds[end])
    if (j != axis && (best < 0 || m.z[j] > m.z[best])) best = j;
  return best;
}
// How many of the neighbours beside the axis are alike, if all are.
int alike(const Graph& g, int end, int axis) {
  int n = 0, kind = -1;
  for (int j : g.bonds[end]) {
    if (j == axis) continue;
    if (kind >= 0 && g.kind[j] != kind) return 1;
    kind = g.kind[j];
    ++n;
  }
  return n;
}

// Rotation (or, mirror, rotation and reflection) of the columns of b onto a.
Eigen::Matrix3d superpose(const Eigen::Matrix3Xd& a, const Eigen::Matrix3Xd& b, bool mirror) {
  const Eigen::JacobiSVD<Eigen::Matrix3d> svd(a * b.transpose(), Eigen::ComputeFullU | Eigen::ComputeFullV);
  Eigen::Vector3d sign(1, 1, 1);
  const double det = (svd.matrixU() * svd.matrixV().transpose()).determinant();
  if ((det < 0) != mirror) sign[2] = -1;
  return svd.matrixU() * sign.asDiagonal() * svd.matrixV().transpose();
}

// The shortest distance between atoms more than two bonds apart, in sums of
// their covalent radii.
const double kClash = 1.4;  // below: no start
const double kTight = 1.9;  // below: opened first (H-H 1.2 angstrom, C-H 2.0)
double closest(const Molecule& m, const std::vector<std::vector<int>>& apart) {
  double least = 9;
  for (int i = 0; i < m.size(); ++i)
    for (int j = 0; j < i; ++j)
      if (apart[i][j] < 0 || apart[i][j] > 2)
        least = std::min(least, distance(m, i, j) / covalentSum(m.z[i], m.z[j]));
  return least;
}

// Saturated rings of five to eight atoms and how to pucker them. Planar
// (conjugated) rings and rings with a bridge or a fused ring are left as given.
struct Ring {
  std::vector<int> atoms;                 // in order around the ring
  std::vector<std::vector<int>> hanging;  // per ring atom, the atoms beyond it
};
struct RingOp {
  int ring;
  bool invert;
  std::vector<std::pair<int, double>> lift;  // ring position, angstrom along the normal
  std::vector<double> heights;               // large rings: the whole ring redrawn with these heights (angstrom)
};
using Variant = std::vector<RingOp>;

std::vector<Ring> findRings(const Molecule& m, const Graph& g) {
  const Shapes shape(m, g);
  std::set<std::vector<int>> seen;
  std::vector<Ring> out;
  for (int i = 0; i < m.size(); ++i)
    for (int j : g.bonds[i]) {
      if (j < i) continue;
      // The shortest way round that uses the bond i-j.
      std::vector<int> from(m.size(), -2);
      std::queue<int> todo;
      from[i] = -1;
      todo.push(i);
      while (!todo.empty() && from[j] == -2) {
        const int a = todo.front();
        todo.pop();
        for (int b : g.bonds[a])
          if (from[b] == -2 && !(a == i && b == j)) { from[b] = a; todo.push(b); }
      }
      if (from[j] == -2) continue;
      Ring r;
      for (int a = j; a >= 0; a = from[a]) r.atoms.push_back(a);
      const int n = int(r.atoms.size());
      if (n < 5 || n > 12) continue;
      std::vector<int> key = r.atoms;
      std::sort(key.begin(), key.end());
      if (!seen.insert(key).second) continue;
      bool ok = true;
      for (int k = 0; k < n && ok; ++k) {
        const int a = r.atoms[k], b = r.atoms[(k + 1) % n];
        ok = shape[a] != Rod && shape[a] != Other && !(shape[a] == Flat && shape[b] == Flat);
        std::vector<int> beyond;
        for (int x : g.bonds[a]) {
          if (std::find(r.atoms.begin(), r.atoms.end(), x) != r.atoms.end()) continue;
          const std::vector<int> d = steps(g, x, a, x);
          for (int y = 0; y < m.size(); ++y) {
            if (d[y] < 0) continue;
            if (std::find(r.atoms.begin(), r.atoms.end(), y) != r.atoms.end()) ok = false;  // a bridge or fused ring
            beyond.push_back(y);
          }
        }
        r.hanging.push_back(beyond);
      }
      if (ok) out.push_back(r);
    }
  return out;
}

// The up/down patterns of a large ring, one per class under rotation, reflection and
// swapping up with down; the same-sided patterns are left out.
std::vector<unsigned> ringPatterns(int n) {
  const unsigned all = (1u << n) - 1;
  const auto rotate = [&](unsigned m, int s) { return ((m << s) | (m >> (n - s))) & all; };
  const auto reverse = [&](unsigned m) {
    unsigned r = 0;
    for (int i = 0; i < n; ++i)
      if (m >> i & 1) r |= 1u << (n - 1 - i);
    return r;
  };
  std::vector<unsigned> out;
  for (unsigned m = 1; m < all; ++m) {
    unsigned least = m;
    for (int s = 0; s < n; ++s)
      for (unsigned v : {rotate(m, s), rotate(reverse(m), s)}) least = std::min({least, v, all ^ v});
    if (least == m) out.push_back(m);
  }
  return out;
}

// A few shapes of each ring: inverted (a chair into the other chair, which
// turns axial into equatorial), and atoms lifted out of the mean plane.
std::vector<Variant> ringVariants(const std::vector<Ring>& rings) {
  std::vector<Variant> out;
  const int count = std::min<int>(rings.size(), 4);
  for (int k = 1; k < (1 << count); ++k)
  {
    Variant v;
    for (int r = 0; r < count; ++r)
      if (k >> r & 1) v.push_back({r, true, {}});
    out.push_back(v);
  }
  for (int r = 0; r < count; ++r) {
    const int n = int(rings[r].atoms.size());
    if (n >= 8) {
      // One lifted atom or a boat does not reach the cyclooctane minima: draw the ring as a
      // polygon with every atom up or down, which covers boat-chair, crown, twist-boat and so on.
      const std::vector<unsigned> masks = ringPatterns(n);
      const size_t step = (masks.size() + 15) / 16;
      for (size_t i = 0; i < masks.size(); i += step) {
        RingOp op{r, false, {}, {}};
        for (int k = 0; k < n; ++k) op.heights.push_back(masks[i] >> k & 1 ? 0.5 : -0.5);
        out.push_back({op});
      }
      continue;
    }
    for (int k = 0; k < std::min(n, 3); ++k)
      for (double up : {0.5, -0.5}) out.push_back({{r, false, {{k, up}}}});
    out.push_back({{r, false, {{0, 0.4}, {1, -0.4}}}});  // a twist
    if (n >= 6)
      for (double up : {0.6, -0.6}) out.push_back({{r, false, {{0, up}, {n / 2, up}}}});  // a boat
  }
  if (out.size() > 24) out.resize(24);
  return out;
}

void pucker(Molecule& m, const std::vector<Ring>& rings, const Variant& variant) {
  for (const RingOp& op : variant) {
    const Ring& r = rings[op.ring];
    const int n = int(r.atoms.size());
    Eigen::Matrix3Xd x(3, n);
    for (int k = 0; k < n; ++k) x.col(k) = m.xyz.col(r.atoms[k]);
    const Eigen::Vector3d centre = x.rowwise().mean();
    x.colwise() -= centre;
    const Eigen::Vector3d normal = Eigen::JacobiSVD<Eigen::Matrix3Xd>(x, Eigen::ComputeFullU).matrixU().col(2);
    const auto carry = [&](int k, const Eigen::Vector3d& to, const Eigen::Matrix3d& turn) {
      const Eigen::Vector3d at = m.xyz.col(r.atoms[k]);
      for (int i : r.hanging[k]) m.xyz.col(i) = to + turn * (m.xyz.col(i) - at);
      m.xyz.col(r.atoms[k]) = to;
    };
    if (!op.heights.empty()) {
      // The ring as a regular polygon, bond lengths about right, in the order of the given atoms
      // and turning the same way about the normal. Substituents keep their place in the local frame
      // of their ring atom (outward, along the ring normal, third), so cis and trans stay.
      Eigen::Vector3d ring = Eigen::Vector3d::Zero();
      for (int k = 0; k < n; ++k) ring += x.col(k).cross(x.col((k + 1) % n));
      const Eigen::Vector3d up = ring.dot(normal) < 0 ? Eigen::Vector3d(-normal) : normal;
      Eigen::Vector3d e1 = x.col(0) - x.col(0).dot(up) * up;
      e1 = e1.norm() > 1e-6 ? Eigen::Vector3d(e1.normalized()) : Eigen::Vector3d(up.unitOrthogonal());
      const Eigen::Vector3d e2 = up.cross(e1);
      double dz2 = 0;
      for (int k = 0; k < n; ++k) dz2 += std::pow(op.heights[k] - op.heights[(k + 1) % n], 2) / n;
      const double edge = std::sqrt(std::max(1.53 * 1.53 - dz2, 0.5));
      const double radius = edge / (2 * std::sin(M_PI / n)) / kBohrInAngstrom;
      std::vector<Eigen::Vector3d> to(n), old(n);
      for (int k = 0; k < n; ++k) {
        const double a = 2 * M_PI * k / n;
        to[k] = centre + radius * (std::cos(a) * e1 + std::sin(a) * e2) + op.heights[k] / kBohrInAngstrom * up;
        old[k] = m.xyz.col(r.atoms[k]);
      }
      const auto frame = [&](const std::vector<Eigen::Vector3d>& p, int k) {
        const Eigen::Vector3d u1 = (p[(k + n - 1) % n] - p[k]).normalized(), u2 = (p[(k + 1) % n] - p[k]).normalized();
        const Eigen::Vector3d b = -(u1 + u2).normalized(), t = u1.cross(u2).normalized();
        Eigen::Matrix3d f;
        f << b, t, b.cross(t);
        return f;
      };
      std::vector<Eigen::Matrix3d> turn(n);
      for (int k = 0; k < n; ++k) turn[k] = frame(to, k) * frame(old, k).transpose();
      for (int k = 0; k < n; ++k) carry(k, to[k], turn[k]);
    } else if (op.invert) {
      std::vector<Eigen::Vector3d> to(n);
      std::vector<Eigen::Matrix3d> turn(n);
      for (int k = 0; k < n; ++k) {
        const double z = x.col(k).dot(normal);
        Eigen::Vector3d out = x.col(k) - z * normal;
        out = out.norm() > 1e-6 ? Eigen::Vector3d(out.normalized()) : Eigen::Vector3d(normal.unitOrthogonal());
        // An axial bond turns to equatorial and back: 70.5 degrees towards the ring's rim.
        const double by = 70.5 * kDegree * std::clamp(z * kBohrInAngstrom / 0.25, -1.0, 1.0);
        turn[k] = Eigen::AngleAxisd(by, normal.cross(out)).toRotationMatrix();
        to[k] = centre + x.col(k) - 2 * z * normal;
      }
      for (int k = 0; k < n; ++k) carry(k, to[k], turn[k]);
    } else {
      for (const auto& [k, by] : op.lift) carry(k, Eigen::Vector3d(m.xyz.col(r.atoms[k]) + by / kBohrInAngstrom * normal), Eigen::Matrix3d::Identity());
    }
  }
}
}  // namespace

Graph bondGraph(const Molecule& m) {
  const int n = m.size();
  Graph g;
  g.bonds.resize(n);
  for (int i = 0; i < n; ++i)
    for (int j = 0; j < n; ++j)
      if (i != j && distance(m, i, j) < 1.25 * covalentSum(m.z[i], m.z[j])) g.bonds[i].push_back(j);
  // Tell atoms apart by their element, then by their neighbours, until nothing new is found.
  g.kind = m.z;
  for (std::size_t count = 0;;) {
    std::vector<std::vector<int>> key(n);
    for (int i = 0; i < n; ++i) {
      for (int j : g.bonds[i]) key[i].push_back(g.kind[j]);
      std::sort(key[i].begin(), key[i].end());
      key[i].insert(key[i].begin(), g.kind[i]);
    }
    std::map<std::vector<int>, int> number;
    for (const auto& k : key) number.emplace(k, 0);
    int next = 0;
    for (auto& k : number) k.second = next++;
    for (int i = 0; i < n; ++i) g.kind[i] = number[key[i]];
    if (number.size() == count) return g;
    count = number.size();
  }
}

double torsion(const Molecule& m, const std::array<int, 4>& t) {
  const Eigen::Vector3d axis = (m.xyz.col(t[2]) - m.xyz.col(t[1])).normalized();
  const Eigen::Vector3d u = m.xyz.col(t[0]) - m.xyz.col(t[1]), v = m.xyz.col(t[3]) - m.xyz.col(t[2]);
  const Eigen::Vector3d p = u - axis * axis.dot(u), q = v - axis * axis.dot(v);
  return std::atan2(axis.dot(p.cross(q)), p.dot(q)) / kDegree;
}

void setTorsion(Molecule& m, const Rotor& r, double degrees) {
  const Eigen::Vector3d at = m.xyz.col(r.atoms[2]);
  const Eigen::Vector3d axis = (at - m.xyz.col(r.atoms[1])).normalized();
  const Eigen::Matrix3d turn = Eigen::AngleAxisd((degrees - torsion(m, r.atoms)) * kDegree, axis).toRotationMatrix();
  for (int i : r.side) m.xyz.col(i) = at + turn * (m.xyz.col(i) - at);
}

std::vector<Rotor> findRotors(const Molecule& m, const Graph& g) {
  const Shapes shape(m, g);
  std::vector<Rotor> out;
  for (int a = 0; a < m.size(); ++a) {
    if (g.bonds[a].size() < 2 || shape[a] == Rod || shape[a] == Other) continue;
    for (int b : g.bonds[a]) {
      const std::vector<int> beyond = steps(g, b, a, b);
      if (beyond[a] >= 0) continue;  // a ring
      int before = a, c = b;
      while (shape[c] == Rod) {  // through a triple bond to its other end
        const int next = g.bonds[c][0] == before ? g.bonds[c][1] : g.bonds[c][0];
        before = c;
        c = next;
      }
      if (a > c || g.bonds[c].size() < 2 || shape[c] == Other) continue;
      const bool rod = c != b;
      if (!rod && shape.doubleBond(a, c)) continue;
      const int atA = alike(g, a, b), atC = alike(g, c, before);
      std::vector<double> angles;
      if (!rod && chalcogen(m.z[a]) && chalcogen(m.z[c])) {
        angles = {90, -90};
      } else if (!rod && shape.conjugated(a, c)) {
        const auto inRing = [&](int i) {
          for (int j : g.bonds[i])
            if (steps(g, j, i, j)[i] >= 0) return true;
          return false;
        };
        // Slightly out of the plane, where the forces of a planar start vanish by symmetry.
        if (inRing(a) && inRing(c)) angles = {40, -40, 140, -140};
        else if ((inRing(a) || inRing(c)) && m.z[reference(m, g, a, b)] > 1 && m.z[reference(m, g, c, before)] > 1)
          angles = {10, 90, 190, -90};  // an ortho group turns an aryl ether or ester out of the plane
        else angles = {10, 190};
        if (atA == 2 || atC == 2) angles.resize(angles.size() / 2);
      } else if (atA == 3 || atC == 3) {
        continue;
      } else if (!rod && (shape[a] == Flat || shape[c] == Flat)) {
        if ((shape[a] == Flat && atA == 2) || (shape[c] == Flat && atC == 2)) angles = {90, 10};
        else angles = {60, 120, 180, 240, 300, 5};
      } else {
        angles = {180, 60, -60};
      }
      if (angles.size() < 2) continue;
      Rotor r;
      r.atoms = {reference(m, g, a, b), a, c, reference(m, g, c, before)};
      r.angles = angles;
      const std::vector<int> turning = steps(g, c, before, c);
      for (int i = 0; i < m.size(); ++i)
        if (turning[i] >= 0) r.side.push_back(i);
      out.push_back(r);
    }
  }
  return out;
}

int fragments(const Graph& g) {
  std::vector<bool> seen(g.bonds.size());
  int n = 0;
  for (std::size_t i = 0; i < seen.size(); ++i) {
    if (seen[i]) continue;
    ++n;
    const auto d = steps(g, int(i));
    for (std::size_t j = 0; j < seen.size(); ++j)
      if (d[j] >= 0) seen[j] = true;
  }
  return n;
}

bool flexibleRing(const Graph& g) {  // two neighbours with four bonds each in a ring of five or more
  for (int i = 0; i < int(g.bonds.size()); ++i)
    for (int j : g.bonds[i])
      if (i < j && g.bonds[i].size() == 4 && g.bonds[j].size() == 4 && steps(g, i, i, j)[j] >= 4) return true;
  return false;
}

bool chiral(const Molecule& m, const Graph& g) {
  const int n = m.size();
  // The molecule and its mirror image, their atoms told apart as in bondGraph
  // and by the hand of centres with four different neighbours. Equal in the
  // end: a meso compound, or no such centre.
  std::array<std::vector<int>, 2> kind = {g.kind, g.kind};
  for (std::size_t count = 0;;) {
    std::array<std::vector<std::vector<int>>, 2> key;
    std::map<std::vector<int>, int> number;
    for (int image = 0; image < 2; ++image)
      for (int i = 0; i < n; ++i) {
        std::vector<std::pair<int, int>> next;
        for (int j : g.bonds[i]) next.emplace_back(kind[image][j], j);
        std::sort(next.begin(), next.end());
        int hand = 0;
        if (next.size() == 4 && next[0].first != next[1].first && next[1].first != next[2].first &&
            next[2].first != next[3].first) {
          Eigen::Matrix3d d;
          for (int k = 0; k < 3; ++k) d.col(k) = m.xyz.col(next[k].second) - m.xyz.col(next[3].second);
          hand = (d.determinant() > 0) == (image == 0) ? 1 : 2;
        }
        std::vector<int> own = {kind[image][i], hand};
        for (const auto& x : next) own.push_back(x.first);
        number.emplace(own, 0);
        key[image].push_back(own);
      }
    int next = 0;
    for (auto& k : number) k.second = next++;
    for (int image = 0; image < 2; ++image)
      for (int i = 0; i < n; ++i) kind[image][i] = number[key[image][i]];
    if (number.size() == count) break;
    count = number.size();
  }
  for (auto& k : kind) std::sort(k.begin(), k.end());
  return kind[0] != kind[1];
}

std::string bondChanges(const Molecule& m, const Graph& before, const Graph& after) {
  const auto name = [&](int i) { return qm::element_symbol(m.z[i]) + std::to_string(i + 1); };
  const auto lacks = [](const Graph& g, int i, int j) {
    return std::find(g.bonds[i].begin(), g.bonds[i].end(), j) == g.bonds[i].end();
  };
  std::vector<std::string> said;
  std::set<std::pair<int, int>> moved;
  for (int h = 0; h < m.size(); ++h) {
    if (m.z[h] != 1 || before.bonds[h].size() != 1 || after.bonds[h].size() != 1) continue;
    const int from = before.bonds[h][0], to = after.bonds[h][0];
    if (from == to) continue;
    said.push_back(name(h) + " moved from " + name(from) + " to " + name(to));
    moved.insert(std::minmax(h, from));
    moved.insert(std::minmax(h, to));
  }
  for (int i = 0; i < m.size(); ++i)
    for (int j = i + 1; j < m.size(); ++j) {
      if (lacks(before, i, j) == lacks(after, i, j) || moved.count({i, j})) continue;
      said.push_back("the bond " + name(i) + "-" + name(j) + (lacks(after, i, j) ? " broke" : " formed"));
    }
  std::string all;
  for (std::size_t k = 0; k < said.size() && k < 4; ++k) all += (k ? ", " : "") + said[k];
  return said.size() > 4 ? all + " and more" : all;
}

Eigen::Vector3d rotationalConstants(const Molecule& m) {
  Eigen::VectorXd w(m.size());
  for (int i = 0; i < m.size(); ++i) w[i] = m.z[i] <= 36 ? qm::isotope_mass(m.z[i]) : 2.5 * m.z[i];  // only compared, never printed
  const Eigen::Vector3d centre = m.xyz * w / w.sum();
  Eigen::Matrix3d inertia = Eigen::Matrix3d::Zero();
  for (int i = 0; i < m.size(); ++i) {
    const Eigen::Vector3d r = m.xyz.col(i) - centre;
    inertia += w[i] * (r.squaredNorm() * Eigen::Matrix3d::Identity() - r * r.transpose());
  }
  const Eigen::Vector3d i = Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d>(inertia).eigenvalues();
  // h / (8 pi^2 c) in cm-1 dalton angstrom^2
  return i.unaryExpr([](double x) { return x > 1e-3 ? 16.857629 / (x * kBohrInAngstrom * kBohrInAngstrom) : 0.0; });
}

double matchRmsd(const Molecule& a, const Molecule& b, const Graph& g, bool mirror) { return matchRmsd(a, b, g, g, mirror); }

double matchRmsd(const Molecule& a, const Molecule& b, const Graph& ga, const Graph& gb, bool mirror) {
  const int n = a.size();
  Eigen::Matrix3Xd x = a.xyz * kBohrInAngstrom, y = b.xyz * kBohrInAngstrom;
  x.colwise() -= x.rowwise().mean().eval();
  y.colwise() -= y.rowwise().mean().eval();
  if (b.size() != n) return -1;
  if (n < 3) return n < 2 || !(ga == bondGraph(b)) ? 0 : std::fabs((x.col(0) - x.col(1)).norm() - (y.col(0) - y.col(1)).norm()) / 2;
  const double reach = 0.5;  // angstrom
  // members: the atoms of a by kind; like: the atoms of b of that kind (the
  // kinds are numbered the same way in two graphs of one shape).
  std::map<int, std::vector<int>> members, like;
  for (int i = 0; i < n; ++i) members[ga.kind[i]].push_back(i);
  for (int i = 0; i < n; ++i) like[gb.kind[i]].push_back(i);
  const Graph& g = ga;
  // Three atoms fix the position: those with the fewest like atoms, far from one line.
  std::vector<int> order(n);
  for (int i = 0; i < n; ++i) order[i] = i;
  std::stable_sort(order.begin(), order.end(), [&](int i, int j) {
    return members[g.kind[i]].size() < members[g.kind[j]].size();
  });
  int t[3] = {order[0], -1, -1};
  double best = 0;
  for (int i : order) {
    const double v = (x.col(i) - x.col(t[0])).norm() / members[g.kind[i]].size();
    if (v > best + 1e-6) { best = v; t[1] = i; }
  }
  if (t[1] < 0) return -1;
  best = 0;
  for (int i : order) {
    const double v = (x.col(i) - x.col(t[0])).cross(x.col(t[1]) - x.col(t[0])).norm() / members[g.kind[i]].size();
    if (v > best + 1e-6) { best = v; t[2] = i; }
  }
  const bool line = best < 1e-3;
  if (line) t[2] = t[1];
  const auto apart = [&](int i, int j, int k, int l) {
    return std::fabs((x.col(i) - x.col(j)).norm() - (y.col(k) - y.col(l)).norm()) > 2 * reach;
  };
  double least = -1;
  Eigen::Matrix3Xd p(3, 3), q(3, 3), moved(3, n), other(3, n);
  for (int i : like[g.kind[t[0]]])
    for (int j : like[g.kind[t[1]]]) {
      if (j == i || apart(t[0], t[1], i, j)) continue;
      for (int k : like[g.kind[t[2]]]) {
        if ((k == j) != line || k == i || apart(t[0], t[2], i, k) || apart(t[1], t[2], j, k)) continue;
        const int u[3] = {i, j, k};
        for (int c = 0; c < 3; ++c) { p.col(c) = x.col(t[c]); q.col(c) = y.col(u[c]); }
        const Eigen::Vector3d cp = p.rowwise().mean(), cq = q.rowwise().mean();
        const Eigen::Matrix3d turn = superpose(p.colwise() - cp, q.colwise() - cq, mirror);
        moved = (turn * (y.colwise() - cq)).colwise() + cp;
        // Each atom takes the nearest free one of its kind.
        std::vector<bool> used(n);
        bool ok = true;
        for (int e = 0; e < n && ok; ++e) {
          int near = -1;
          double d = 2 * reach;
          for (int f : like[g.kind[e]])
            if (!used[f] && (x.col(e) - moved.col(f)).norm() < d) { d = (x.col(e) - moved.col(f)).norm(); near = f; }
          if ((ok = near >= 0)) { used[near] = true; other.col(e) = y.col(near); }
        }
        if (!ok) continue;
        const Eigen::RowVectorXd off = (x - superpose(x, other, mirror) * other).colwise().norm();
        if (off.maxCoeff() > reach) continue;  // one turned OH hides in the mean of many atoms
        const double rmsd = std::sqrt(off.squaredNorm() / n);
        if (least < 0 || rmsd < least) least = rmsd;
        if (least < 0.02) return least;
      }
    }
  return least;
}

namespace {
struct HostGuestParts {
  std::vector<int> host, guest;  // atoms from 0
  int hostCharge = 0, guestCharge = 0;
  double hostEnergy = 0, guestEnergy = 0;
};

// 1-based and compressed: 1-6 or 1-5,9.
std::string atomRanges(const std::vector<int>& atoms) {
  std::string text;
  for (std::size_t i = 0; i < atoms.size();) {
    std::size_t j = i;
    while (j + 1 < atoms.size() && atoms[j + 1] == atoms[j] + 1) ++j;
    if (!text.empty()) text += ",";
    text += std::to_string(atoms[i] + 1);
    if (j > i) text += "-" + std::to_string(atoms[j] + 1);
    i = j + 1;
  }
  return text;
}

Molecule part(const Molecule& whole, const std::vector<int>& atoms, int charge, int unpaired) {
  Molecule m;
  m.charge = charge;
  m.unpaired = unpaired;
  m.xyz.resize(3, atoms.size());
  for (std::size_t i = 0; i < atoms.size(); ++i) {
    m.z.push_back(whole.z[atoms[i]]);
    m.xyz.col(i) = whole.xyz.col(atoms[i]);
  }
  return m;
}

// How far the guest's centre lies inside the convex hull of the host's atoms:
// the least over 400 directions of the host's reach minus the centre's, in
// angstrom, negative outside. The same as depth() of scripts/parsers/crest.conformers.
double guestDepth(const Molecule& m, const std::vector<int>& host, const std::vector<int>& guest) {
  Eigen::Vector3d centre = Eigen::Vector3d::Zero();
  for (int i : guest) centre += m.xyz.col(i) * kBohrInAngstrom;
  centre /= double(guest.size());
  const int n = 400;
  double best = 0;
  for (int i = 0; i < n; ++i) {
    const double z = 1 - 2 * (i + 0.5) / n, r = std::sqrt(1 - z * z);
    const double t = 3.14159265358979323846 * (3 - std::sqrt(5.0)) * i;
    const Eigen::Vector3d d(r * std::cos(t), r * std::sin(t), z);
    double reach = -1e300;
    for (int h : host) reach = std::max(reach, (m.xyz.col(h) * kBohrInAngstrom).dot(d));
    const double gap = reach - centre.dot(d);
    if (i == 0 || gap < best) best = gap;
  }
  return best;
}

// The table and the structures, lowest first, for the Conformers panel.
void writeConformers(std::ostream& os, const std::vector<Conformer>& out, const HostGuestParts* hg = nullptr) {
  os << std::fixed;
  os << "# Two mirror images count as one conformer; mirror_images 2 marks such a pair.\n"
        "# Populations: Boltzmann weights of the energies at 298.15 K, with both mirror images.\n"
        "begin conformer_table  # rank energy(hartree) relative(kJ/mol) relative(kcal/mol) mirror_images population\n";
  for (std::size_t k = 0; k < out.size(); ++k) {
    const double rel = out[k].energy - out[0].energy;
    os << k + 1 << std::setprecision(10) << " " << out[k].energy << std::setprecision(3) << " " << rel * kKjPerHartree
       << " " << rel * kKcalPerHartree << " " << out[k].mirrorImages << " " << std::setprecision(4) << out[k].population << "\n";
  }
  os << "end conformer_table\n";
  if (hg)
    os << "begin host_guest  # part atoms charge energy(hartree)\nhost " << atomRanges(hg->host) << " " << hg->hostCharge << " "
       << std::setprecision(10) << hg->hostEnergy << "\nguest " << atomRanges(hg->guest) << " " << hg->guestCharge << " "
       << hg->guestEnergy << "\nend host_guest\n";
  for (std::size_t k = 0; k < out.size(); ++k) {
    os << "begin conformer " << k + 1 << " relative_kcal " << std::setprecision(4)
       << (out[k].energy - out[0].energy) * kKcalPerHartree;
    if (hg) os << " eint_kcal " << out[k].eint << " depth_angstrom " << std::setprecision(3) << out[k].depth << std::setprecision(4);
    os << "  # index symbol x y z (angstrom)\n" << std::setprecision(10);
    for (int i = 0; i < out[k].mol.size(); ++i) {
      os << i + 1 << " " << qm::element_symbol(out[k].mol.z[i]);
      for (int c = 0; c < 3; ++c) os << " " << out[k].mol.xyz(c, i) * kBohrInAngstrom;
      os << "\n";
    }
    os << "end conformer\n";
  }
}
}  // namespace

std::vector<Conformer> searchConformers(const Molecule& given, const SearchOptions& opt, const Optimiser& optimise,
                                        std::ostream& os) {
  const auto loop = [&](const char* stage, int n, const std::function<void(int)>& body) {
    int done = 0;
    std::exception_ptr error;
#pragma omp parallel for schedule(dynamic)
    for (int i = 0; i < n; ++i) {
      std::exception_ptr mine;
      try { body(i); } catch (...) { mine = std::current_exception(); }
#pragma omp critical(ecce_conformer_progress)
      {
        ++done;
        if (mine) error = mine;
        os << "progress conformers stage=" << stage << " start=" << done << "/" << n << "\n";
        os.flush();
      }
    }
    if (error) std::rethrow_exception(error);
  };
  // Each optimisation runs on one thread, so that its sums, and with them the
  // path it takes, are the same whatever the number of threads.
#ifdef _OPENMP
  omp_set_max_active_levels(1);
#endif
  os << std::fixed;
  // Host and guest: checked before the search, which takes the time.
  HostGuestParts hg;
  const bool hostGuest = !opt.guest.empty();
  const int unpaired = std::max(0, given.unpaired);
  if (hostGuest) {
    std::vector<bool> isGuest(given.size(), false);
    for (int a : opt.guest) isGuest[a] = true;
    for (int a = 0; a < given.size(); ++a) (isGuest[a] ? hg.guest : hg.host).push_back(a);
    hg.guestCharge = opt.guestCharge;
    hg.hostCharge = given.charge - opt.guestCharge;
    int guestElectrons = -hg.guestCharge, hostElectrons = -hg.hostCharge;
    for (int a : hg.guest) guestElectrons += given.z[a];
    for (int a : hg.host) hostElectrons += given.z[a];
    if (guestElectrons < 0 || guestElectrons % 2)
      throw std::runtime_error("the guest has " + std::to_string(guestElectrons) + " electrons with charge " +
                               std::to_string(hg.guestCharge) + ": give guest_charge so that it is a closed shell");
    if (hostElectrons < 0 || (hostElectrons - unpaired) % 2)
      throw std::runtime_error("the host has " + std::to_string(hostElectrons) + " electrons with charge " +
                               std::to_string(hg.hostCharge) + ", which does not fit the multiplicity " + std::to_string(unpaired + 1));
  }
  // The bonds are those of the relaxed structure: a drawn one may have rough lengths.
  Optimised first;
  loop("structure", 1, [&](int) { first = optimise(given, true); });
  const Graph g = bondGraph(first.mol);
  if (!(g == bondGraph(given)))
    os << "# The bonds changed when the given structure was optimised. The search uses the new ones.\n";
  if (const int parts = fragments(g); parts > 1)
    os << "# The structure consists of " << parts << " molecules. Their places are not searched, only the shape of each.\n";
  const std::vector<Ring> rings = findRings(first.mol, g);
  const std::vector<Variant> variants = ringVariants(rings);
  if (flexibleRing(g) && rings.empty())
    os << "# A ring of this molecule can have more than one shape, and is not searched. The search keeps the shape of the given structure.\n";

  const std::vector<Rotor> rotors = findRotors(first.mol, g);
  double all = 1;
  for (const Rotor& r : rotors) all *= double(r.angles.size());
  os << "begin rotors  # index atom1 atom2 atom3 atom4 start_values(degree)\n" << std::setprecision(0);
  for (std::size_t k = 0; k < rotors.size(); ++k) {
    os << k + 1;
    for (int a : rotors[k].atoms) os << " " << a + 1;
    for (double v : rotors[k].angles) os << " " << v;
    os << "\n";
  }
  os << "end rotors\n";

  std::vector<std::vector<int>> apart;
  for (int i = 0; i < first.mol.size(); ++i) apart.push_back(steps(g, i));
  // Torsion starts share the limit with the ring shapes, each of which is applied to them.
  const int limit = variants.empty() ? opt.starts : std::max<int>(1, opt.starts / int(variants.size() + 1));
  const bool systematic = all <= limit;
  std::mt19937_64 random(static_cast<unsigned long long>(opt.seed));  // its numbers are the same everywhere
  const auto fraction = [&] { return double(random() >> 11) / 9007199254740992.0; };
  std::vector<Molecule> starts, second;
  std::set<std::vector<int>> tried;
  int clashing = 0;
  const long long most = systematic ? (long long)(all) : 20LL * limit;
  for (long long c = 0; c < most && int(starts.size()) < limit && !rotors.empty(); ++c) {
    std::vector<int> pick;
    long long rest = c;
    for (const Rotor& r : rotors) {
      const int n = int(r.angles.size());
      pick.push_back(systematic ? int(rest % n) : int(random() % n));
      rest /= n;
    }
    if (!tried.insert(pick).second) continue;
    Molecule m = first.mol;
    for (std::size_t k = 0; k < rotors.size(); ++k) setTorsion(m, rotors[k], rotors[k].angles[pick[k]]);
    std::vector<std::pair<double, Molecule>> made;
    const double d = closest(m, apart);
    if (d >= kTight) {
      made.emplace_back(-d, m);
    } else {
      // Two neighbouring torsions of 60 and -60 degrees avoid each other: one of
      // them opens to about 95, and which one makes two conformers.
      for (std::size_t k = 0; k < rotors.size(); ++k)
        for (double by : {35.0, -35.0}) {
          Molecule other = m;
          setTorsion(other, rotors[k], rotors[k].angles[pick[k]] + by);
          if (const double free = closest(other, apart); free >= kClash) made.emplace_back(-free, other);
        }
      std::stable_sort(made.begin(), made.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
      if (made.size() > 2) made.resize(2);
      if (made.empty() && d >= kClash) made.emplace_back(-d, m);
      if (made.empty()) ++clashing;
    }
    for (auto& start : made) {
      // A symmetric start would stay on a saddle point.
      for (Eigen::Index v = 0; v < start.second.xyz.size(); ++v) start.second.xyz.data()[v] += 0.04 * (fraction() - 0.5);
    }
    if (!made.empty()) starts.push_back(made[0].second);
    if (made.size() > 1) second.push_back(made[1].second);
  }
  // The second way out of a clash only where the limit leaves room.
  for (const Molecule& m : second)
    if (int(starts.size()) < limit) starts.push_back(m);
  if (!variants.empty()) {
    std::vector<Molecule> bases = {first.mol};
    bases.insert(bases.end(), starts.begin(), starts.end());
    for (const Variant& v : variants)
      for (const Molecule& b : bases) {
        if (int(starts.size()) >= opt.starts) break;
        Molecule m = b;
        pucker(m, rings, v);
        if (closest(m, apart) < kClash) continue;
        for (Eigen::Index k = 0; k < m.xyz.size(); ++k) m.xyz.data()[k] += 0.04 * (fraction() - 0.5);
        starts.push_back(m);
      }
    os << "conformer_ring_shapes " << variants.size() + 1 << "\n";
  }
  os << "conformer_combinations " << std::setprecision(0) << all << "\nconformer_sampling "
     << (systematic ? "systematic" : "random") << "\n";
  if (!systematic) os << "conformer_seed " << opt.seed << "\n";
  os << "conformer_starts " << starts.size() + 1 << "\nconformer_clashing " << clashing << "\n";

  std::vector<Optimised> found(starts.size() + 1);
  found[0] = first;
  loop("coarse", int(starts.size()), [&](int i) { found[i + 1] = optimise(starts[i], true); });
  int failed = 0, changed = 0, high = 0, twice = 0;
  std::string change;  // the bonds of the first structure lost that way
  const bool handed = chiral(first.mol, g);

  const auto usable = [&](const Optimised& o, bool needConverged) {
    if (!std::isfinite(o.energy) || o.energy == 0 || (needConverged && !o.converged)) { ++failed; return false; }
    const Graph now = bondGraph(o.mol);
    if (!(now == g)) {
      if (++changed == 1) change = bondChanges(o.mol, g, now);
      return false;
    }
    return true;
  };
  // Keeps the lowest of each group of equal structures, in the order of the energy.
  const auto reduce = [&](const std::vector<Optimised>& in, bool last, double limit) {
    std::vector<int> order;
    for (int i = 0; i < int(in.size()); ++i)
      if (usable(in[i], last)) order.push_back(i);
    std::stable_sort(order.begin(), order.end(), [&](int i, int j) { return in[i].energy < in[j].energy; });
    std::vector<Conformer> kept;
    std::vector<Eigen::Vector3d> constants;
    for (int i : order) {
      const Optimised& o = in[i];
      if ((o.energy - in[order[0]].energy) * kKjPerHartree > limit) { ++high; continue; }
      const Eigen::Vector3d b = rotationalConstants(o.mol);
      bool known = false;
      for (std::size_t k = 0; k < kept.size() && !known; ++k) {
        if ((o.energy - kept[k].energy) * kKjPerHartree > (last ? 1 : 2) * kSameEnergy) continue;
        if (((b - constants[k]).array().abs() > 0.03 * constants[k].array()).any()) continue;
        const double same = matchRmsd(kept[k].mol, o.mol, g, false);
        known = same >= 0 && same < kSameRmsd;
        if (known || handed) continue;
        const double image = matchRmsd(kept[k].mol, o.mol, g, true);
        known = image >= 0 && image < kSameRmsd;
      }
      if (known) { ++twice; continue; }
      Conformer c;
      c.mol = o.mol;
      c.energy = o.energy;
      kept.push_back(c);
      constants.push_back(b);
    }
    return kept;
  };

  const std::vector<Conformer> rough = reduce(found, false, opt.window + kCoarseMargin);
  std::vector<Optimised> fine(rough.size());
  loop("tight", int(rough.size()), [&](int i) { fine[i] = optimise(rough[i].mol, false); });
  change.clear();
  const int coarseChanges = changed;
  changed = 0;
  std::vector<Conformer> out = reduce(fine, true, opt.window);
  if (out.empty() && !change.empty())
    throw std::runtime_error("no conformer kept the bonds of the molecule: in the final optimisation " + change +
                             ". The method has no solvent; start from the structure with the new bonds");
  if (out.empty()) throw std::runtime_error("no conformer: none of the optimisations converged");
  changed += coarseChanges;

  double sum = 0;
  for (Conformer& c : out) {
    // The mirror image of a chiral molecule is another molecule.
    const double image = handed ? 0 : matchRmsd(c.mol, c.mol, g, true);
    c.mirrorImages = image >= 0 && image < kSameRmsd ? 1 : 2;
    c.population = c.mirrorImages * std::exp(-(c.energy - out[0].energy) * kKcalPerHartree / (0.0019872043 * 298.15));
    sum += c.population;
  }
  for (Conformer& c : out) c.population /= sum;
  if (hostGuest) {
    // The parts are relaxed alone from their shape in the best conformer.
    const Optimised host = optimise(part(out[0].mol, hg.host, hg.hostCharge, unpaired), false);
    const Optimised guest = optimise(part(out[0].mol, hg.guest, hg.guestCharge, 0), false);
    if (!std::isfinite(host.energy) || host.energy == 0) throw std::runtime_error("the optimisation of the host did not converge");
    if (!std::isfinite(guest.energy) || (guest.energy == 0 && hg.guest.size() > 1))
      throw std::runtime_error("the optimisation of the guest did not converge");
    hg.hostEnergy = host.energy;
    hg.guestEnergy = guest.energy;
    for (Conformer& c : out) {
      c.eint = (c.energy - hg.hostEnergy - hg.guestEnergy) * kKcalPerHartree;
      c.depth = guestDepth(c.mol, hg.host, hg.guest);
    }
  }
  os << "conformer_duplicates " << twice << "\nconformer_above_window " << high << "\nconformer_bonds_changed "
     << changed << "\nconformer_not_converged " << failed << "\nconformers_found " << out.size() << "\n";
  writeConformers(os, out, hostGuest ? &hg : nullptr);
  return out;
}
namespace {
struct Site {
  int atom;
  Eigen::Vector3d direction;
};

// Where a proton can go: along the lone pair (N, O, S, P) or perpendicular to
// the plane of a pi system (C, and a planar N whose pair is part of it). A
// full valence, or no neighbour to point away from, gives no site.
std::vector<Site> findSites(const Molecule& m, const Graph& g) {
  std::vector<Site> sites;
  for (int a = 0; a < m.size(); ++a) {
    const int z = m.z[a], n = int(g.bonds[a].size());
    Eigen::Vector3d sum = Eigen::Vector3d::Zero();
    for (int b : g.bonds[a]) sum += (m.xyz.col(b) - m.xyz.col(a)).normalized();
    const double lean = n ? sum.norm() : 0;
    // A direction at right angles to the neighbours' plane, or to the one bond.
    const auto across = [&]() {
      Eigen::Vector3d v = Eigen::Vector3d::Zero();
      if (n >= 2) {
        const Eigen::Vector3d p = m.xyz.col(g.bonds[a][0]) - m.xyz.col(a), q = m.xyz.col(g.bonds[a][1]) - m.xyz.col(a);
        v = p.cross(q);
      }
      if (v.norm() < 1e-3) {
        const Eigen::Vector3d u = n ? Eigen::Vector3d(sum).normalized() : Eigen::Vector3d::UnitZ();
        v = u.cross(std::fabs(u.z()) < 0.9 ? Eigen::Vector3d::UnitZ() : Eigen::Vector3d::UnitX());
      }
      return Eigen::Vector3d(v.normalized());
    };
    if (z == 6) {
      if ((n == 3 && lean < 0.5) || (n == 2 && lean < 0.2)) sites.push_back({a, across()});
    } else if (z == 7 || z == 15) {
      if (n == 3) sites.push_back({a, lean > 0.5 ? Eigen::Vector3d(-sum.normalized()) : across()});
      else if (n == 2) sites.push_back({a, lean > 0.2 ? Eigen::Vector3d(-sum.normalized()) : across()});
    } else if (z == 8 || z == 16) {
      if (n == 3 && z == 16) sites.push_back({a, Eigen::Vector3d(-sum.normalized())});
      else if (n == 2) sites.push_back({a, lean > 0.2 ? Eigen::Vector3d(-sum.normalized()) : across()});
    }
    if ((z == 7 || z == 8 || z == 16 || z == 15) && n == 1) {
      // X-H at 125 degrees from the one bond, in no particular plane.
      const Eigen::Vector3d u = -sum.normalized();
      sites.push_back({a, Eigen::Vector3d(std::cos(55 * kDegree) * u + std::sin(55 * kDegree) * across())});
    }
  }
  return sites;
}

// The molecule with one more proton at each site (charge + 1, the proton last).
void protonStarts(const Molecule& base, const Graph& g, std::vector<Molecule>& starts, std::vector<int>& atoms) {
  const int n = base.size();
  // The proton starts at 1.0 angstrom, on the side that has room for it.
  for (const Site& s : findSites(base, g)) {
    Molecule m = base;
    m.charge += 1;
    m.z.push_back(1);
    m.xyz.conservativeResize(Eigen::NoChange, n + 1);
    for (double side : {1.0, -1.0}) {
      m.xyz.col(n) = base.xyz.col(s.atom) + side * s.direction / kBohrInAngstrom;
      double least = 99;
      for (int i = 0; i < n; ++i) if (i != s.atom) least = std::min(least, (m.xyz.col(i) - m.xyz.col(n)).norm() * kBohrInAngstrom);
      if (least > 1.2) break;
    }
    // A symmetric start would stay on a saddle point.
    for (Eigen::Index v = 0; v < m.xyz.size(); ++v) m.xyz.data()[v] += 0.01 * (((v * 7919) % 17) / 17.0 - 0.5);
    starts.push_back(m);
    atoms.push_back(s.atom);
  }
}

// Runs body(0..n-1) on the threads, reporting progress; the last error is rethrown.
void parallelLoop(std::ostream& os, const char* stage, int n, const std::function<void(int)>& body) {
  int done = 0;
  std::exception_ptr error;
#pragma omp parallel for schedule(dynamic)
  for (int i = 0; i < n; ++i) {
    std::exception_ptr mine;
    try { body(i); } catch (...) { mine = std::current_exception(); }
#pragma omp critical(ecce_conformer_progress)
    {
      ++done;
      if (mine) error = mine;
      os << "progress conformers stage=" << stage << " start=" << done << "/" << n << "\n";
      os.flush();
    }
  }
  if (error) std::rethrow_exception(error);
}

// Whether o is a structure already kept, by the symmetry of the molecule. A
// hydrogen atom on another, equal atom changes the atom numbers, so the bond
// lists never compare equal: the kinds are compared as multisets, and the match
// uses each structure's own graph, by rotation or by a mirror plane.
bool sameStructure(const Conformer& kept, const Eigen::Vector3d& keptConstants, const Graph& keptGraph,
                   const Optimised& o, const Eigen::Vector3d& constants, const Graph& g) {
  if (std::fabs(o.energy - kept.energy) * kKjPerHartree > 2 * kSameEnergy) return false;
  if (((constants - keptConstants).array().abs() > 0.03 * keptConstants.array()).any()) return false;
  std::vector<int> a = g.kind, b = keptGraph.kind;
  std::sort(a.begin(), a.end());
  std::sort(b.begin(), b.end());
  if (a != b) return false;
  for (bool mirror : {false, true}) {
    const double same = matchRmsd(kept.mol, o.mol, keptGraph, g, mirror);
    if (same >= 0 && same < kSameRmsd) return true;
  }
  return false;
}

}  // namespace

std::vector<Conformer> protonationSites(const Molecule& given, double window, const Optimiser& optimise,
                                        std::ostream& os) {
  const auto loop = [&](const char* stage, int n, const std::function<void(int)>& body) { parallelLoop(os, stage, n, body); };
#ifdef _OPENMP
  omp_set_max_active_levels(1);  // one thread per optimisation, as in the conformer search
#endif
  os << std::fixed;
  Optimised first;
  loop("structure", 1, [&](int) { first = optimise(given, true); });
  if (!std::isfinite(first.energy) || first.energy == 0) throw std::runtime_error("the optimisation of the molecule did not converge");
  const Graph g = bondGraph(first.mol);
  if (!(g == bondGraph(given)))
    os << "# The bonds changed when the given structure was optimised. The search uses the new ones.\n";
  const int n = first.mol.size();

  std::vector<Molecule> starts;
  std::vector<int> atoms;
  protonStarts(first.mol, g, starts, atoms);
  if (starts.empty()) throw std::runtime_error("no site for a proton: no nitrogen, oxygen, sulfur, phosphorus or pi system found");
  os << "protonation_candidates " << starts.size() << "\n";

  std::vector<Optimised> found(starts.size());
  loop("coarse", int(starts.size()), [&](int i) { found[i] = optimise(starts[i], true); });
  int failed = 0, changed = 0, high = 0, twice = 0;
  std::string change;
  const auto usable = [&](const Optimised& o, int atom) {
    if (!std::isfinite(o.energy) || o.energy == 0) { ++failed; return false; }
    // The bonds of the molecule and the one new X-H, nothing else.
    Graph want = g;
    want.bonds.push_back({atom});
    want.bonds[atom].push_back(n);
    const Graph now = bondGraph(o.mol);
    if (!(now == want)) {
      if (++changed == 1) change = bondChanges(o.mol, want, now);
      return false;
    }
    return true;
  };
  // The final optimisation of what the rough one kept (any window: the
  // rough energies are only good to a few kJ/mol).
  std::vector<int> keep;
  for (std::size_t i = 0; i < found.size(); ++i) if (usable(found[i], atoms[i])) keep.push_back(int(i));
  std::vector<Optimised> fine(keep.size());
  loop("tight", int(keep.size()), [&](int k) { fine[k] = optimise(found[keep[k]].mol, false); });
  // The counts go on: a start dropped by the rough optimisation never reaches
  // the tight one, and every candidate has to be accounted for.
  std::vector<std::pair<Optimised, int>> good;
  for (std::size_t k = 0; k < fine.size(); ++k) if (usable(fine[k], atoms[keep[k]])) good.emplace_back(fine[k], atoms[keep[k]]);
  if (good.empty()) throw std::runtime_error("no protonated structure kept the bonds of the molecule" +
                                             (change.empty() ? std::string(": none of the optimisations converged") : ": " + change));
  std::stable_sort(good.begin(), good.end(), [](const auto& x, const auto& y) { return x.first.energy < y.first.energy; });

  std::vector<Conformer> out;
  std::vector<Eigen::Vector3d> constants;
  std::vector<Graph> graphs;
  std::vector<std::vector<int>> equal;  // of each kept site, it and the atoms the symmetry makes equal to it
  for (const auto& [o, atom] : good) {
    if ((o.energy - good[0].first.energy) * kKjPerHartree > window) { ++high; continue; }
    const Eigen::Vector3d b = rotationalConstants(o.mol);
    const Graph gi = bondGraph(o.mol);
    int known = -1;
    for (std::size_t k = 0; k < out.size() && known < 0; ++k)
      if (sameStructure(out[k], constants[k], graphs[k], o, b, gi)) known = int(k);
    if (known >= 0) { ++twice; equal[known].push_back(atom); continue; }
    Conformer c;
    c.mol = o.mol;
    c.energy = o.energy;
    c.site = atom;
    out.push_back(c);
    constants.push_back(b);
    graphs.push_back(gi);
    equal.push_back({atom});
  }
  double sum = 0;
  for (Conformer& c : out) {
    c.population = std::exp(-(c.energy - out[0].energy) * kKcalPerHartree / (0.0019872043 * 298.15));
    sum += c.population;
  }
  for (Conformer& c : out) c.population /= sum;
  os << "conformer_duplicates " << twice << "\nconformer_above_window " << high << "\nconformer_bonds_changed "
     << changed << "\nconformer_not_converged " << failed << "\nconformers_found " << out.size() << "\n";
  os << "begin protonation_sites  # rank atom symbol equal_atoms (the atom that took the proton; all atoms the symmetry makes equal sites)\n";
  for (std::size_t k = 0; k < out.size(); ++k) {
    std::sort(equal[k].begin(), equal[k].end());
    os << k + 1 << " " << out[k].site + 1 << " " << qm::element_symbol(out[k].mol.z[out[k].site]) << " ";
    for (std::size_t e = 0; e < equal[k].size(); ++e) os << (e ? "," : "") << equal[k][e] + 1;
    os << "\n";
  }
  os << "end protonation_sites\n";
  writeConformers(os, out);
  return out;
}
namespace {
// The bonds between the heavy atoms, and how many hydrogen atoms each carries
// (-1 if a hydrogen atom has not exactly one neighbour, which is no tautomer).
bool heavyFrame(const Molecule& m, const Graph& g, std::vector<std::vector<int>>& heavy, std::vector<int>& hydrogens) {
  const int n = m.size();
  heavy.assign(n, {});
  hydrogens.assign(n, 0);
  bool ok = true;
  for (int i = 0; i < n; ++i) {
    if (m.z[i] == 1) {
      if (g.bonds[i].size() != 1 || m.z[g.bonds[i][0]] == 1) ok = false;
      else ++hydrogens[g.bonds[i][0]];
    } else {
      for (int j : g.bonds[i]) if (m.z[j] != 1) heavy[i].push_back(j);
    }
  }
  return ok;
}
}  // namespace

std::vector<Conformer> tautomers(const Molecule& given, double window, const Optimiser& optimise, std::ostream& os) {
  const auto loop = [&](const char* stage, int n, const std::function<void(int)>& body) { parallelLoop(os, stage, n, body); };
#ifdef _OPENMP
  omp_set_max_active_levels(1);  // one thread per optimisation, as in the conformer search
#endif
  os << std::fixed;
  Optimised first;
  loop("structure", 1, [&](int) { first = optimise(given, true); });
  if (!std::isfinite(first.energy) || first.energy == 0) throw std::runtime_error("the optimisation of the molecule did not converge");
  const Graph g = bondGraph(first.mol);
  if (!(g == bondGraph(given)))
    os << "# The bonds changed when the given structure was optimised. The search uses the new ones.\n";
  const int n = first.mol.size();
  std::vector<std::vector<int>> heavy0;
  std::vector<int> hydrogens0;
  heavyFrame(first.mol, g, heavy0, hydrogens0);

  // Step 1: a proton on every site, as in the protonation search.
  std::vector<Molecule> starts;
  std::vector<int> atoms;
  protonStarts(first.mol, g, starts, atoms);
  os << "tautomer_protonations " << starts.size() << "\n";
  std::vector<Optimised> cation(starts.size());
  loop("protonate", int(starts.size()), [&](int i) { cation[i] = optimise(starts[i], true); });

  // Step 2: take a hydrogen atom off an N, O or S of each cation, the proton
  // that was added or one that was there. The one that goes leaves its place
  // to the new proton, so the atoms keep their order.
  std::vector<Molecule> candidates{first.mol};
  for (std::size_t i = 0; i < cation.size(); ++i) {
    if (!std::isfinite(cation[i].energy) || cation[i].energy == 0) continue;
    const Molecule& p = cation[i].mol;
    Graph want = g;
    want.bonds.push_back({atoms[i]});
    want.bonds[atoms[i]].push_back(n);
    if (!(bondGraph(p) == want)) continue;
    for (int h = 0; h < n; ++h) {
      if (p.z[h] != 1) continue;
      if (want.bonds[h].size() != 1) continue;
      const int host = want.bonds[h][0];
      if (p.z[host] != 7 && p.z[host] != 8 && p.z[host] != 16) continue;
      Molecule m = p;
      m.charge -= 1;
      m.xyz.col(h) = p.xyz.col(n);
      m.z.pop_back();
      m.xyz.conservativeResize(Eigen::NoChange, n);
      for (Eigen::Index v = 0; v < m.xyz.size(); ++v) m.xyz.data()[v] += 0.01 * (((v * 7919) % 17) / 17.0 - 0.5);
      candidates.push_back(m);
    }
  }
  os << "tautomer_candidates " << candidates.size() << "\n";

  int failed = 0, changed = 0, same = 0, high = 0, twice = 0;
  std::string change;
  const auto usable = [&](const Optimised& o, bool parent) {
    if (!std::isfinite(o.energy) || o.energy == 0) { ++failed; return false; }
    std::vector<std::vector<int>> heavy;
    std::vector<int> hydrogens;
    const Graph now = bondGraph(o.mol);
    if (!heavyFrame(o.mol, now, heavy, hydrogens) || heavy != heavy0) {
      if (++changed == 1) change = "the heavy atoms or a hydrogen atom changed their bonds";
      return false;
    }
    if (!parent && hydrogens == hydrogens0) { ++same; return false; }  // no hydrogen atom has moved
    return true;
  };
  std::vector<Optimised> coarse(candidates.size());
  loop("coarse", int(candidates.size()), [&](int i) { coarse[i] = candidates[i].size() ? optimise(candidates[i], true) : Optimised(); });
  std::vector<int> keep;
  for (std::size_t i = 0; i < coarse.size(); ++i) if (usable(coarse[i], i == 0)) keep.push_back(int(i));
  std::vector<Optimised> fine(keep.size());
  loop("tight", int(keep.size()), [&](int k) { fine[k] = optimise(coarse[keep[k]].mol, false); });
  // The counts go on, as for protonation sites.
  std::vector<std::pair<Optimised, bool>> good;
  for (std::size_t k = 0; k < fine.size(); ++k) if (usable(fine[k], keep[k] == 0)) good.emplace_back(fine[k], keep[k] == 0);
  if (good.empty()) throw std::runtime_error("no tautomer kept the heavy-atom bonds of the molecule" +
                                             (change.empty() ? std::string(": none of the optimisations converged") : ": " + change));
  std::stable_sort(good.begin(), good.end(), [](const auto& x, const auto& y) { return x.first.energy < y.first.energy; });

  std::vector<Conformer> out;
  std::vector<Eigen::Vector3d> constants;
  std::vector<Graph> graphs;
  for (const auto& [o, parent] : good) {
    if ((o.energy - good[0].first.energy) * kKjPerHartree > window) { ++high; continue; }
    const Eigen::Vector3d b = rotationalConstants(o.mol);
    const Graph gi = bondGraph(o.mol);
    int known = -1;
    for (std::size_t k = 0; k < out.size() && known < 0; ++k)
      if (sameStructure(out[k], constants[k], graphs[k], o, b, gi)) known = int(k);
    if (known >= 0) {
      ++twice;
      // A hydrogen atom that moved to a symmetric place gives the given form again.
      if (parent) out[known].site = out[known].source = -1;
      continue;
    }
    Conformer c;
    c.mol = o.mol;
    c.energy = o.energy;
    if (!parent) {
      std::vector<std::vector<int>> heavy;
      std::vector<int> hydrogens;
      heavyFrame(o.mol, gi, heavy, hydrogens);
      for (int a = 0; a < n; ++a) {
        if (hydrogens[a] < hydrogens0[a] && c.source < 0) c.source = a;
        if (hydrogens[a] > hydrogens0[a] && c.site < 0) c.site = a;
      }
    }
    out.push_back(c);
    constants.push_back(b);
    graphs.push_back(gi);
  }
  double sum = 0;
  for (Conformer& c : out) {
    c.population = std::exp(-(c.energy - out[0].energy) * kKcalPerHartree / (0.0019872043 * 298.15));
    sum += c.population;
  }
  for (Conformer& c : out) c.population /= sum;
  os << "conformer_duplicates " << twice << "\nconformer_above_window " << high << "\nconformer_bonds_changed "
     << changed << "\nconformer_not_converged " << failed << "\ntautomer_unmoved " << same << "\nconformers_found " << out.size() << "\n";
  os << "begin tautomers  # rank from_atom to_atom from_symbol to_symbol (the hydrogen atom that moved; 0 for the given form)\n";
  for (std::size_t k = 0; k < out.size(); ++k) {
    const Conformer& c = out[k];
    if (c.site < 0 || c.source < 0) os << k + 1 << " 0 0 - -\n";
    else os << k + 1 << " " << c.source + 1 << " " << c.site + 1 << " " << qm::element_symbol(c.mol.z[c.source]) << " "
            << qm::element_symbol(c.mol.z[c.site]) << "\n";
  }
  os << "end tautomers\n";
  writeConformers(os, out);
  return out;
}
}  // namespace eccextb
