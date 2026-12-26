# ecce-ml: energies, forces and stress of MACE models without PyTorch (#955).
# Builds inside the ECCE tree (add_subdirectory) or on its own:
#     cmake -S src/ml -B build-ml -G Ninja && cmake --build build-ml -j2
#     ctest --test-dir build-ml
cmake_minimum_required(VERSION 3.16)
if(NOT CMAKE_PROJECT_NAME OR CMAKE_PROJECT_NAME STREQUAL "ecce_ml")
  project(ecce_ml CXX C)
  if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
  endif()
  enable_testing()
endif()

include(FetchContent)
set(ECCE_DEPS_WITHOUT_XC ON)  # OpenMP and Eigen only
include(${CMAKE_CURRENT_SOURCE_DIR}/../qm/deps.cmake)

# The layer for graphics cards (docs/ml/gpu.md).
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../gpu ${CMAKE_CURRENT_BINARY_DIR}/gpu)

add_library(ecceml STATIC torchfile.cpp so3.cpp model.cpp evaluator.cpp kernels_base.cpp published.cpp sha256.cpp
  dispersion.cpp gpu_evaluator.cpp gpu_kernels.c)
# util/Filesystem.H, and ghc::filesystem for it below macOS 10.15.
target_include_directories(ecceml PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/../../include ${CMAKE_CURRENT_SOURCE_DIR}/../../third_party)
# D3(BJ), shared with ecce-qm and ecce-pw.
include(${CMAKE_CURRENT_SOURCE_DIR}/../qm/d3/d3.cmake)
target_link_libraries(ecceml PUBLIC Eigen3::Eigen eccegpu PRIVATE ecce_d3)
if(TARGET OpenMP::OpenMP_CXX)
  target_link_libraries(ecceml PUBLIC OpenMP::OpenMP_CXX)
endif()
target_compile_options(ecceml PRIVATE -O3)
# The C file's sums over several blocks are "omp atomic".
if(OpenMP_CXX_FLAGS)
  set_source_files_properties(gpu_kernels.c PROPERTIES COMPILE_OPTIONS "${OpenMP_CXX_FLAGS}")
