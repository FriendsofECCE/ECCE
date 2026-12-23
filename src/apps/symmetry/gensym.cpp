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

} // namespace ecce_symmetry
