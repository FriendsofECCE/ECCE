#include "kernels.hpp"
#include <cstdlib>
#include <cstring>

namespace qm {
#define VW 2
#include "kernels_body.inc"

const Kernels kernels_base = {"base", nullptr, nullptr, gauss, radial, terms, axpy, rowdots, combine, jk8, jk1};

const Kernels& kernels() {
  static const Kernels& k = []() -> const Kernels& {
#ifdef ECCE_QM_AVX2
    const char* e = std::getenv("ECCE_QM_SIMD");
    __builtin_cpu_init();
    if (!(e && !std::strcmp(e, "base")) && __builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma")) return kernels_avx2;
#endif
    return kernels_base;
  }();
  return k;
}

}  // namespace qm
