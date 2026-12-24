// Point group and standard frame of a molecule: the C++ port of autosym.f.
//
// Input and output are those of the Fortran. The frame written back is the one
// the operations of symops, cleansym and genmol are in, so the steps below keep
// the Fortran's order, and even its order of summation: with equal moments of
// inertia the axes come from the iteration in diagonalize(), and the axis
// orders from sums compared with 100 thresholds.
//
//   origin   centre of mass, most common isotopes
//   axes     principal axes, right-handed; for equal moments:
//              two    y through the first atom off the unique axis
//              three  two- or fourfold axes from scaled pairs of like atoms
//   z        the axis of highest order, by a cyclic permutation
//   x, y     turned about z in steps of half a degree to a perpendicular
//            twofold axis, then by a fixed angle that depends on the group
//
// The atoms are moved as a rigid body and keep their order; nothing is
// symmetrised, that is cleansym's work.
//
// The Fortran does not check its answer. Here a group whose operations do not
// map the molecule onto itself is replaced, and C1 for three equal moments is
// taken only if no cubic group holds, see heldGroup(). A larger group that holds
// replaces a smaller one, see searchLarger().

#include "symmetry_cpp.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

using Vec = std::array<double, 3>;
using Matrix = std::array<Vec, 3>;  // [row][column]; axes are the columns
using Points = std::vector<Vec>;

constexpr std::size_t maxAtoms = 2000;
constexpr int maxOrder = 24;
const double pi = 4.0 * std::atan(1.0);

double atomicMass(int z) {
  // HND_MOLAMS uses these particular isotope masses.  They are copied in
  // atomic-number order so the C++ center of mass follows autosym.f exactly;
  // zero has zero mass and elements above 103 are rejected by the caller.
  static const double mass[] = {
      0.0, 1.007825, 4.002600, 7.016000, 9.012180, 11.009310, 12.000000,
      14.003070, 15.994910, 18.998400, 19.992440, 22.989800, 23.985040,
      26.981530, 27.976930, 30.973760, 31.972070, 34.968850, 39.948000,
      38.963710, 39.962590, 44.955920, 47.900000, 50.944000, 51.940500,
      54.938100, 55.934900, 58.933200, 57.935300, 62.929800, 63.929100,
      68.925700, 73.921900, 74.921600, 79.916500, 78.918300, 83.911500,
      84.911700, 87.905600, 89.905400, 89.904300, 92.906000, 97.905500,
      97.000000, 101.903700, 102.904800, 105.903200, 106.904100,
      113.903600, 114.904100, 119.902200, 120.903800, 129.906700,
      126.904400, 131.904200, 132.905400, 137.905200, 138.906300,
      139.905400, 140.907600, 141.907700, 144.912700, 151.919700,
      152.921200, 157.924100, 158.925300, 163.929200, 164.930300,
      165.930300, 168.934200, 173.938900, 174.940800, 179.946500,
      180.948000, 183.950900, 186.955700, 191.961500, 192.962900,
      194.964800, 196.966500, 201.970600, 204.974400, 207.976600,
      208.980400, 208.982400, 209.987100, 222.017600, 223.019700,
      226.025400, 227.027800, 232.038100, 231.035900, 238.050800,
      237.048200, 244.064200, 243.061400, 247.070300, 247.070300,
      251.079600, 252.082900, 257.075100, 258.098600, 259.100900,
      260.105300, 0.0, 0.0};
  if (z < 0 || z > 103) throw std::runtime_error("unsupported atomic number");
  return mass[z];
}

double determinant(const Matrix& m) {
  return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) -
         m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
         m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
}

