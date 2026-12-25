#include "symmetry_cpp.h"

#include <cmath>
#include <limits>

namespace ecce_symmetry {
namespace {
bool closeCoordinate(const Point& a, const Point& b, double tolerance) {
  return std::abs(a[0] - b[0]) <= tolerance &&
         std::abs(a[1] - b[1]) <= tolerance &&
         std::abs(a[2] - b[2]) <= tolerance;
}

Point transformPoint(const Matrix& matrix, const Point& p) {
  Point result{{0.0, 0.0, 0.0}};
  for (int row = 0; row < 3; ++row)
    for (int col = 0; col < 3; ++col)
      result[row] += matrix[row][col] * p[col];
  return result;
}

void wrap(Point& p, int systemType) {
  const int dimensions = systemType == 3 ? 3 : systemType == 2 ? 2 : 0;
  for (int axis = 0; axis < dimensions; ++axis) {
    p[axis] -= std::floor(p[axis]);
    if (std::abs(p[axis]) < 1e-10 || std::abs(p[axis] - 1.0) < 1e-10)
      p[axis] = 0.0;
  }
  if (systemType == 1) {
    p[2] -= std::floor(p[2]);
    if (std::abs(p[2]) < 1e-10 || std::abs(p[2] - 1.0) < 1e-10) p[2] = 0.0;
  }
}

bool samePeriodic(const Point& a, const Point& b, double tolerance,
                  int systemType, const Point& cellLengths) {
  const int dimensions = systemType == 3 ? 3 : systemType == 2 ? 2 : 0;
  for (int axis = 0; axis < dimensions; ++axis) {
    double delta = a[axis] - b[axis];
    delta -= std::round(delta);
    const double axisTolerance = cellLengths[axis] > 0.0
        ? tolerance / cellLengths[axis] : tolerance;
    if (std::abs(delta) > axisTolerance) return false;
  }
  const double zTolerance = cellLengths[2] > 0.0
      ? tolerance / cellLengths[2] : tolerance;
  if (systemType == 2) return std::abs(a[2] - b[2]) <= zTolerance;
  const double xTolerance = cellLengths[0] > 0.0 ? tolerance / cellLengths[0] : tolerance;
  const double yTolerance = cellLengths[1] > 0.0 ? tolerance / cellLengths[1] : tolerance;
  if (systemType == 1)
    return std::abs(a[0] - b[0]) <= xTolerance &&
           std::abs(a[1] - b[1]) <= yTolerance &&
           std::abs((a[2] - b[2]) - std::round(a[2] - b[2])) <= zTolerance;
  return true;
}
} // namespace

// The rule of findfrag.f: keep the atom nearest the origin, strike out its
// images of the same tag, then keep the atom nearest any kept one, and so on.
// Equivalent atoms are equally near but for the last digit, so which one is
// kept follows the rounding and the order of the comparisons: distances are
// compared as square roots, a tie goes to the atom kept first and then to the
// first in the list, and an image must be nearer than the tolerance, not at it.
std::vector<Atom> findIrreducible(const std::vector<Atom>& atoms,
                                  const std::vector<Matrix>& operations,
                                  double tolerance,
                                  std::vector<int>* originalOrder) {
  std::vector<Atom> result;
  if (originalOrder) originalOrder->clear();
  const std::size_t count = atoms.size();
  if (count == 0) return result;
  const double infinity = std::numeric_limits<double>::infinity();
  std::vector<char> used(count, 0);
  // Distance to the nearest kept atom, and which of them that is.
  std::vector<double> nearest(count, infinity);
  std::vector<std::size_t> neighbour(count, 0);
  std::size_t chosen = 0;
  double best = infinity;
  for (std::size_t i = 0; i < count; ++i) {
    const Point& p = atoms[i].xyz;
    const double r = std::sqrt(p[0]*p[0] + p[1]*p[1] + p[2]*p[2]);
    if (r < best) { chosen = i; best = r; }
  }
  std::vector<Point> images(operations.size());
  while (chosen < count) {
    const Atom& kept = atoms[chosen];
    used[chosen] = 1;
    result.push_back(kept);
    if (originalOrder) originalOrder->push_back(static_cast<int>(chosen + 1));
    for (std::size_t k = 0; k < operations.size(); ++k)
      images[k] = transformPoint(operations[k], kept.xyz);
    std::size_t next = count;
    for (std::size_t i = 0; i < count; ++i) {
      if (used[i]) continue;
      const Point& p = atoms[i].xyz;
      if (atoms[i].tag == kept.tag)
        for (const Point& image : images)
          if (std::abs(p[0] - image[0]) < tolerance &&
              std::abs(p[1] - image[1]) < tolerance &&
              std::abs(p[2] - image[2]) < tolerance) { used[i] = 1; break; }
      if (used[i]) continue;
      const double dx = p[0] - kept.xyz[0], dy = p[1] - kept.xyz[1],
                   dz = p[2] - kept.xyz[2];
      const double r = std::sqrt(dx*dx + dy*dy + dz*dz);
      if (r < nearest[i]) { nearest[i] = r; neighbour[i] = result.size(); }
      if (next == count || nearest[i] < nearest[next] ||
          (nearest[i] == nearest[next] && neighbour[i] < neighbour[next])) next = i;
    }
    chosen = next;
  }
  // Nothing left out: the original order, though not in originalOrder.
  if (result.size() == count) result = atoms;
  return result;
}

// Apply each non-identity operation to each input atom. The identity image is
// retained first; later images are filtered against earlier coordinates. For
// molecules, input atoms that are images of earlier ones are skipped, and
// originalOrder gets the 1-based places of the others (dosymops iasym_order).
std::vector<Atom> applyOperations(const std::vector<Atom>& input,
                                  const std::vector<Matrix>& operations,
                                  int systemType, double tolerance,
                                  const Point& cellLengths,
                                  std::vector<int>* originalOrder) {
  std::vector<Atom> atoms = input;
  for (Atom& atom : atoms) wrap(atom.xyz, systemType);
  std::vector<Atom> result;
  std::vector<int> order;
  for (std::size_t i = 0; i < atoms.size(); ++i) {
    if (systemType == 0) {
      bool duplicate = false;
      for (const Atom& old : result)
        // The sum, as dosymops.f; the images below are compared per axis.
        if (std::abs(atoms[i].xyz[0] - old.xyz[0]) + std::abs(atoms[i].xyz[1] - old.xyz[1]) +
            std::abs(atoms[i].xyz[2] - old.xyz[2]) <= 3 * tolerance) { duplicate = true; break; }
      if (duplicate) continue;
    }
    order.push_back(static_cast<int>(result.size() + 1));
    result.push_back(atoms[i]);
    std::vector<Point> images;
    for (const Matrix& op : operations) {
      Point p = transformPoint(op, atoms[i].xyz);
      wrap(p, systemType);
      bool duplicate = closeCoordinate(p, atoms[i].xyz, tolerance);
      for (const Point& previous : images)
        duplicate = duplicate || (systemType == 0
            ? closeCoordinate(p, previous, tolerance)
            : samePeriodic(p, previous, tolerance, systemType, cellLengths));
      if (!duplicate) images.push_back(p);
    }
    for (const Point& p : images) {
      Atom generated = atoms[i];
      generated.xyz = p;
      result.push_back(generated);
    }
  }
  if (originalOrder) *originalOrder = order;
  return result;
}

// Periodic counterpart applies the translation column of each Seitz operator
// in addition to its rotation matrix; the resulting fractional coordinates
// are wrapped into the unit cell before duplicate screening.
std::vector<Atom> applyOperations(const std::vector<Atom>& input,
                                  const std::vector<SeitzOperation>& operations,
                                  int systemType, double tolerance,
                                  const Point& cellLengths,
                                  std::vector<int>* originalOrder) {
  std::vector<Atom> atoms = input;
  for (Atom& atom : atoms) wrap(atom.xyz, systemType);
  std::vector<Atom> result;
  for (const Atom& atom : atoms) {
    result.push_back(atom);
    std::vector<Point> images;
    for (const SeitzOperation& operation : operations) {
      Point image = transformPoint(operation.rotation, atom.xyz);
      for (int axis = 0; axis < 3; ++axis) image[axis] += operation.translation[axis];
      // dosymops normalizes line-group input coordinates but historically
      // leaves generated z coordinates unwrapped; genmollat's final duplicate
      // scan handles periodic z differences separately.
      if (systemType != 1) wrap(image, systemType);
      bool duplicate = closeCoordinate(image, atom.xyz, tolerance);
      for (const Point& old : images)
        duplicate = duplicate || closeCoordinate(image, old, tolerance);
      if (!duplicate) images.push_back(image);
    }
    for (const Point& image : images) {
      Atom generated = atom;
      generated.xyz = image;
      result.push_back(generated);
    }
  }
  if (originalOrder) {
    originalOrder->clear();
    for (const Atom& atom : input) {
      int found = 0;
      for (std::size_t i = 0; i < result.size(); ++i)
        if (samePeriodic(atom.xyz, result[i].xyz, tolerance, systemType, cellLengths)) {
          found = static_cast<int>(i + 1);
          break;
        }
      originalOrder->push_back(found);
    }
  }
  return result;
}
} // namespace ecce_symmetry
