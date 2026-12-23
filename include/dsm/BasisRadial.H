#ifndef BASISRADIAL_H_
#define BASISRADIAL_H_

#include <string>
#include <vector>

#include "dsm/TGaussianBasisSet.H"

/**
 * The radial functions of a Gaussian basis set, for the plots of the
 * Calculation Editor's basis panel.  No windows and no files.
 *
 * R(r) = r^l * sum of c N exp(-a r^2), normalised so that the integral of
 * r^2 R^2 over r is 1.  Lengths in bohr.
 */
namespace basisradial {

struct Shell {
  int l = 0;
  std::string label;                // "s 1", "p 2": counted within its l
  std::vector<double> exponents;    // 1/bohr^2
  /** What each normalised primitive counts in the normalised shell. */
  std::vector<double> weights;

  double R(double r) const;
  /** One primitive with its weight; these add up to R. */
  double primitive(size_t i, double r) const;
};

char letter(int l);

/** The shells of one element, by l and then as the sets have them.  An SP
    shell gives an s and a p; core potentials and fitting sets give none. */
std::vector<Shell> shells(const std::vector<const TGaussianBasisSet*>& sets,
                          const std::string& element);

/** Beyond this distance r^2 R^2 of every shell stays below `part` of its
    maximum. */
double extent(const std::vector<Shell>& shells, double part = 0.002);

/** True for the same function, whatever its label. */
bool same(const Shell& a, const Shell& b);

/** The shells of `more` that `base` does not have, in words, with what they
    are for: "adds to 6-31G: d 1 (polarisation, ...)". */
std::string difference(const std::string& baseName, const std::vector<Shell>& base,
                       const std::string& moreName, const std::vector<Shell>& more);

/** One line on a set: its shells and the number of primitives of each. */
std::string summary(const std::vector<Shell>& shells);

}

#endif
