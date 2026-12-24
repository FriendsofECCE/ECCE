#ifndef BONDNUMBERS_H
#define BONDNUMBERS_H

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

/**
 * Numbers written on the bonds in the 3-D view (#576): which stored pair is
 * which, whether the structure shown is the one they belong to, and which of
 * them fit on the screen.  No wx and no OpenGL.
 */
namespace BondNumbers {

struct Pair {
  int i = -1, j = -1;                 // atoms from 0
  std::string a, b;                   // their symbols
  double distance = 0., value = 0.;
};

/// "C1-O2" to its two atoms.
inline bool parsePair(const std::string& label, Pair& p)
{
  const size_t dash = label.find('-');
  if (dash == std::string::npos) return false;
  auto atom = [](const std::string& s, std::string& symbol, int& index) {
    size_t k = 0;
    while (k < s.size() && isalpha((unsigned char)s[k])) k++;
    if (k == 0 || k == s.size() ||
        s.find_first_not_of("0123456789", k) != std::string::npos) return false;
    symbol = s.substr(0, k);
    index = atoi(s.c_str() + k) - 1;
    return index >= 0;
  };
  return atom(label.substr(0, dash), p.a, p.i) &&
         atom(label.substr(dash + 1), p.b, p.j) && p.i != p.j;
}

/// Whether the structure is the one the pairs were computed for: every
/// distance as in the table.  Another step or an edit would otherwise carry
/// numbers that are not its own.  xyz in Angstrom, three values per atom.
inline bool belongTo(const std::vector<Pair>& pairs, const double *xyz, size_t atoms)
{
  if (pairs.empty() || !xyz) return false;
  for (const Pair& p : pairs) {
    if (p.i < 0 || p.j < 0 || (size_t)p.i >= atoms || (size_t)p.j >= atoms) return false;
    double d2 = 0.;
    for (int k = 0; k < 3; k++) {
      const double d = xyz[3*p.i + k] - xyz[3*p.j + k];
      d2 += d*d;
    }
    if (std::fabs(std::sqrt(d2) - p.distance) > 0.005) return false;
  }
  return true;
}

struct Point { double x = 0., y = 0., depth = 0.; bool inView = true; };

struct Label {
  int i = -1, j = -1;                 // atoms from 0
  double x = 0., y = 0., depth = 0.;  // set by place(): the middle of the bond
  bool shown = false;
};

/**
 * Put each label (w x h) on the middle of its bond, the nearest first, and
 * leave out one that would touch an atom's middle (where its name is written)
 * or a label already placed: a bond seen from its end, or a molecule drawn
 * small.  Turning or zooming brings it back.
 */
inline void place(std::vector<Label>& labels, const std::vector<Point>& atoms,
                  double w, double h, double gap)
{
  std::vector<Label*> order;
  for (Label& l : labels) {
    const Point &a = atoms[l.i], &b = atoms[l.j];
    l.x = (a.x + b.x)/2;
    l.y = (a.y + b.y)/2;
    l.depth = (a.depth + b.depth)/2;
    l.shown = false;
    if (a.inView && b.inView) order.push_back(&l);
  }
  std::stable_sort(order.begin(), order.end(),
                   [](const Label *a, const Label *b) { return a->depth < b->depth; });
  std::vector<const Label*> placed;
  for (Label *l : order) {
    bool free = true;
    for (const Point& p : atoms)
      if (p.inView && std::fabs(p.x - l->x) < w/2 + gap && std::fabs(p.y - l->y) < h/2 + gap) {
        free = false;
        break;
      }
    for (size_t k = 0; free && k < placed.size(); k++)
      free = std::fabs(placed[k]->x - l->x) >= w || std::fabs(placed[k]->y - l->y) >= h;
    if (!free) continue;
    l->shown = true;
    placed.push_back(l);
  }
}

}
#endif
