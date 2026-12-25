// Whether an optimisation kept what Geometry Constraints told it to hold
// (#1514): the programs can let go of a value without a word.  Header only,
// no ECCE dependencies, so tests/jobstore compiles it with plain g++.
#ifndef HELDVALUES_H
#define HELDVALUES_H

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "comm/OutputCopyCheck.H"

namespace HeldValues {

const double LENGTH_TOLERANCE = 0.01;   // angstrom
const double ANGLE_TOLERANCE = 0.5;     // degrees
const size_t MAX_LINES = 10;

// Rows of the structure's table: two for a distance, three for an angle
// (centre second), four for a dihedral.
struct Held {
  std::vector<int> rows;
  std::string label;                    // "C1-C11"
  double value;
};

struct Fixed {
  int row;
  std::string label;
};

typedef std::vector<double> Xyz;        // 3 per row

inline const char* heading() { return "Geometry Constraints not held:"; }

// A stored text without the lines this check added to it.
inline std::string without(const std::string& text)
{
  const size_t at = text.find(heading());
  if (at == std::string::npos) return text;
  const size_t last = text.find_last_not_of(" \n", at == 0 ? 0 : at - 1);
  return at == 0 || last == std::string::npos ? "" : text.substr(0, last + 1);
}

// The held lines go last, so that without() finds where they end.
inline std::string with(const std::string& text, const std::string& held)
{
  const std::string rest = without(text);
  return rest.empty() || held.empty() ? rest + held : rest + "\n" + held;
}

// An output that names no normal end is not judged.  Unreadable or of a code
// without a known last line: true.
inline bool endedNormally(const std::string& path, const std::string& code)
{
  std::string marker = OutputCopyCheck::normalTerminationMarker(code);
  if (code.compare(0, 8, "Gaussian") == 0) marker = "Normal termination of Gaussian";
  else if (code == "NWChem") marker = "Total times  cpu:";
  return !std::ifstream(path.c_str()) || OutputCopyCheck::hasMarker(path, marker);
}

inline void minus(const double* a, const double* b, double out[3])
{ for (int i = 0; i < 3; i++) out[i] = a[i] - b[i]; }

inline double dot(const double* a, const double* b)
{ return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

inline void cross(const double* a, const double* b, double out[3])
{
  out[0] = a[1] * b[2] - a[2] * b[1];
  out[1] = a[2] * b[0] - a[0] * b[2];
  out[2] = a[0] * b[1] - a[1] * b[0];
}

// The angle between two vectors, exact near 0 and 180 where acos is not.
inline double between(const double* a, const double* b)
{
  double c[3];
  cross(a, b, c);
  return std::atan2(std::sqrt(dot(c, c)), dot(a, b)) * 180.0 / M_PI;
}

// False when the value has no meaning: a dihedral over a straight angle,
// atoms on one spot, a row the table does not have.
inline bool measure(const Xyz& xyz, const std::vector<int>& rows, double& value)
{
  const size_t n = rows.size();
  if (n < 2 || n > 4) return false;
  const double* p[4];
  for (size_t i = 0; i < n; i++) {
    if (rows[i] < 0 || 3 * (size_t)rows[i] + 2 >= xyz.size()) return false;
    p[i] = &xyz[3 * rows[i]];
  }
  double a[3], b[3], c[3];
  minus(p[0], p[1], a);
  if (n == 2) {
    value = std::sqrt(dot(a, a));
  } else if (n == 3) {
    minus(p[2], p[1], b);
    if (dot(a, a) < 1e-12 || dot(b, b) < 1e-12) return false;
    value = between(a, b);
  } else {
    minus(p[2], p[1], b);
    minus(p[3], p[2], c);
    const double back[3] = {-b[0], -b[1], -b[2]};
    const double one = between(a, b), two = between(back, c);
    if (dot(b, b) < 1e-12 || std::min(one, two) < 2 || std::max(one, two) > 178)
      return false;
    double u[3], v[3], w[3];
    const double toward[3] = {-a[0], -a[1], -a[2]};
    cross(toward, b, u);
    cross(b, c, v);
    cross(u, v, w);
    value = std::atan2(dot(w, b) / std::sqrt(dot(b, b)), dot(u, v)) * 180.0 / M_PI;
  }
  return std::isfinite(value);
}

inline double apart(size_t atoms, double asked, double got)
{
  if (atoms == 2) return std::fabs(asked - got);
  // 180 and -180 are one dihedral, and 190 is an angle of 170.
  if (atoms == 3) asked = std::fabs(std::remainder(asked, 360.0));
  return std::fabs(std::remainder(asked - got, 360.0));
}

inline std::string number(double v, bool length)
{
  char buf[64];
  snprintf(buf, sizeof buf, length ? "%.3f \xc3\x85" : "%.1f\xc2\xb0", v);
  return buf;
}

// Turns and shifts `from` onto `to` as well as it goes (Horn's quaternion).
inline void superpose(Xyz& from, const Xyz& to)
{
  const size_t n = from.size() / 3;
  double cf[3] = {0, 0, 0}, ct[3] = {0, 0, 0};
  for (size_t i = 0; i < 3 * n; i++) { cf[i % 3] += from[i] / n; ct[i % 3] += to[i] / n; }
  double s[3][3] = {{0}};
  for (size_t i = 0; i < n; i++)
    for (int j = 0; j < 3; j++)
      for (int k = 0; k < 3; k++)
        s[j][k] += (from[3 * i + j] - cf[j]) * (to[3 * i + k] - ct[k]);
  double m[4][4] = {
    {s[0][0] + s[1][1] + s[2][2], s[1][2] - s[2][1], s[2][0] - s[0][2], s[0][1] - s[1][0]},
    {0, s[0][0] - s[1][1] - s[2][2], s[0][1] + s[1][0], s[2][0] + s[0][2]},
    {0, 0, s[1][1] - s[0][0] - s[2][2], s[1][2] + s[2][1]},
    {0, 0, 0, s[2][2] - s[0][0] - s[1][1]}};
  double v[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
  for (int i = 0; i < 4; i++)
    for (int j = 0; j < i; j++) m[i][j] = m[j][i];
  for (int sweep = 0; sweep < 50; sweep++) {            // Jacobi
    double off = 0, all = 0;
    for (int i = 0; i < 4; i++)
      for (int j = 0; j < 4; j++) { all += m[i][j] * m[i][j]; if (i != j) off += m[i][j] * m[i][j]; }
    if (off <= 1e-26 * all) break;
    for (int p = 0; p < 3; p++)
      for (int q = p + 1; q < 4; q++) {
        if (m[p][q] == 0) continue;
        const double t0 = (m[q][q] - m[p][p]) / (2 * m[p][q]);
        const double t = (t0 < 0 ? -1 : 1) / (std::fabs(t0) + std::sqrt(t0 * t0 + 1));
        const double c = 1 / std::sqrt(t * t + 1), sn = t * c;
        for (int k = 0; k < 4; k++) {
          const double x = m[k][p], y = m[k][q];
          m[k][p] = c * x - sn * y; m[k][q] = sn * x + c * y;
        }
        for (int k = 0; k < 4; k++) {
          const double x = m[p][k], y = m[q][k];
          m[p][k] = c * x - sn * y; m[q][k] = sn * x + c * y;
          const double vx = v[k][p], vy = v[k][q];
          v[k][p] = c * vx - sn * vy; v[k][q] = sn * vx + c * vy;
        }
      }
  }
  int best = 0;
  for (int i = 1; i < 4; i++) if (m[i][i] > m[best][best]) best = i;
  const double w = v[0][best], x = v[1][best], y = v[2][best], z = v[3][best];
  const double r[3][3] = {
    {w*w + x*x - y*y - z*z, 2 * (x*y - w*z), 2 * (x*z + w*y)},
    {2 * (x*y + w*z), w*w - x*x + y*y - z*z, 2 * (y*z - w*x)},
    {2 * (x*z - w*y), 2 * (y*z + w*x), w*w - x*x - y*y + z*z}};
  for (size_t i = 0; i < n; i++) {
    double d[3];
    minus(&from[3 * i], cf, d);
    for (int k = 0; k < 3; k++) from[3 * i + k] = dot(r[k], d) + ct[k];
  }
}

// One line for the fixed atoms, "" when they stayed.  cell: nine numbers for
// a periodic structure, which no program turns but which may wrap an atom to
// the other side; else empty, and the molecule may have been turned.
inline std::string fixedLine(const std::vector<Fixed>& fixed, const Xyz& first,
                             const Xyz& last, const std::vector<double>& cell)
{
  if (fixed.empty() || first.size() != last.size()) return "";
  Xyz a, b;
  for (size_t i = 0; i < fixed.size(); i++) {
    const size_t at = 3 * (size_t)fixed[i].row;
    if (fixed[i].row < 0 || at + 2 >= last.size()) return "";
    a.insert(a.end(), first.begin() + at, first.begin() + at + 3);
    b.insert(b.end(), last.begin() + at, last.begin() + at + 3);
  }
  if (cell.size() == 9) {
    double rec[3][3];
    for (int k = 0; k < 3; k++)
      cross(&cell[3 * ((k + 1) % 3)], &cell[3 * ((k + 2) % 3)], rec[k]);
    const double volume = dot(&cell[0], rec[0]);
    for (size_t i = 0; std::fabs(volume) > 1e-6 && i < b.size(); i += 3) {
      double d[3];
      minus(&b[i], &a[i], d);
      for (int k = 0; k < 3; k++) {
        const double turns = std::round(dot(d, rec[k]) / volume);
        for (int j = 0; j < 3; j++) b[i + j] -= turns * cell[3 * k + j];
      }
    }
  }
  size_t moved = 0, worst = 0;
  double most = 0;
  for (int pass = 0; pass < 2; pass++) {
    moved = 0;
    most = 0;
    for (size_t i = 0; i < fixed.size(); i++) {
      double d[3];
      minus(&b[3 * i], &a[3 * i], d);
      const double shift = std::sqrt(dot(d, d));
      if (!std::isfinite(shift)) return "";
      if (shift > LENGTH_TOLERANCE + 1e-5) moved++;
      if (shift > most) { most = shift; worst = i; }
    }
    if (moved == 0) return "";
    if (pass == 0) {
      if (cell.size() == 9) break;
      superpose(b, a);
    }
  }
  std::ostringstream out;
  if (fixed.size() == 1)
    out << fixed[0].label << " was to stay fixed; in the final structure it has moved by ";
  else
    out << fixed.size() << " atoms were to stay fixed; in the final structure "
        << moved << (moved == 1 ? " has" : " have") << " moved, "
        << fixed[worst].label << (moved == 1 ? " by " : " the most, by ");
  out << number(most, true);
  return out.str();
}

// "" when everything was held, else the heading and a line for each value.
inline std::string text(const std::vector<Held>& held, const std::vector<Fixed>& fixed,
                        const Xyz& first, const Xyz& last,
                        const std::vector<double>& cell = std::vector<double>())
{
  std::vector<std::string> lines;
  for (size_t i = 0; i < held.size(); i++) {
    const size_t n = held[i].rows.size();
    double got;
    if (!measure(last, held[i].rows, got)) continue;
    const bool length = n == 2;
    // Stored values and tables are rounded: 1e-5 is not a deviation.
    if (apart(n, held[i].value, got) <=
        (length ? LENGTH_TOLERANCE : ANGLE_TOLERANCE) + 1e-5) continue;
    lines.push_back(held[i].label + " was to be held at " +
                    number(held[i].value, length) + "; the final structure has " +
                    number(got, length));
  }
  const std::string f = fixedLine(fixed, first, last, cell);
  if (!f.empty()) lines.insert(lines.begin(), f);
  if (lines.empty()) return "";
  std::string out = heading();
  for (size_t i = 0; i < lines.size() && i < MAX_LINES; i++) out += "\n" + lines[i];
  if (lines.size() > MAX_LINES)
    out += "\nand " + std::to_string(lines.size() - MAX_LINES) + " more";
  return out;
}

}  // namespace HeldValues

#endif