// HND_GIVDIA for a 3x3 matrix: one Householder step, then QL iterations, the
// values ascending. A library routine would return other vectors for equal
// values, and so another frame.
void diagonalize(Matrix a, Matrix& vec, Vec& eig) {
  const double converged = 1.0e-22;
  Vec gamma{}, beta{}, betasq{};

  gamma[0] = a[0][0];
  double b = a[1][0];
  double s = 0.0 + a[2][0] * a[2][0];
  a[1][0] = 0.0;
  if (s > 0.0) {
    s = s + b * b;
    const double sign = b >= 0.0 ? 1.0 : -1.0;
    const double root = std::sqrt(s);
    double d = sign / (root + root);
    std::array<double, 2> w{}, p{}, q{};
    w[0] = std::sqrt(0.5 + b * d);
    a[1][0] = w[0];
    d = d / w[0];
    b = -sign * root;
    w[1] = d * a[2][0];
    a[2][0] = w[1];
    double wtaw = 0.0;
    p[0] = a[1][1] * w[0] + a[2][1] * w[1];
    wtaw = wtaw + p[0] * w[0];
    p[1] = a[2][1] * w[0] + a[2][2] * w[1];
    wtaw = wtaw + p[1] * w[1];
    for (int i = 0; i < 2; ++i) q[i] = p[i] - wtaw * w[i];
    for (int j = 0; j < 2; ++j)
      for (int i = j; i < 2; ++i)
        a[i + 1][j + 1] = a[i + 1][j + 1] - 2.0 * (w[i] * q[j] + w[j] * q[i]);
  }
  beta[0] = b;
  betasq[0] = b * b;
  gamma[1] = a[1][1];
  beta[1] = a[2][1];
  betasq[1] = a[2][1] * a[2][1];
  gamma[2] = a[2][2];

  vec = {{{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}}};
  double sum = 0.0;
  int pass = 1;
  int m = 2;  // index of the value being separated
  while (true) {
    beta[m] = 0.0;
    betasq[m] = 0.0;
    if (--m < 0) break;
    while (betasq[m] > converged) {
      const double a2 = gamma[m + 1];
      double r2 = 0.5 * a2;
      double r1 = 0.5 * gamma[m];
      const double r12 = r1 + r2;
      double dif = r1 - r2;
      const double temp = std::sqrt(dif * dif + betasq[m]);
      r1 = r12 + temp;
      r2 = r12 - temp;
      dif = std::fabs(a2 - r1) - std::fabs(a2 - r2);
      const double shift = dif < 0.0 ? r1 : r2;

      sum = sum + shift;
      double cosa = 1.0;
      double g = gamma[0] - shift;
      double pp = g;
      double ppbs = pp * pp + betasq[0];
      double ppbr = std::sqrt(ppbs);
      for (int j = 0; j <= m; ++j) {
        const double cosap = cosa;
        double sina = 0.0, sina2 = 0.0;
        cosa = 1.0;
        if (ppbs != 0.0) {
          sina = beta[j] / ppbr;
          sina2 = betasq[j] / ppbs;
          cosa = pp / ppbr;
          const int rows = std::min(j + 1 + pass, 3);
          for (int i = 0; i < rows; ++i) {
            const double t = cosa * vec[i][j] + sina * vec[i][j + 1];
            vec[i][j + 1] = -sina * vec[i][j] + cosa * vec[i][j + 1];
            vec[i][j] = t;
          }
        }
        const double dia = gamma[j + 1] - shift;
        const double u = sina2 * (g + dia);
        gamma[j] = g + u;
        g = dia - u;
        pp = dia * cosa - sina * cosap * beta[j];
        if (j == m) {
          beta[j] = sina * pp;
          betasq[j] = sina2 * pp * pp;
        } else {
          ppbs = pp * pp + betasq[j + 1];
          ppbr = std::sqrt(ppbs);
          beta[j] = sina * ppbr;
          betasq[j] = sina2 * ppbs;
        }
      }
      gamma[m + 1] = g;
      ++pass;
    }
    eig[m + 1] = gamma[m + 1] + sum;
  }
  eig[0] = gamma[0] + sum;

  for (int last = 2; last > 0; --last)
    for (int j = 0; j < last; ++j)
      if (eig[j] > eig[j + 1]) {
        std::swap(eig[j], eig[j + 1]);
        for (Vec& row : vec) std::swap(row[j], row[j + 1]);
      }

  for (int n = 0; n < 3; ++n) {
    double t = 0.0;
    for (int i = 1; i < 3; ++i) t = t + vec[i][n] * a[i][0];
    t = t + t;
    for (int i = 1; i < 3; ++i) vec[i][n] = vec[i][n] - t * a[i][0];
  }
}

// HND_MOLINR: centres the atoms and returns the inertia tensor.
Matrix inertia(const std::vector<int>& z, const Points& atoms, Points& centred) {
  Vec centre{};
  Matrix a{};
  double total = 0.0;
  for (std::size_t n = 0; n < atoms.size(); ++n) {
    const double mass = atomicMass(z[n]);
    total = total + mass;
    for (int i = 0; i < 3; ++i) centre[i] = centre[i] + mass * atoms[n][i];
  }
  for (double& value : centre) value = value / total;
  centred.resize(atoms.size());
  for (std::size_t n = 0; n < atoms.size(); ++n) {
    for (int i = 0; i < 3; ++i) centred[n][i] = atoms[n][i] - centre[i];
    const double mass = atomicMass(z[n]);
    const double x = centred[n][0], y = centred[n][1], w = centred[n][2];
    a[0][0] = a[0][0] + mass * (y * y + w * w);
    a[1][0] = a[1][0] - mass * x * y;
    a[2][0] = a[2][0] - mass * x * w;
    a[1][1] = a[1][1] + mass * (x * x + w * w);
    a[2][1] = a[2][1] - mass * y * w;
    a[2][2] = a[2][2] + mass * (x * x + y * y);
  }
  a[0][1] = a[1][0];
  a[0][2] = a[2][0];
  a[1][2] = a[2][1];
  return a;
}

// HND_MOLAXS: right-handed principal axes, the largest moment first.
void principalAxes(const Matrix& tensor, Matrix& axes, Vec& moments) {
  Matrix negative = tensor;
  for (Vec& row : negative)
    for (double& value : row) value = -value;
  diagonalize(negative, axes, moments);
  for (double& value : moments) value = -value;
  if (determinant(axes) > 0.0) return;

  const double equal = 1.0e-10;
  for (int j = 0; j < 2; ++j)
    if (!(std::fabs(moments[j] - moments[j + 1]) > equal)) {
      std::swap(moments[j], moments[j + 1]);
      for (Vec& row : axes) std::swap(row[j], row[j + 1]);
      return;
    }
  for (Vec& row : axes) row[2] = -row[2];
}

Points inAxes(const Points& atoms, const Matrix& axes) {
  Points out(atoms.size());
  for (std::size_t n = 0; n < atoms.size(); ++n)
    for (int j = 0; j < 3; ++j) {
      double sum = 0.0;
      for (int i = 0; i < 3; ++i) sum = sum + atoms[n][i] * axes[i][j];
      out[n][j] = sum;
    }
  return out;
}

bool within(double a, double b, double c, double threshold) {
  return std::fabs(a) < threshold && std::fabs(b) < threshold &&
         std::fabs(c) < threshold;
}

// Whether every atom has a partner (of the same element, if z is given) for
// which match(atom, partner) holds.
template <class Match>
bool everyAtom(const Points& atoms, const std::vector<int>* z, Match match) {
  for (std::size_t i = 0; i < atoms.size(); ++i) {
    bool found = false;
    for (std::size_t j = 0; j < atoms.size() && !found; ++j)
      found = (!z || (*z)[i] == (*z)[j]) && match(atoms[i], atoms[j]);
    if (!found) return false;
  }
  return true;
}

