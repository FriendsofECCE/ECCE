#include "kernels_impl.hpp"

#include <cstdlib>

namespace pw {

#ifdef ECCE_PW_AVX2
Kernels<double> kernelsAvx2Double();
Kernels<float> kernelsAvx2Single();
namespace {
// ECCE_PW_BASELINE=1: as on a processor without AVX2, for tests.
bool avx2() {
  static const bool yes = __builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma") && !std::getenv("ECCE_PW_BASELINE");
  return yes;
}
}  // namespace
#endif

template <> const Kernels<double>& kernels<double>() {
#ifdef ECCE_PW_AVX2
  static const Kernels<double> k = avx2() ? kernelsAvx2Double() : table<double>("baseline");
#else
  static const Kernels<double> k = table<double>("baseline");
#endif
  return k;
}
template <> const Kernels<float>& kernels<float>() {
#ifdef ECCE_PW_AVX2
  static const Kernels<float> k = avx2() ? kernelsAvx2Single() : table<float>("baseline");
#else
  static const Kernels<float> k = table<float>("baseline");
#endif
  return k;
}

}  // namespace pw
