// Integration on a pseudopotential's radial mesh.
#pragma once
#include <cstddef>
#include <vector>

namespace pw {

// Integral of f dr over the first n points: Simpson's rule in the point index,
// which is what Quantum ESPRESSO uses; an even n ends with one trapezoid.
double integrate(const std::vector<double>& f, const std::vector<double>& rab, std::size_t n);

// Spherical Bessel function j_l(x), l = 0 to 3, x >= 0.
double sphericalBessel(int l, double x);

}  // namespace pw