// Inversion and mirror planes: atom + sign * partner is zero on each axis.
bool hasReflection(const Points& atoms, const std::vector<int>& z,
                   const Vec& sign, double threshold) {
  return everyAtom(atoms, &z, [&](const Vec& a, const Vec& b) {
    return within(a[0] + sign[0] * b[0], a[1] + sign[1] * b[1],
                  a[2] + sign[2] * b[2], threshold);
  });
}

// Rotation by theta about a coordinate axis, for sign +1 followed by the
// reflection in the plane across it.
bool hasRotation(const Points& atoms, const std::vector<int>& z, int axis,
                 double theta, double sign, double threshold) {
  const int i = (axis + 1) % 3, j = (axis + 2) % 3;
  const double cosine = std::cos(theta), sine = std::sin(theta);
  return everyAtom(atoms, &z, [&](const Vec& a, const Vec& b) {
    const double u = a[i] * cosine - a[j] * sine - b[i];
    const double v = a[j] * cosine + a[i] * sine - b[j];
    return std::sqrt(u * u + v * v) < threshold &&
           std::fabs(a[axis] + sign * b[axis]) < threshold;
  });
}

void rotateAboutZ(double theta, Points& atoms) {
  const double cosine = std::cos(theta), sine = std::sin(theta);
  for (Vec& atom : atoms) {
    const double x = atom[0];
    atom[0] = cosine * atom[0] - sine * atom[1];
    atom[1] = sine * x + cosine * atom[1];
  }
}

struct Cubic {
  bool oh = false, th = false, td = false, t = false, o = false;
};

// Axes of a molecule with three equal moments. Moving a pair of like atoms
// outwards by 1 % splits the moments, and the axes of the split tensor are
// tried as symmetry axes; the first two that pass are x and y.
bool cubicAxes(const std::vector<int>& z, const Points& centred,
               double threshold, Matrix& axes, Cubic& group) {
  const std::size_t count = centred.size();
  const bool inversion =
      hasReflection(centred, z, {1.0, 1.0, 1.0}, threshold);

  const auto distance = [&](std::size_t n) {
    const Vec& a = centred[n];
    return std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
  };
  // shell[n]: the first atom of the shell of like atoms; none for the centre.
  const std::size_t none = count;
  std::vector<std::size_t> shell(count);
  for (std::size_t i = 0; i < count; ++i) shell[i] = i;
  for (std::size_t i = 0; i < count; ++i) {
    if (shell[i] != i) continue;
    if (!(distance(i) > threshold)) {
      shell[i] = none;
      continue;
    }
    for (std::size_t j = 0; j < count; ++j)
      if (j != i && z[j] == z[i] &&
          std::fabs(distance(j) - distance(i)) < threshold)
        shell[j] = i;
  }

  Matrix found{};
  int number = 0;
  for (std::size_t i = 0; i < count && number < 2; ++i) {
    if (shell[i] != i) continue;
    for (std::size_t j = 0; j < count && number < 2; ++j) {
      if (j == i || shell[j] != i) continue;
      Points moved = centred, scratch;
      for (int k = 0; k < 3; ++k) {
        moved[i][k] = centred[i][k] * 1.01;
        moved[j][k] = centred[j][k] * 1.01;
      }
      Vec moments{};
      principalAxes(inertia(z, moved, scratch), axes, moments);
      const Points turned = inAxes(centred, axes);

      std::array<bool, 3> c2{}, c4{}, s4{};
      for (int a = 0; a < 3; ++a) {
        const int b = (a + 1) % 3, c = (a + 2) % 3;
        c2[a] = everyAtom(turned, nullptr, [&](const Vec& p, const Vec& q) {
          return within(p[a] - q[a], p[b] + q[b], p[c] + q[c], threshold);
        });
        c4[a] = everyAtom(turned, nullptr, [&](const Vec& p, const Vec& q) {
          return within(p[a] - q[a], p[b] - q[c], p[c] + q[b], threshold);
        });
        s4[a] = everyAtom(turned, nullptr, [&](const Vec& p, const Vec& q) {
          return within(p[a] + q[a], p[b] - q[c], p[c] + q[b], threshold);
        });
      }
      const bool anyC4 = c4[0] || c4[1] || c4[2];
      const bool anyS4 = s4[0] || s4[1] || s4[2];
      if (inversion) {
        group.oh = anyC4;
        group.th = !anyC4;
      } else {
        group.td = anyS4;
        group.o = anyC4;
        group.t = !anyS4 && !anyC4;
      }
      for (int a = 0; a < 3; ++a) {
        if (inversion) {
          if (!c2[a] || (group.oh && !c4[a])) continue;
          bool known = false;
          for (int k = 0; k < 3; ++k) {
            double difference = 0.0;
            for (int row = 0; row < 3; ++row)
              difference += std::fabs(axes[row][a] - found[row][k]);
            known = known || difference < 1.0e-2;
          }
          if (known || number == 3) continue;
        } else if (!(c2[a] && ((group.o && c4[a]) || (group.td && s4[a]) ||
                               group.t))) {
          continue;
        }
        if (number < 3)
          for (int row = 0; row < 3; ++row) found[row][number] = axes[row][a];
        ++number;
      }
    }
  }

  for (int k = 0; k < 2; ++k)
    for (int row = 0; row < 3; ++row) axes[row][k] = found[row][k];
  axes[0][2] = axes[1][0] * axes[2][1] - axes[1][1] * axes[2][0];
  axes[1][2] = axes[2][0] * axes[0][1] - axes[2][1] * axes[0][0];
  axes[2][2] = axes[0][0] * axes[1][1] - axes[0][1] * axes[1][0];
  return !(std::fabs(determinant(axes) - 1.0) > 1.0e-2);
}

