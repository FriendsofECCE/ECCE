/**
 * Completes the first shell of a bound ion with water (#643): the existing
 * donor atoms stay, n more oxygens go where they are furthest from those and
 * from each other, so trans in an octahedron, with the H pointing away from
 * the ion.  Geometry only: Angstrom, atoms counted from 0, no Fragment.
 */
#ifndef WATERSHELL_HH
#define WATERSHELL_HH

#include <array>
#include <string>
#include <utility>
#include <vector>

namespace watershell {

typedef std::array<double,3> Vec;

struct Water { Vec o, h1, h2; };

bool isMetal(const std::string& symbol);

/// A usual M-O distance to water, for a start; 2.10 for an ion not listed.
double usualDistance(const std::string& symbol);

/// The atoms bonded to the ion, and donor atoms near enough to be bound.
std::vector<int> donors(const std::vector<std::string>& symbols,
                        const std::vector<Vec>& xyz,
                        const std::vector<std::pair<int,int> >& bonds, int ion);

/// n waters; tight becomes true when one is too close to another atom.
std::vector<Water> complete(const std::vector<std::string>& symbols,
                            const std::vector<Vec>& xyz, int ion,
                            const std::vector<int>& donors, int n,
                            double distance, bool& tight);

} // namespace watershell

#endif
