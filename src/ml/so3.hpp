#pragma once
// Real spherical harmonics and 3j tensors in e3nn's convention: polar axis y,
// so that l = 1 is (x, y, z), and sum_m Y^2 = 2l + 1.
#include <vector>

namespace eccml {

constexpr int kMaxEll = 3;
constexpr int kNumLm = (kMaxEll + 1) * (kMaxEll + 1);

// Y of the direction of r, and its gradient with respect to r itself.
void harmonics(int lmax, const double r[3], double* y, double (*dy)[3]);

// C[m1][m2][m3] flattened, norm 1.
std::vector<double> wigner3j(int l1, int l2, int l3);

}  // namespace eccml
