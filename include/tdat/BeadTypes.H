#ifndef BEADTYPES_H
#define BEADTYPES_H

#include <string>

/**
 * The kinds of bead of coarse-grained structures (#1202).  A bead is a dummy
 * atom (X, atomic number 0) with a bead type, so code that knows nothing of
 * beads leaves it out where it counts elements or electrons.
 *
 * One table per process; a type is found by its number, from 1.  0 means "no
 * bead".  Two structures may use one name for different types: each set of
 * values has its own number.  A number is for this process only and is never
 * stored: files hold the values.
 */
struct BeadType {
  std::string name;     // any length; no blank, colon or '#'
  double radius;        // in the structure's length unit
  std::string color;    // "#rrggbb"
  double mass;
};

class BeadTypes
{
public:
  // The number of this type, new or known; 0 when valid() is false.
  static int add(const BeadType& type);
  // The type with this number; an empty one for 0 or an unknown number.
  static const BeadType& get(int number);
  static int count();
  static bool valid(const BeadType& type);
};

#endif
