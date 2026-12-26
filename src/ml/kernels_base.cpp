#include "kernels.hpp"
#include <cstdlib>
#include <cstring>

namespace eccml {
#include "kernels_body.inc"

const Kernels<float> kernelsBaseF = {"base", nullptr, gather<float>, gatherBack<float>, contract<float>, contractBack<float>};
const Kernels<double> kernelsBaseD = {"base", nullptr, gather<double>, gatherBack<double>, contract<double>, contractBack<double>};

#ifdef ECCE_ML_AVX2
namespace {
bool avx2() {
  const char* e = std::getenv("ECCE_ML_SIMD");
  __builtin_cpu_init();
  return !(e && !std::strcmp(e, "base")) && __builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma");
}
}  // namespace
template <> const Kernels<float>& kernels<float>(bool baseline) { return !baseline && avx2() ? kernelsAvx2F : kernelsBaseF; }
template <> const Kernels<double>& kernels<double>(bool baseline) { return !baseline && avx2() ? kernelsAvx2D : kernelsBaseD; }
#else
template <> const Kernels<float>& kernels<float>(bool) { return kernelsBaseF; }
template <> const Kernels<double>& kernels<double>(bool) { return kernelsBaseD; }
#endif

}  // namespace eccml
