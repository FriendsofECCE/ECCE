// Compiled with -mavx2 -mfma; reached only through the table of kernels_base.cpp.
#define Eigen eigen_pw_avx2
#define pocketfft pocketfft_pw_avx2
#include "kernels_impl.hpp"

namespace pw {
Kernels<double> kernelsAvx2Double() { return table<double>("AVX2"); }
Kernels<float> kernelsAvx2Single() { return table<float>("AVX2"); }
}  // namespace pw
