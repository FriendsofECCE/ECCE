#include "symmetry_cpp.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace ecce_symmetry {
namespace {
SeitzOperation multiply(const SeitzOperation& left, const SeitzOperation& right) {
  SeitzOperation result;
  for (int row = 0; row < 3; ++row) {
    for (int col = 0; col < 3; ++col)
      for (int k = 0; k < 3; ++k)
        result.rotation[row][col] += left.rotation[row][k] * right.rotation[k][col];
    for (int k = 0; k < 3; ++k)
      result.translation[row] += left.rotation[row][k] * right.translation[k];
    result.translation[row] += left.translation[row];
    double& translation = result.translation[row];
    if (translation >= -1e-7 && translation <= 1e-7) translation = 0.0;
    else if (translation >= 1.0 - 1e-7 && translation <= 1.0 + 1e-7) translation = 1.0;
    if (translation < 0.0) translation += 1.0;
    else if (translation >= 1.0) translation -= 1.0;
    if (translation >= 0.3333 && translation <= 0.3334) translation = 1.0 / 3.0;
    else if (translation >= 0.6666 && translation <= 0.6667) translation = 2.0 / 3.0;
  }
  return result;
}

bool same(const SeitzOperation& a, const SeitzOperation& b) {
  const double tolerance = 1e-7;
  for (int row = 0; row < 3; ++row) {
    if (std::abs(a.translation[row] - b.translation[row]) > tolerance) return false;
    for (int col = 0; col < 3; ++col)
      if (std::abs(a.rotation[row][col] - b.rotation[row][col]) > tolerance) return false;
  }
  return true;
}

bool identityRotation(const SeitzOperation& op) {
  const double trace = op.rotation[0][0] + op.rotation[1][1] + op.rotation[2][2];
  return trace >= 3.0 - 1e-7 && trace <= 3.0 + 1e-7;
}
} // namespace

// The walk of gensym.f, generator by generator. Its order decides the order of
// the atoms genmol and genmollat write, so it must not become a plain closure.
std::vector<SeitzOperation> generateSeitzOperations(
    const std::vector<SeitzOperation>& generators,
    const std::vector<Point>& centering, int molecularGroupIndex) {
  std::vector<SeitzOperation> operations;
  // As gensym.f's isquare: a generator that ends on a repeated operation
  // leaves it set, and the next one is then not squared.
  bool squared = false;
  for (std::size_t g = 0; g < generators.size(); ++g) {
    operations.push_back(generators[g]);
    const std::size_t finalMultiplier = operations.size() - 1;
    SeitzOperation left = generators[g];
    bool generatorDone = false;
    while (!generatorDone) {
      bool nextGenerator = false;
      for (std::size_t m = 0; m <= finalMultiplier; ++m) {
        const SeitzOperation candidate = multiply(left, operations[m]);
        bool duplicate = false;
        for (const SeitzOperation& old : operations)
          if (same(candidate, old)) { duplicate = true; break; }
        if (duplicate || identityRotation(candidate)) {
          if (m != finalMultiplier) continue;
          nextGenerator = true;
          break;
        }
        operations.push_back(candidate);
        if (operations.size() >= 192) return {};
        if (m != finalMultiplier) continue;
        if (g == 0 && g + 1 < generators.size()) {
          nextGenerator = true;
        } else if (generators.size() == 1 ||
                   (g + 1 == generators.size() && squared)) {
          generatorDone = true;
        } else if (squared) {
          squared = false;
          nextGenerator = true;
        } else {
          left = operations.back();
          squared = true;
        }
        break;
      }
      if (nextGenerator || generatorDone) break;
    }
  }

  const std::vector<SeitzOperation> primitive = operations;
  for (const Point& center : centering) {
    SeitzOperation translatedIdentity;
    for (int i = 0; i < 3; ++i) translatedIdentity.rotation[i][i] = 1.0;
    translatedIdentity.translation = center;
    operations.push_back(translatedIdentity);
    for (const SeitzOperation& op : primitive) {
      SeitzOperation translated = op;
      for (int i = 0; i < 3; ++i) translated.translation[i] += center[i];
      operations.push_back(translated);
    }
  }
  if (molecularGroupIndex == 1) operations.clear();
  return operations;
}

bool molecularGroupOperations(const std::string& requested,
                              std::vector<Matrix>& operations) {
  operations.clear();
  std::string group = requested;
  std::transform(group.begin(), group.end(), group.begin(),
                 [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
  const auto& names = molecularGroups();
  const auto found = std::find(names.begin(), names.end(), group);
  if (found == names.end()) return false;
  const int index = static_cast<int>(found - names.begin()) + 1;
  std::vector<SeitzOperation> generators;
  std::vector<Point> centering, origins;
  if (!groupGenerators(0, index, 1, generators, centering, origins)) return false;
  for (const SeitzOperation& op : generateSeitzOperations(generators, centering, index))
    operations.push_back(op.rotation);
  return !operations.empty() || group == "C1";
}

// Placed as spgen places D5, D5H, D5D, D8H and C5V: a twofold axis on y for Dn
// and DnH with n odd, on x for the others; a plane through x in CnV.
bool anyGroupOperations(const std::string& requested,
                        std::vector<Matrix>& operations) {
  std::string group = requested;  // ECCE writes it as D7h
  std::transform(group.begin(), group.end(), group.begin(),
                 [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
  if (molecularGroupOperations(group, operations)) return true;
  operations.clear();
  if (group.empty()) return false;
  const bool ten = group.compare(1, 2, "10") == 0;
  const std::size_t name = ten ? 3 : 2;  // the length without the suffix
  if (group.size() < name || group.size() > name + 1) return false;
  if (!ten && (group[1] < '7' || group[1] > '9')) return false;
  const int n = ten ? 10 : group[1] - '0';
  const bool dihedral = group[0] == 'D', improper = group == "S10";
  if (!dihedral && group[0] != 'C' && !improper) return false;
  const char suffix = group.size() > name ? group[name] : ' ';
  if (suffix != ' ' && suffix != 'H' && suffix != (dihedral ? 'D' : 'V')) return false;

  const double pi = 4.0 * std::atan(1.0);
  const double first = dihedral && n % 2 == 1 && suffix != 'D' ? pi / 2.0 : 0.0;
  const auto turn = [](double a, double z) {
    return Matrix{{{std::cos(a), -std::sin(a), 0.0}, {std::sin(a), std::cos(a), 0.0},
                   {0.0, 0.0, z}}};
  };
  // z = 1: the plane through the direction a; z = -1: the twofold axis along it.
  const auto across = [](double a, double z) {
    return Matrix{{{std::cos(2.0 * a), std::sin(2.0 * a), 0.0},
                   {std::sin(2.0 * a), -std::cos(2.0 * a), 0.0}, {0.0, 0.0, z}}};
  };
  for (int k = 0; k < n; ++k) {
    const double a = 2.0 * pi * k / n, half = first + pi * k / n;
    if (k > 0) operations.push_back(turn(a, improper && k % 2 == 1 ? -1.0 : 1.0));
    if (dihedral) operations.push_back(across(half, -1.0));
    if (suffix == 'V') operations.push_back(across(half, 1.0));
    if (suffix == 'H') operations.push_back(turn(a, -1.0));
    if (suffix == 'H' && dihedral) operations.push_back(across(half, 1.0));
    if (suffix == 'D') {
      operations.push_back(turn(a + pi / n, -1.0));
      operations.push_back(across(half + pi / (2.0 * n), 1.0));
    }
  }
  return true;
}

} // namespace ecce_symmetry