// Two equal moments: y goes through the first atom off the unique axis, whose
// index is returned.
int symmetricTopAxes(const Points& centred, const Vec& moments,
                      double threshold, Matrix& axes) {
  // The Fortran has no axis if the moments differ by more than a threshold
  // below 1e-4; the closer pair decides then.
  int unique = std::fabs(moments[1] - moments[0]) <=
                       std::fabs(moments[1] - moments[2]) ? 2 : 0;
  if (std::fabs(moments[1] - moments[0]) < threshold) unique = 2;
  if (std::fabs(moments[1] - moments[2]) < threshold) unique = 0;
  const int other = 2 - unique;
  const double small = 1.0e-5;

  for (const Vec& atom : centred) {
    const double r =
        std::sqrt(atom[0] * atom[0] + atom[1] * atom[1] + atom[2] * atom[2]);
    if (!(r > small)) continue;
    Vec d{{atom[0] / r, atom[1] / r, atom[2] / r}};
    const double along = d[0] * axes[0][unique] + d[1] * axes[1][unique] +
                         d[2] * axes[2][unique];
    for (int i = 0; i < 3; ++i) d[i] = d[i] - along * axes[i][unique];
    const double length = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!(length > small)) continue;
    for (int i = 0; i < 3; ++i) axes[i][1] = d[i] / length;
    for (int i = 0; i < 3; ++i) {
      const int j = (i + 1) % 3, k = (i + 2) % 3;
      const double value =
          axes[j][1] * axes[k][unique] - axes[j][unique] * axes[k][1];
      axes[i][other] = unique == 2 ? value : -value;
    }
    break;
  }
  return unique;
}

// The order of each axis: the first power n for which the sum of (u + iv)^n
// over the atoms does not vanish; 1 if that turns out to be no rotation.
std::array<int, 3> axisOrders(const Points& atoms, const std::vector<int>& z,
                              bool linear, double threshold,
                              std::array<bool, 3>& proper) {
  static const int plane[3][2] = {{1, 2}, {0, 2}, {0, 1}};
  std::array<int, 3> order{};
  for (int axis = 0; axis < 3; ++axis) {
    order[axis] = linear ? 4 : 1;
    for (int n = 1; n <= maxOrder; ++n) {
      double real = 0.0, imaginary = 0.0;
      for (const Vec& atom : atoms) {
        const double a = atom[plane[axis][0]], b = atom[plane[axis][1]];
        double x = a, y = b;
        for (int i = 2; i <= n; ++i) {
          const double t = x;
          x = a * t - b * y;
          y = b * t + a * y;
        }
        real = real + x;
        imaginary = imaginary + y;
      }
      if (std::sqrt(real * real + imaginary * imaginary) > 100.0 * threshold) {
        order[axis] = n;
        break;
      }
    }
    const double theta = 2.0 * pi / order[axis];
    proper[axis] = hasRotation(atoms, z, axis, theta, -1.0, threshold);
    if (!proper[axis] && !hasRotation(atoms, z, axis, theta, 1.0, threshold))
      order[axis] = 1;
  }
  return order;
}

struct Elements {
  bool mirrorYZ = false, mirrorZX = false, mirrorXY = false;
  bool c2x = false, c2y = false, inversion = false;
  bool anyProper = false, properZ = false;
  int order = 1;  // of the axis on z
};

// HND_MOLSMB. Orders above 9 have no digit, as in the Fortran.
std::string groupName(const Elements& e) {
  const int order = e.order;
  const auto named = [](char letter, int n, const char* suffix) {
    return std::string(1, letter) +
           (n >= 1 && n <= 10 ? std::to_string(n) : std::string(" ")) + suffix;
  };
  if (order == 1) {
    if (e.mirrorYZ || e.mirrorZX || e.mirrorXY) return "CS";
    return e.inversion ? "CI" : "C1";
  }
  const bool vertical = e.mirrorYZ || e.mirrorZX;
  if (e.c2x || e.c2y) {
    if (e.mirrorXY) return named('D', order, "H");
    if (vertical || !e.properZ) return named('D', order / 2, "D");
    return named('D', order, "");
  }
  if (vertical || e.mirrorXY || e.anyProper || order % 2 != 0)
    return named('C', order, e.mirrorXY ? "H" : vertical ? "V" : "");
  return order == 2 ? "CI" : named('S', order, "");
}

// The symmetry elements, with the atoms moved so that the axis of highest order
// is on z and a twofold axis across it, if one is found, on x or y.
Elements placeOnElements(const std::vector<int>& z, const Points& turned,
                         const std::array<int, 3>& order,
                         const std::array<bool, 3>& proper, double threshold,
                         Points& atoms) {
  int main = 0;
  if (order[2] > order[0] && order[2] > order[1]) main = 2;
  else if (order[1] > order[0] && order[1] > order[2]) main = 1;
  const std::array<int, 3> from{{(main + 1) % 3, (main + 2) % 3, main}};
  atoms.resize(turned.size());
  for (std::size_t n = 0; n < atoms.size(); ++n)
    for (int i = 0; i < 3; ++i) atoms[n][i] = turned[n][from[i]];

  Elements e;
  e.c2x = order[from[0]] % 2 == 0 && proper[from[0]];
  e.c2y = order[from[1]] % 2 == 0 && proper[from[1]];
  if (!e.c2x && !e.c2y && order[main] > 1) {
    const double full = 2.0 * pi / order[main];
    const double step = 0.5 * (2.0 * pi / 360.0);
    for (double theta = 0.0; theta <= full; theta = theta + step) {
      Points trial = atoms;
      rotateAboutZ(theta, trial);
      e.c2x = hasRotation(trial, z, 0, pi, -1.0, threshold);
      e.c2y = hasRotation(trial, z, 1, pi, -1.0, threshold);
      if (e.c2x || e.c2y) {
        atoms = trial;
        break;
      }
    }
  }

  e.inversion = hasReflection(atoms, z, {1.0, 1.0, 1.0}, threshold);
  e.mirrorYZ = hasReflection(atoms, z, {1.0, -1.0, -1.0}, threshold);
  e.mirrorZX = hasReflection(atoms, z, {-1.0, 1.0, -1.0}, threshold);
  e.mirrorXY = hasReflection(atoms, z, {-1.0, -1.0, 1.0}, threshold);
  // The only mirror plane of Cs is xy. The swap is a reflection: a chiral
  // arrangement cannot have a plane, so it changes no geometry.
  if (order[main] == 1 && (e.mirrorYZ || e.mirrorZX)) {
    const int axis = e.mirrorYZ ? 0 : 1;
    (e.mirrorYZ ? e.mirrorYZ : e.mirrorZX) = false;
    e.mirrorXY = true;
    for (Vec& atom : atoms) std::swap(atom[axis], atom[2]);
  }
  e.properZ = proper[main];
  e.anyProper = proper[0] || proper[1] || proper[2];
  e.order = order[main];
  return e;
}

