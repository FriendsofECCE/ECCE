---
type: pitfall
title: "ECCE-PW: kernels_avx2.cpp must use no inline function of the standard library, Eigen or pocketfft"
area: codereg
section: "ECCE-PW engine"
paths: ["src/pw/kernels.hpp", "src/pw/kernels_avx2.cpp", "src/pw/kernels_base.cpp", "tests/pw/avx2_apart.py", "tests/pw/kernels_test.cpp"]
issues: [1544]
---
The linker keeps one copy of an inline or template function for the whole
program. Renaming the namespaces Eigen and pocketfft is not enough: they use
`std::vector`, and its AVX2 copy can become everybody's. An older processor
then stops with an illegal instruction. The tests `pw_avx2_apart`,
`qm_avx2_apart` and `ml_avx2_apart` read the symbols of the object files.
`ECCE_PW_BASELINE=1` switches AVX2 off; `pw_kernels*` compare both.
