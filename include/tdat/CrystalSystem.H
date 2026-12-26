#ifndef CRYSTALSYSTEM_HH
#define CRYSTALSYSTEM_HH

#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

// Which lengths and angles of a cell belong together in each crystal system
// (#345).  No wx and no Fragment in here.
namespace CrystalSystem {

enum System { TRICLINIC, MONOCLINIC, ORTHORHOMBIC, TETRAGONAL, HEXAGONAL,
              RHOMBOHEDRAL, CUBIC, COUNT };

enum Field { A, B, C, ALPHA, BETA, GAMMA };

// Angstrom and degree; the last digit of a published or optimised cell.
const double LENGTH_TOLERANCE = 0.005;
const double ANGLE_TOLERANCE = 0.05;

struct Cell {
  double v[6];   // in the order of Field
};

// Per field: "" typed by the user, "=X" equal to field X, else a number.
inline const char *tie(System s, int field)
{
  static const char *const ties[COUNT][6] = {
    { "", "",   "",   "",   "",       ""       },
    { "", "",   "",   "90", "",       "90"     },
    { "", "",   "",   "90", "90",     "90"     },
    { "", "=a", "",   "90", "90",     "90"     },
    { "", "=a", "",   "90", "90",     "120"    },
    { "", "=a", "=a", "",   "=alpha", "=alpha" },
    { "", "=a", "=a", "90", "90",     "90"     } };
  return ties[s][field];
}

inline bool isTied(System s, int field) { return tie(s, field)[0] != '\0'; }

// The cell with the tied values following the free ones.
inline Cell applied(System s, Cell c)
{
  for (int i = 0; i < 6; i++) {
    const std::string t = tie(s, i);
    if (t.empty()) continue;
    c.v[i] = t == "=a" ? c.v[A] : t == "=alpha" ? c.v[ALPHA]
           : t == "120" ? 120.0 : 90.0;
  }
  return c;
}

inline bool same(const Cell& p, const Cell& q, double length = LENGTH_TOLERANCE,
                 double angle = ANGLE_TOLERANCE)
{
  for (int i = 0; i < 6; i++)
    if (!(std::fabs(p.v[i] - q.v[i]) <= (i < ALPHA ? length : angle)))
      return false;
  return true;
}

inline bool fits(System s, const Cell& c) { return same(c, applied(s, c)); }

// The system with the most ties that the numbers allow.
inline System suggest(const Cell& c)
{
  const System order[] = { CUBIC, HEXAGONAL, TETRAGONAL, RHOMBOHEDRAL,
                           ORTHORHOMBIC, MONOCLINIC };
  for (System s : order) if (fits(s, c)) return s;
  return TRICLINIC;
}

// From the number of a space group, 1 to 230.  The R groups come in two
// settings (rhombohedral and hexagonal axes), so they tie nothing.
inline System ofSpaceGroup(int number, bool isR)
{
  if (number < 3 || number > 230 || isR) return TRICLINIC;
  return number <= 15 ? MONOCLINIC : number <= 74 ? ORTHORHOMBIC
       : number <= 142 ? TETRAGONAL : number <= 194 ? HEXAGONAL : CUBIC;
}

inline const char *name(System s)
{
  static const char *const names[COUNT] = { "triclinic", "monoclinic",
    "orthorhombic", "tetragonal", "hexagonal", "rhombohedral", "cubic" };
  return names[s];
}

inline bool fromName(const std::string& text, System& out)
{
  for (int i = 0; i < COUNT; i++)
    if (text == name((System)i)) { out = (System)i; return true; }
  return false;
}

// The rule in words, UTF-8.
inline const char *rule(System s)
{
  static const char *const rules[COUNT] = {
    "all lengths and angles free",
    "alpha = gamma = 90°",
    "all angles 90°",
    "a = b, all angles 90°",
    "a = b, alpha = beta = 90°, gamma = 120°",
    "a = b = c, alpha = beta = gamma",
    "a = b = c, all angles 90°" };
  return rules[s];
}

// What the system would change in this cell, one "b: 9 to 5.43" per line.
inline std::string changes(System s, const Cell& c)
{
  static const char *const names[6] = { "a", "b", "c", "alpha", "beta", "gamma" };
  const Cell to = applied(s, c);
  std::string text;
  for (int i = 0; i < 6; i++) {
    if (std::fabs(to.v[i] - c.v[i]) <= (i < ALPHA ? LENGTH_TOLERANCE : ANGLE_TOLERANCE))
      continue;
    char line[96];
    std::snprintf(line, sizeof line, "%s: %.6g to %.6g %s\n", names[i], c.v[i],
                  to.v[i], i < ALPHA ? "Å" : "°");
    text += line;
  }
  return text;
}

/// The choice each cell was last shown with, so that Undo and Redo, which
/// bring back a cell only, bring back its choice too.
class Memory {
public:
  void keep(const Cell& c, System s)
  {
    for (size_t i = 0; i < p_seen.size(); i++)
      if (same(p_seen[i].first, c, 1e-6, 1e-6)) {
        p_seen.erase(p_seen.begin() + i);
        break;
      }
    if (p_seen.size() == 100) p_seen.erase(p_seen.begin());
    p_seen.push_back(std::make_pair(c, s));
  }
  /// For a cell not seen before: the present choice if the cell fits it.
  System of(const Cell& c, System present) const
  {
    for (const auto& seen : p_seen)
      if (same(seen.first, c, 1e-6, 1e-6)) return seen.second;
    return fits(present, c) ? present : TRICLINIC;
  }
private:
  std::vector<std::pair<Cell, System>> p_seen;
};

}

#endif