// The group's name, with the atoms turned to where its tables have the twofold
// axes and planes.
std::string placeInTableFrame(const Elements& e, Points& atoms) {
  const std::string group = groupName(e);
  const std::string two = group.substr(0, 2);
  if (group == "C3V" || group == "C6V" || two == "D3" || two == "D6")
    rotateAboutZ(e.c2x || (!e.c2y && e.mirrorZX) ? pi / 4.0 : -pi / 4.0, atoms);
  else if ((group == "C5V" || group == "C7V" || group == "C9V") && e.mirrorYZ)
    rotateAboutZ(pi / 2.0, atoms);
  else if (group == "D4D")
    rotateAboutZ(pi / 8.0, atoms);
  else if ((two == "D5" || two == "D7" || two == "D9") && group.back() != 'D' && e.c2x)
    rotateAboutZ(pi / 2.0, atoms);
  else if ((group == "D5D" || group == "D7D" || group == "D9D") && e.c2y)
    rotateAboutZ(-pi / 2.0, atoms);
  return group;
}

// HND_AUTSYM and HND_MOLOPS: the group, with the atoms moved to its frame.
// noCubicAxes: three equal moments, but no axes were found; the group is C1.
std::string findGroup(const std::vector<int>& z, Points& atoms,
                      double threshold, bool& noCubicAxes) {
  noCubicAxes = false;
  Points centred;
  Matrix axes{};
  Vec moments{};
  principalAxes(inertia(z, atoms, centred), axes, moments);

  const double mean = (moments[0] + moments[1] + moments[2]) / 3.0;
  int zeros = 0;
  for (double& value : moments) {
    value = value / mean;
    if (std::fabs(value) < 1.0e-4) ++zeros;
  }
  const bool linear = zeros == 1;
  const bool equal01 = std::fabs(moments[1] - moments[0]) < 1.0e-4;
  const bool equal12 = std::fabs(moments[1] - moments[2]) < 1.0e-4;
  const bool cubic = equal01 && equal12;

  Cubic cubicGroup;
  if (cubic) {
    if (!cubicAxes(z, centred, threshold, axes, cubicGroup)) {
      atoms = centred;
      noCubicAxes = true;
      return "C1";
    }
  } else if (equal01 || equal12) {
    symmetricTopAxes(centred, moments, threshold, axes);
  }

  std::array<bool, 3> proper{};
  const Points turned = inAxes(centred, axes);
  const std::array<int, 3> order =
      axisOrders(turned, z, linear, threshold, proper);

  const Elements e =
      placeOnElements(z, turned, order, proper, threshold, atoms);
  if (cubic) {
    return cubicGroup.oh ? "OH" : cubicGroup.th ? "TH" : cubicGroup.td ? "TD"
           : cubicGroup.t ? "T" : cubicGroup.o ? "O" : "";
  }
  return placeInTableFrame(e, atoms);
}

// The atoms compare within the threshold on each axis, and products of such
// operations add up. In 46000 random molecules 17 answers fell between twice
// and five times the threshold; wrong axes give ten to a hundred times.
constexpr double allowedMismatch = 3.0;

// The highest first. findGroup gives an icosahedral molecule TH or T; the
// icosahedral groups are searched for in checkedGroup.
const std::vector<std::string> cubicGroups{"OH", "O", "TD", "TH", "T"};
const std::vector<std::string> icosahedralGroups{"IH", "I"};

// Whether the operation takes every atom to a like atom, its partner.
bool maps(const Matrix& operation, const std::vector<int>& z,
          const Points& atoms, double limit,
          std::vector<std::size_t>* partners = nullptr) {
  Points images(atoms.size(), Vec{});
  for (std::size_t n = 0; n < atoms.size(); ++n)
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j) images[n][i] += operation[i][j] * atoms[n][j];
  for (std::size_t n = 0; n < atoms.size(); ++n) {
    bool found = false;
    for (std::size_t m = 0; m < atoms.size() && !found; ++m) {
      const double x = images[n][0] - atoms[m][0],
                   y = images[n][1] - atoms[m][1],
                   w = images[n][2] - atoms[m][2];
      // Written so that the NaN of a molecule without extent passes.
      found = z[n] == z[m] && !(x * x + y * y + w * w > limit * limit);
      if (found && partners) partners->push_back(m);
    }
    if (!found) return false;
  }
  return true;
}

