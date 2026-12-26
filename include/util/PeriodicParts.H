/** Parts of a periodic cell by element and site label (#704): the columns of
 *  the split density of states, and charges per atom of two calculations. */
#ifndef PERIODICPARTS_HH
#define PERIODICPARTS_HH

#include <array>
#include <string>
#include <vector>

namespace periodicparts {

/** A column "Mg/Mg1/s"; "Mg" or "Fe1" alone is a site without its shell. */
struct Column { std::string element, site, shell; };
Column column(const std::string& label);

enum Split { ELEMENT, SITE, SHELL };
struct Group { std::string name; std::vector<int> columns; };
/** Columns (0 is the first label) that make one curve, in the order found.
 *  An empty element takes all of them.  Shells need shells in every label. */
std::vector<Group> groups(const std::vector<std::string>& labels, Split split, const std::string& element);

/** Share of the total that the parts hold below an energy; < 0 without states there. */
double held(const std::vector<double>& energy, const std::vector<double>& total,
            const std::vector<double>& parts, double upTo);
/** One sentence when the parts hold less than 99 % of the total, else empty. */
std::string heldWords(double share);

struct Atom { std::string element, site; std::array<double, 3> xyz; double charge; };
struct Cell { std::array<std::array<double, 3>, 3> rows; std::vector<Atom> atoms; };
struct Pair { int a, b; double distance, change; };      // change: b minus a
struct Sum { std::string element, site; int count; double change; };
struct Difference {
  std::string problem;                // no comparison when set
  std::vector<Pair> pairs;            // in the order of the first cell
  std::vector<int> onlyA, onlyB;
  std::vector<Sum> elements, sites;   // pairs only
};
/** Atoms of one element whose fractional positions agree within the tolerance
 *  (Angstrom, nearest image, lengths in the mean of both cells). */
Difference chargeDifference(const Cell& a, const Cell& b, double tolerance);

std::string text(const Difference& d, const Cell& a, const Cell& b);
std::string csv(const Difference& d, const Cell& a, const Cell& b);
std::string json(const Difference& d, const Cell& a, const Cell& b);

}
#endif
