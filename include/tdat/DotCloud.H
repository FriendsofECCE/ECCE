/**
 * @file
 *
 * An orbital or density as a cloud of dots (#786): points drawn at random
 * with the probability |psi|^2 (or |rho|) gives them.  No wx, no scene graph.
 */
#ifndef DOTCLOUD_HH
#define DOTCLOUD_HH

#include <vector>

namespace DotCloud
{
  const int DEFAULT_DOTS = 20000;
  const int MIN_DOTS = 1000;
  const int MAX_DOTS = 200000;

  /// Points x, y, z in the grid's own length unit.
  struct Cloud {
    std::vector<float> positive;   ///< where the field is above zero
    std::vector<float> negative;   ///< where it is below
  };

  /**
   * Draw `count` points from the field, trilinear between the grid points.
   * `field` runs over x first; `origin` and `corner` are the outermost grid
   * points.  `squared`: the field is an orbital and its square the
   * probability; otherwise its absolute value is.  The same input gives the
   * same points on every platform.  Empty for a field that is zero.
   */
  Cloud sample(const float *field, const int dims[3], const double origin[3],
               const double corner[3], bool squared, int count,
               unsigned int seed = 786);
}

#endif