// Names without operations (D1D, an axis above C10) cannot be checked and pass.
bool groupHolds(const std::string& group, const std::vector<int>& z,
                const Points& atoms, double limit) {
  std::vector<Matrix> operations;
  if (!ecce_symmetry::anyGroupOperations(group, operations)) return true;
  return std::all_of(
      operations.begin(), operations.end(),
      [&](const Matrix& m) { return maps(m, z, atoms, limit); });
}

// Every twofold axis. It holds an atom of the shell or bisects two of them;
// one that does neither is across the shell and follows from two others.
std::vector<Vec> twofoldAxes(const std::vector<int>& z, const Points& centred,
                             double limit) {
  const auto length = [](const Vec& a) {
    return std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
  };
  std::vector<std::size_t> shell;
  for (std::size_t i = 0; i < centred.size(); ++i) {
    if (!(length(centred[i]) > limit)) continue;
    std::vector<std::size_t> like;
    for (std::size_t j = 0; j < centred.size(); ++j)
      if (z[i] == z[j] &&
          std::fabs(length(centred[i]) - length(centred[j])) < limit)
        like.push_back(j);
    if (shell.empty() || like.size() < shell.size()) shell = like;
  }

  std::vector<Vec> axes;
  const auto tryAxis = [&](Vec a) {
    const double r = length(a);
    if (!(r > limit)) return;
    for (double& value : a) value /= r;
    for (const Vec& b : axes)
      if (std::fabs(a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) > 0.9999) return;
    Matrix turn;
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j) turn[i][j] = 2.0 * a[i] * a[j] - (i == j);
    if (maps(turn, z, centred, limit)) axes.push_back(a);
  };
  for (std::size_t i = 0; i < shell.size(); ++i)
    for (std::size_t j = i; j < shell.size(); ++j) {
      const Vec &a = centred[shell[i]], &b = centred[shell[j]];
      tryAxis({{a[0] + b[0], a[1] + b[1], a[2] + b[2]}});
    }
  return axes;
}

// The highest cubic group that holds on two perpendicular twofold axes, with
// the atoms in its frame. If none does, "" and the atoms on two such axes, or
// only centred if there are none.
//
// For the icosahedral groups the table has a fivefold axis on z, so frames from
// two perpendicular twofold axes are turned to it, in both hands.
std::string searchCubic(const std::vector<int>& z, const Points& given,
                        Points& atoms, double limit,
                        const std::vector<std::string>& names = cubicGroups,
                        bool alsoTurned = false) {
  Points centred;
  inertia(z, given, centred);
  const std::vector<Vec> twofold = twofoldAxes(z, centred, limit);
  std::vector<Points> frames;
  for (std::size_t i = 0; i < twofold.size(); ++i)
    for (std::size_t j = i + 1; j < twofold.size(); ++j) {
      const Vec& a = twofold[i];
      Vec b = twofold[j];
      const double along = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
      if (std::fabs(along) > 0.05) continue;
      for (int k = 0; k < 3; ++k)
        b[k] = (b[k] - along * a[k]) / std::sqrt(1.0 - along * along);
      Matrix axes;
      for (int k = 0; k < 3; ++k) {
        const int l = (k + 1) % 3, m = (k + 2) % 3;
        axes[k] = {{a[k], b[k], a[l] * b[m] - a[m] * b[l]}};
      }
      frames.push_back(inAxes(centred, axes));
      if (alsoTurned) {
        // From axes that all are twofold to the table's frame: z on a fivefold
        // axis, (0, 1, phi) or, in the other hand, after the turn (1, 0, phi),
        // and y on a twofold axis across it.
        const double phi = 0.5 * (1.0 + std::sqrt(5.0)), n = std::hypot(1.0, phi);
        for (const bool swap : {false, true}) {
          Points frame = frames.back();
          if (swap) rotateAboutZ(0.5 * pi, frame);
          for (Vec& atom : frame) {
            const Vec old = atom;
            atom = {{(-phi * old[1] + old[2]) / n, old[0], (old[1] + phi * old[2]) / n}};
          }
          frames.push_back(frame);
          rotateAboutZ(pi / 5.0, frame);
          frames.push_back(frame);
        }
      }
    }
  for (const std::string& name : names)
    for (const Points& frame : frames)
      if (groupHolds(name, z, frame, limit)) {
        atoms = frame;
        return name;
      }
  atoms = frames.empty() ? centred : frames.front();
  return "";
}

// The number of operations in a named group. D1D is C2h with the twofold axis
// off z, a name that no table has, so it counts as less than C2H.
std::size_t groupSize(const std::string& group) {
  std::vector<Matrix> operations;
  if (group == "D1D") return 1;
  if (ecce_symmetry::anyGroupOperations(group, operations))
    return operations.size() + 1;
  int order = group.size() > 1 ? group[1] - '0' : 0;
  // No digit is an order above 10; the largest that matters is S12, in D6D.
  if (order < 1 || order > 9) order = 12;
  return order * (group[0] == 'D' ? 2 : 1) * (group.size() > 2 ? 2 : 1);
}

// The order of each axis, at most highest, tested on the atoms. The sums of
// axisOrders vanish or not by the size of the molecule, not by its symmetry.
std::array<int, 3> testedOrders(const Points& atoms, const std::vector<int>& z,
                                int highest, double threshold,
                                std::array<bool, 3>& proper) {
  std::array<int, 3> order{{1, 1, 1}};
  proper = {};
  for (int axis = 0; axis < 3; ++axis)
    for (int n = highest; n > 1; --n) {
      const double theta = 2.0 * pi / n;
      proper[axis] = hasRotation(atoms, z, axis, theta, -1.0, threshold);
      if (proper[axis] || hasRotation(atoms, z, axis, theta, 1.0, threshold)) {
        order[axis] = n;
        break;
      }
    }
  // Inversion alone looks like an axis S2 in every direction.
  bool rotation = false;
  for (int axis = 0; axis < 3; ++axis)
    rotation = rotation || proper[axis];
  for (int axis = 0; axis < 3; ++axis)
    if (rotation && order[axis] == 2 && !proper[axis]) order[axis] = 1;
  return order;
}