endif()
# The inner loops a second time for AVX2 + FMA, used when the processor has
# them (kernels.hpp); everything else keeps the platform's baseline, so one
# package runs on every machine.  As in src/qm.
include(CheckCXXSourceCompiles)
set(CMAKE_REQUIRED_FLAGS "-mavx2 -mfma")
check_cxx_source_compiles("#if !defined(__x86_64__) || !defined(__AVX2__)
#error no
#endif
int main() { return __builtin_cpu_supports(\"avx2\"); }" ECCE_ML_CAN_AVX2)
unset(CMAKE_REQUIRED_FLAGS)
if(ECCE_ML_CAN_AVX2)
  target_sources(ecceml PRIVATE kernels_avx2.cpp)
  target_compile_definitions(ecceml PUBLIC ECCE_ML_AVX2)
  set(_ml_avx2 -mavx2 -mfma)
  # GCC does not keep the Windows stack aligned to 32 bytes but spills AVX
  # registers with aligned moves (GCC bug 54412); the assembler makes them
  # unaligned ones.
  if(WIN32)
    list(APPEND _ml_avx2 -Wa,-muse-unaligned-vector-move)
  endif()
  set_source_files_properties(kernels_avx2.cpp PROPERTIES COMPILE_OPTIONS "${_ml_avx2}")
endif()
target_compile_features(ecceml PUBLIC cxx_std_17)
set_target_properties(ecceml PROPERTIES OUTPUT_NAME ecce-ml-lib)

add_executable(ecce-ml main.cpp)
target_link_libraries(ecce-ml PRIVATE ecceml)
if(WIN32)
  target_link_libraries(ecce-ml PRIVATE shell32)
endif()
set_target_properties(ecce-ml PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# --- tests ------------------------------------------------------------------
# Small models with random weights of our own; the numbers are mace-torch's
# (tests/make_reference.py).
set(_ml_data ${CMAKE_CURRENT_SOURCE_DIR}/tests/data)
add_executable(ml_test tests/test_ml.cpp)
target_link_libraries(ml_test PRIVATE ecceml)
add_test(NAME ml_3j COMMAND ml_test 3j ${_ml_data}/w3j.txt)
foreach(_m density scalar tensor)
  add_test(NAME ml_${_m} COMMAND ml_test ${_ml_data}/${_m}.model ${_ml_data}/${_m}.txt)
  set_tests_properties(ml_${_m} PROPERTIES TIMEOUT 300 ENVIRONMENT "OMP_NUM_THREADS=2" PROCESSORS 2)
endforeach()
# The same without the loops for AVX2.
foreach(_m density scalar tensor)
  add_test(NAME ml_${_m}_base COMMAND ml_test ${_ml_data}/${_m}.model ${_ml_data}/${_m}.txt)
  set_tests_properties(ml_${_m}_base PROPERTIES TIMEOUT 300 ENVIRONMENT "OMP_NUM_THREADS=2;ECCE_ML_SIMD=base" PROCESSORS 2)
endforeach()
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME ml_ptx_current COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../gpu/ptx_checksum.py --check ${CMAKE_CURRENT_SOURCE_DIR}/gpu_kernels.c)
endif()
add_test(NAME ml_kernels COMMAND ml_test kernels -)
# The neighbour list kept between steps, and the graphics card's evaluator: its
# kernels on the processor, and on a card where there is one (77 without).
add_executable(ml_card_test tests/test_card.cpp)
target_link_libraries(ml_card_test PRIVATE ecceml)
add_test(NAME ml_neighbours COMMAND ml_card_test list)
foreach(_m density scalar tensor)
  add_test(NAME ml_kept_${_m} COMMAND ml_card_test kept ${_ml_data}/${_m}.model)
  add_test(NAME ml_card_host_${_m} COMMAND ml_card_test host ${_ml_data}/${_m}.model)
  add_test(NAME ml_card_${_m} COMMAND ml_card_test card ${_ml_data}/${_m}.model)
  set_tests_properties(ml_card_${_m} PROPERTIES SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
  set_tests_properties(ml_kept_${_m} ml_card_host_${_m} ml_card_${_m} PROPERTIES TIMEOUT 300 ENVIRONMENT "OMP_NUM_THREADS=2" PROCESSORS 2)
endforeach()
add_test(NAME ml_program COMMAND ecce-ml ${_ml_data}/density.model ${_ml_data}/silicon.xyz --threads 2)
add_test(NAME ml_program_not_a_model COMMAND ecce-ml ${_ml_data}/silicon.xyz ${_ml_data}/silicon.xyz)
set_tests_properties(ml_program_not_a_model PROPERTIES PASS_REGULAR_EXPRESSION "ecce-ml: The model file .* cannot be read.*download it again")
set_tests_properties(ml_program PROPERTIES PASS_REGULAR_EXPRESSION "energy 1[.]6470832[0-9]* eV")
# Damaged models and impossible structures are refused.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME ml_damaged COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/damaged_test.py
           $<TARGET_FILE:ecce-ml> ${_ml_data})
  set_tests_properties(ml_damaged PROPERTIES TIMEOUT 300)
endif()
# Optimisation, dynamics and vibrations: linked into ecce-mlp-driver (src/mlp).
if(TARGET ecce-mlp-driver)
  if(Python3_Interpreter_FOUND)
    add_test(NAME ml_driver COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/driver_test.py
             $<TARGET_FILE:ecce-mlp-driver> $<TARGET_FILE:ecce-ml> ${_ml_data})
    set_tests_properties(ml_driver PROPERTIES TIMEOUT 300 PROCESSORS 2)
  endif()
endif()
add_executable(ml_dispersion_test tests/test_dispersion.cpp)
target_link_libraries(ml_dispersion_test PRIVATE ecceml ecce_d3)
add_test(NAME ml_dispersion COMMAND ml_dispersion_test ${CMAKE_CURRENT_SOURCE_DIR}/../../tests/pw/d3bj_qe.txt
         ${CMAKE_CURRENT_SOURCE_DIR}/../../tests/qm/d3bj_orca.txt ${_ml_data}/d3bj_r2scan_orca.txt)
find_program(ML_PYTHON3 NAMES python3)
if(ML_PYTHON3 AND ECCE_ML_CAN_AVX2 AND CMAKE_NM)
  add_test(NAME ml_avx2_apart COMMAND ${ML_PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/../../tests/pw/avx2_apart.py ${CMAKE_NM} "$<JOIN:$<TARGET_OBJECTS:ecceml>,|>")
endif()
