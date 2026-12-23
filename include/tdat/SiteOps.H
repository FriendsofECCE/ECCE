/**
 * @file
 * Work on the sites of a periodic structure: choose atoms by site label or
 * element and a distance rule, spread a number of them as far apart as they
 * go, find the voids of the cell, put a small group on a site (#699).  Pure
 * geometry on coordinate lists: no Fragment, no wx.  Lengths are Angstrom and
 * every distance is to the nearest periodic image.
 */
#ifndef SITEOPS_HH
#define SITEOPS_HH

#include <string>
#include <vector>

namespace siteops {

struct Atom {
  std::string symbol;
  std::string label;       // site label, blank when there is none
  double xyz[3];
  double radius = 0;       // of its surface, for the voids
};

// Nearest-image distances in a cell of any shape.
class Metric {
 public:
  explicit Metric(const double cell[3][3]);      // rows are the vectors
  bool valid() const { return p_volume > 1e-6; }
  double volume() const { return p_volume; }
  // vec, when given, gets the shortest vector from a to b.
  double distance(const double a[3], const double b[3], double* vec = 0) const;
  // The vectors from a to every image of b within `reach`, x y z in turn.
  void images(const double a[3], const double b[3], double reach,
              std::vector<double>& out) const;
 private:
  double p_v[3][3], p_inv[3][3], p_volume, p_safe;
};

struct Rule {
  std::string what;        // labels and elements, e.g. "Al1 Al2"; "any"
  std::string near;        // "" is no distance rule
  double dmin = 0;         // nearest `near` atom at least this far
  double dmax = 0;         // and at most this far; 0 is no limit
};

// Whether the atom has one of the labels or elements of the list.  Labels
// compare over four characters, which is all an atom keeps.
bool matches(const Atom& a, const std::string& list);

bool select(const std::vector<Atom>& atoms, const double cell[3][3],
            const Rule& rule, std::vector<int>& out, std::string* err);

// "all", a number, or a percentage of the sites available ("25%").
bool countOf(const std::string& text, int available, int& n, std::string* err);

// n of the candidates; spread: as far apart as possible, else at random.  The
// same seed gives the same choice.  closest: their smallest distance (0: n<2).
std::vector<int> pick(const std::vector<Atom>& atoms, const double cell[3][3],
                      const std::vector<int>& candidates, int n, bool spread,
                      unsigned seed, double* closest = 0);

struct Void {
  double xyz[3], frac[3];
  double radius = 0;       // of the sphere that touches the atoms' surfaces
  double nearest = 0;      // to the nearest atom centre
  std::vector<int> touching;
};

// Largest first; a void whose centre lies within 1 Angstrom of a larger one
// is left out.  gridStep: the search grid that was used.
bool findVoids(const std::vector<Atom>& atoms, const double cell[3][3],
               double minRadius, std::vector<Void>& out, std::string* err,
               double* gridStep = 0);

// The atoms of a group (H, OH, OH2, NH3, CH3, F ...) on atom i, in the most
// open direction, `bond` from it.
bool attach(const std::vector<Atom>& atoms, const double cell[3][3], int i,
            const std::string& group, double bond, std::vector<Atom>& added,
            std::string* err);

// First element of a group such as OH2; "" when it is not one.
std::string groupHead(const std::string& group, int* hydrogens = 0);

double xhLength(const std::string& symbol);      // X-H bond length

}  // namespace siteops

#endif