// Whether each operation also permutes the atoms with its own period. With a
// threshold that is large for the molecule every rotation by 45 degrees comes
// near an atom of a ring of seven, but after eight the atoms are not back.
bool permutes(const std::string& group, const std::vector<int>& z,
              const Points& atoms, double limit) {
  std::vector<Matrix> operations;
  ecce_symmetry::anyGroupOperations(group, operations);
  for (const Matrix& operation : operations) {
    std::vector<std::size_t> partners;
    if (!maps(operation, z, atoms, limit, &partners)) return false;
    std::vector<std::size_t> reached = partners;
    Matrix power = operation;
    // The trace is 3 for the identity only.
    while (power[0][0] + power[1][1] + power[2][2] < 3.0 - 1.0e-6) {
      Matrix next{};
      for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
          for (int k = 0; k < 3; ++k) next[i][j] += power[i][k] * operation[k][j];
      power = next;
      for (std::size_t& n : reached) n = partners[n];
    }
    for (std::size_t n = 0; n < reached.size(); ++n)
      if (reached[n] != n) return false;
  }
  return true;
}

// The turns about z that bring a twofold axis across it, and a mirror plane
// through it, to x or y; the smallest of each. Either takes an atom to one of
// its ring of equivalent atoms, so each bisects that atom and one of the ring.
std::vector<double> turnsToElements(const std::vector<int>& z,
                                    const Points& atoms, double limit) {
  const auto radius = [](const Vec& a) { return std::hypot(a[0], a[1]); };
  std::vector<std::size_t> ring;
  for (std::size_t i = 0; i < atoms.size(); ++i) {
    if (!(radius(atoms[i]) > limit)) continue;
    std::vector<std::size_t> like{i};
    for (std::size_t j = 0; j < atoms.size(); ++j)
      if (j != i && z[i] == z[j] &&
          std::fabs(radius(atoms[i]) - radius(atoms[j])) < limit &&
          std::fabs(std::fabs(atoms[i][2]) - std::fabs(atoms[j][2])) < limit)
        like.push_back(j);
    // The outer of two small rings gives the direction more exactly.
    if (ring.empty() || like.size() < ring.size() ||
        (like.size() == ring.size() &&
         radius(atoms[i]) > radius(atoms[ring[0]]) + limit))
      ring = like;
  }

  std::vector<double> turns;
  for (const double sign : {-1.0, 1.0}) {  // twofold axis, mirror plane
    double smallest = pi;
    for (const std::size_t j : ring) {
      const Vec &a = atoms[ring[0]], &b = atoms[j];
      if (!(std::fabs(a[2] - sign * b[2]) < limit)) continue;
      const double twice = std::atan2(a[1], a[0]) + std::atan2(b[1], b[0]);
      const double c = std::cos(twice), s = std::sin(twice);
      const Matrix element{{{c, s, 0.0}, {s, -c, 0.0}, {0.0, 0.0, sign}}};
      std::vector<std::size_t> partners;
      if (!maps(element, z, atoms, limit, &partners)) continue;
      // The direction from all pairs: one pair may be of two rings that differ
      // by less than the limit, and is then off by as much.
      double real = 0.0, imaginary = 0.0;
      for (std::size_t n = 0; n < atoms.size(); ++n) {
        const Vec &p = atoms[n], &q = atoms[partners[n]];
        real += p[0] * q[0] - p[1] * q[1];
        imaginary += p[0] * q[1] + p[1] * q[0];
      }
      double turn = std::fmod(-0.5 * std::atan2(imaginary, real), pi / 2.0);
      if (turn < -1.0e-9) turn += pi / 2.0;
      smallest = std::min(smallest, turn);
    }
    if (smallest < pi) turns.push_back(smallest);
  }
  return turns;
}

// The largest group of more than size operations that holds on the principal
// axes, with the atoms in its frame, or "". findGroup sees a vertical plane only
// if the first atom off the axis lies on or across it, and a twofold axis only
// near a step of half a degree; here both come from equivalent atoms.
std::string searchLarger(const std::vector<int>& z, const Points& given,
                         std::size_t size, Points& atoms, double threshold) {
  const double limit = allowedMismatch * threshold;
  Points centred;
  Matrix axes{};
  Vec moments{};
  principalAxes(inertia(z, given, centred), axes, moments);
  const double mean = (moments[0] + moments[1] + moments[2]) / 3.0;
  if (!(mean > 0.0)) return "";
  for (double& value : moments) value = value / mean;
  // A linear molecule has a group by convention, and three equal moments have
  // no unique axis.
  if (std::any_of(moments.begin(), moments.end(),
                  [](double value) { return std::fabs(value) < 1.0e-4; }))
    return "";
  if (std::fabs(moments[1] - moments[0]) < 1.0e-4 &&
      std::fabs(moments[1] - moments[2]) < 1.0e-4)
    return "";

  const Points principal = inAxes(centred, axes);
  std::vector<Points> frames;
  // No threshold: the closer pair of moments decides, also if all are close.
  const int unique = symmetricTopAxes(centred, moments, 0.0, axes);
  const std::array<int, 3> from{{(unique + 1) % 3, (unique + 2) % 3, unique}};
  const Points top = inAxes(centred, axes);
  Points upright(top.size());
  for (std::size_t n = 0; n < top.size(); ++n)
    for (int i = 0; i < 3; ++i) upright[n][i] = top[n][from[i]];
  for (const double turn : turnsToElements(z, upright, limit)) {
    Points turned = upright, frame(top.size());
    rotateAboutZ(turn, turned);
    for (std::size_t n = 0; n < top.size(); ++n)
      for (int i = 0; i < 3; ++i) frame[n][from[i]] = turned[n][i];
    frames.push_back(frame);
  }
  frames.push_back(principal);

  std::string best;
  for (const Points& frame : frames)
    // D10D has an axis S20, the highest that is named. A lower group may be the
    // largest that has operations.
    for (int highest = 20; highest > 1; --highest) {
      std::array<bool, 3> proper{};
      const std::array<int, 3> order =
          testedOrders(frame, z, highest, threshold, proper);
      highest = std::min(highest, *std::max_element(order.begin(), order.end()));
      Points placed;
      const Elements e =
          placeOnElements(z, frame, order, proper, threshold, placed);
      const std::string group = placeInTableFrame(e, placed);
      // Without an axis above C2, findGroup has the principal axes, in order of
      // the moments; the last frame then goes before an equal group.
      const bool preferred = !best.empty() && &frame == &frames.back() &&
                             e.order <= 2 && groupSize(group) == size;
      std::vector<Matrix> operations;
      if (!ecce_symmetry::anyGroupOperations(group, operations) ||
          (groupSize(group) <= size && !preferred) ||
          !permutes(group, z, placed, limit))
        continue;
      best = group;
      size = groupSize(group);
      atoms = placed;
    }
  return best;
}

// The answer of findGroup if its operations hold. If not, the highest cubic
// group that does; or else the largest other group that holds about one of the
// axes already found, at worst C1.
std::string heldGroup(const std::vector<int>& z, Points& atoms,
                         double threshold) {
  const Points given = atoms;
  bool noCubicAxes = false;
  const std::string group = findGroup(z, atoms, threshold, noCubicAxes);
  const double limit = allowedMismatch * threshold;
  if (noCubicAxes) {
    // cubicAxes stops at the first two axes that pass; those may be one axis
    // twice, or two that are not at right angles.
    Points framed = atoms;
    const std::string cubic = searchCubic(z, given, framed, limit);
    if (cubic.empty()) return group;
    atoms = framed;
    return cubic;
  }
  if (groupHolds(group, z, atoms, limit)) return group;

  if (std::find(cubicGroups.begin(), cubicGroups.end(), group) !=
      cubicGroups.end()) {
    const std::string cubic = searchCubic(z, given, atoms, limit);
    if (!cubic.empty()) return cubic;
  }

  std::array<Points, 3> frames;
  for (int shift = 0; shift < 3; ++shift) {
    frames[shift] = atoms;
    for (std::size_t n = 0; n < atoms.size(); ++n)
      for (int i = 0; i < 3; ++i)
        frames[shift][n][i] = atoms[n][(i + shift) % 3];
  }
  std::string best = "C1";
  std::size_t most = 0;
  for (const std::string& name : ecce_symmetry::molecularGroups()) {
    std::vector<Matrix> operations;
    if (!ecce_symmetry::anyGroupOperations(name, operations) ||
        operations.size() <= most)
      continue;
    for (const Points& frame : frames)
      if (groupHolds(name, z, frame, limit)) {
        best = name;
        most = operations.size();
        atoms = frame;
        break;
      }
  }
  return best;
}

// Three equal moments of inertia, as findGroup takes them.
bool sphericalTop(const std::vector<int>& z, const Points& atoms) {
  Points centred;
  Matrix axes{};
  Vec moments{};
  principalAxes(inertia(z, atoms, centred), axes, moments);
  const double mean = (moments[0] + moments[1] + moments[2]) / 3.0;
  return mean > 0.0 && std::fabs(moments[1] - moments[0]) < 1.0e-4 * mean &&
         std::fabs(moments[1] - moments[2]) < 1.0e-4 * mean;
}

// heldGroup's answer, frame included, unless a larger group holds.
std::string checkedGroup(const std::vector<int>& z, Points& atoms,
                         double threshold) {
  const Points given = atoms;
  const std::string group = heldGroup(z, atoms, threshold);
  if ((group == "TH" || group == "T" || group == "C1") && sphericalTop(z, given)) {
    Points framed;
    const std::string icosahedral =
        searchCubic(z, given, framed, allowedMismatch * threshold,
                    icosahedralGroups, true);
    if (!icosahedral.empty()) {
      atoms = framed;
      return icosahedral;
    }
  }
  const std::string larger =
      searchLarger(z, given, groupSize(group), atoms, threshold);
  return larger.empty() ? group : larger;
}

}  // namespace

int main() {
  std::size_t count = 0;
  double threshold = 0.0;
  if (!(std::cin >> count)) return 2;
  if (count > maxAtoms) return 2;
  if (!(std::cin >> threshold)) return 2;
  std::string line;
  std::getline(std::cin, line);

  std::vector<int> z(count);
  Points atoms(count);
  for (std::size_t n = 0; n < count; ++n) {
    if (!std::getline(std::cin, line)) return 2;  // the tag, which may be blank
    if (!(std::cin >> z[n] >> atoms[n][0] >> atoms[n][1] >> atoms[n][2]))
      return 2;
    std::getline(std::cin, line);
  }

  std::string group;
  try {
    group = checkedGroup(z, atoms, threshold);
  } catch (const std::exception&) {
    return 1;
  }
  std::cout << std::left << std::setw(8) << group << '\n' << std::right
            << std::scientific << std::setprecision(14);
  for (const Vec& xyz : atoms)
    std::cout << std::setw(24) << xyz[0] << std::setw(24) << xyz[1]
              << std::setw(24) << xyz[2] << '\n';
  return 0;
}
