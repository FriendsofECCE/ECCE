# ecce-pw: small built-in plane-wave DFT code for teaching (#1032): UPF reader
# and form factors (#1184), SCF (#1185), metals (#1187).
# Builds inside the ECCE tree (add_subdirectory) or on its own:
#     cmake -S src/pw -B build-pw -G Ninja && cmake --build build-pw -j2
#     ctest --test-dir build-pw
cmake_minimum_required(VERSION 3.16)
if(NOT CMAKE_PROJECT_NAME OR CMAKE_PROJECT_NAME STREQUAL "ecce_pw")
  project(ecce_pw CXX C)
  if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
  endif()
  enable_testing()
endif()

include(FetchContent)
include(${CMAKE_CURRENT_SOURCE_DIR}/../qm/deps.cmake)
# D3(BJ), shared with ecce-qm.
include(${CMAKE_CURRENT_SOURCE_DIR}/../qm/d3/d3.cmake)

# The layer for graphics cards (docs/pw/gpu.md).
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../gpu ${CMAKE_CURRENT_BINARY_DIR}/gpu)
add_library(eccepw STATIC xml.cpp upf.cpp radial.cpp formfactor.cpp
  cell.cpp fft.cpp basis.cpp ewald.cpp dispersion.cpp xc.cpp hamiltonian.cpp davidson.cpp mixer.cpp smearing.cpp scf.cpp forces.cpp stress.cpp relax.cpp vibration.cpp bandpath.cpp projection.cpp dos.cpp symmetry.cpp
  kernels_base.cpp input.cpp output.cpp gpu_bands.cpp gpu_scf.cpp gpu_kernels.c)
target_include_directories(eccepw PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# System headers: no warnings of ours from them.
target_include_directories(eccepw SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/pocketfft)
target_link_libraries(eccepw PUBLIC Eigen3::Eigen eccegpu PRIVATE ecce_d3 qm_xc)
if(TARGET OpenMP::OpenMP_CXX)
  target_link_libraries(eccepw PUBLIC OpenMP::OpenMP_CXX)
endif()
target_compile_options(eccepw PRIVATE -O3)
if(TARGET OpenMP::OpenMP_CXX)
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
int main() { return __builtin_cpu_supports(\"avx2\"); }" ECCE_PW_CAN_AVX2)
unset(CMAKE_REQUIRED_FLAGS)
if(ECCE_PW_CAN_AVX2)
  target_sources(eccepw PRIVATE kernels_avx2.cpp)
  target_compile_definitions(eccepw PRIVATE ECCE_PW_AVX2)
  set(_pw_avx2 -mavx2 -mfma)
  # GCC does not keep the Windows stack aligned to 32 bytes but spills AVX
  # registers with aligned moves (GCC bug 54412).
  if(WIN32)
    list(APPEND _pw_avx2 -Wa,-muse-unaligned-vector-move)
  endif()
  set_source_files_properties(kernels_avx2.cpp PROPERTIES COMPILE_OPTIONS "${_pw_avx2}")
endif()
# The version in the output is that of the ECCE it comes with.
set(_pw_version_file ${CMAKE_CURRENT_SOURCE_DIR}/../../data/client/config/Version)
file(STRINGS ${_pw_version_file} _pw_version LIMIT_COUNT 1)
string(REGEX REPLACE "^v" "" _pw_version "${_pw_version}")
# In ECCE's tree the top level watches the file; named twice, ninja refuses.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_pw_version_file})
endif()
set_property(SOURCE output.cpp APPEND PROPERTY COMPILE_DEFINITIONS ECCE_PW_VERSION="${_pw_version}")
target_compile_features(eccepw PUBLIC cxx_std_17)
set_target_properties(eccepw PROPERTIES OUTPUT_NAME ecce-pw-lib)

add_executable(ecce-pw main.cpp)
target_link_libraries(ecce-pw PRIVATE eccepw)

# --- tests ------------------------------------------------------------------
get_filename_component(_pw_root "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(_pw_pseudo ${_pw_root}/third_party/pseudodojo)
add_executable(pw_unit_test ${_pw_root}/tests/pw/unit_test.cpp)
target_link_libraries(pw_unit_test PRIVATE eccepw)
add_test(NAME pw_unit COMMAND pw_unit_test ${_pw_pseudo})
# What the AVX2 kernels give against the baseline: each kernel, then a whole run in two processes.
# The graphics card's kernels on the processor, and on a card where there is one (77 without).
add_executable(pw_card_test ${_pw_root}/tests/pw/card_test.cpp)
target_link_libraries(pw_card_test PRIVATE eccepw)
add_test(NAME pw_card_host COMMAND pw_card_test host ${_pw_pseudo})
add_test(NAME pw_card COMMAND pw_card_test card ${_pw_pseudo})
set_tests_properties(pw_card PROPERTIES SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
set_tests_properties(pw_card_host pw_card PROPERTIES TIMEOUT 300 ENVIRONMENT "OMP_NUM_THREADS=2;OMP_WAIT_POLICY=passive" PROCESSORS 2)
add_executable(pw_kernels_test ${_pw_root}/tests/pw/kernels_test.cpp)
target_link_libraries(pw_kernels_test PRIVATE eccepw)
add_test(NAME pw_kernels COMMAND pw_kernels_test kernels)
add_test(NAME pw_kernels_baseline COMMAND pw_kernels_test write ${CMAKE_CURRENT_BINARY_DIR}/pw_kernels.bin ${_pw_pseudo})
add_test(NAME pw_kernels_run COMMAND pw_kernels_test compare ${CMAKE_CURRENT_BINARY_DIR}/pw_kernels.bin ${_pw_pseudo})
add_test(NAME pw_single_run COMMAND pw_kernels_test single ${CMAKE_CURRENT_BINARY_DIR}/pw_kernels.bin ${_pw_pseudo})
set_tests_properties(pw_kernels_baseline PROPERTIES FIXTURES_SETUP pw_kernels ENVIRONMENT "ECCE_PW_BASELINE=1;ECCE_PW_SINGLE=0;OMP_NUM_THREADS=2" PROCESSORS 2)
set_tests_properties(pw_kernels_run PROPERTIES FIXTURES_REQUIRED pw_kernels ENVIRONMENT "ECCE_PW_SINGLE=0;OMP_NUM_THREADS=2" PROCESSORS 2)
set_tests_properties(pw_single_run PROPERTIES FIXTURES_REQUIRED pw_kernels ENVIRONMENT "ECCE_PW_SINGLE=1;OMP_NUM_THREADS=2" PROCESSORS 2)
add_executable(pw_scf_unit_test ${_pw_root}/tests/pw/scf_unit_test.cpp)
target_link_libraries(pw_scf_unit_test PRIVATE eccepw)
add_test(NAME pw_scf_unit COMMAND pw_scf_unit_test ${_pw_pseudo})
add_executable(pw_stress_test ${_pw_root}/tests/pw/stress_test.cpp)
target_link_libraries(pw_stress_test PRIVATE eccepw)
add_test(NAME pw_stress COMMAND pw_stress_test ${_pw_pseudo})
set_tests_properties(pw_stress PROPERTIES TIMEOUT 600 ENVIRONMENT "OMP_NUM_THREADS=2" PROCESSORS 2)
add_executable(pw_dispersion_test ${_pw_root}/tests/pw/dispersion_test.cpp)
target_link_libraries(pw_dispersion_test PRIVATE eccepw ecce_d3)
add_test(NAME pw_dispersion COMMAND pw_dispersion_test ${_pw_pseudo} ${_pw_root}/tests/pw/d3bj_qe.txt ${_pw_root}/tests/qm/d3bj_orca.txt)
add_executable(pw_relax_test ${_pw_root}/tests/pw/relax_test.cpp)
target_link_libraries(pw_relax_test PRIVATE eccepw)
add_test(NAME pw_relax_unit COMMAND pw_relax_test ${_pw_pseudo})
add_test(NAME pw_relax_unit_double COMMAND pw_relax_test ${_pw_pseudo})
set_tests_properties(pw_relax_unit PROPERTIES ENVIRONMENT "OMP_NUM_THREADS=2" PROCESSORS 2)
set_tests_properties(pw_relax_unit_double PROPERTIES ENVIRONMENT "ECCE_PW_SINGLE=0;OMP_NUM_THREADS=2" PROCESSORS 2)
add_executable(pw_vibration_test ${_pw_root}/tests/pw/vibration_test.cpp)
target_link_libraries(pw_vibration_test PRIVATE eccepw)
add_test(NAME pw_vibration_unit COMMAND pw_vibration_test ${_pw_pseudo})
set_tests_properties(pw_vibration_unit PROPERTIES ENVIRONMENT "OMP_NUM_THREADS=2" PROCESSORS 2)
find_program(PW_PYTHON3 NAMES python3)
if(PW_PYTHON3)
  add_test(NAME pw_ptx_current COMMAND ${PW_PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/../gpu/ptx_checksum.py --check ${CMAKE_CURRENT_SOURCE_DIR}/gpu_kernels.c)
  # Whole runs with the card's kernels on the processor, with failures at every stage.
  add_test(NAME pw_card_runs COMMAND ${PW_PYTHON3} ${_pw_root}/tests/pw/run_tests.py $<TARGET_FILE:ecce-pw> ${_pw_pseudo} card host)
  set_tests_properties(pw_card_runs PROPERTIES TIMEOUT 1200 ENVIRONMENT "OMP_NUM_THREADS=2;OMP_WAIT_POLICY=passive" PROCESSORS 2)
  if(ECCE_PW_CAN_AVX2 AND CMAKE_NM)
    add_test(NAME pw_avx2_apart COMMAND ${PW_PYTHON3} ${_pw_root}/tests/pw/avx2_apart.py ${CMAKE_NM} "$<JOIN:$<TARGET_OBJECTS:eccepw>,|>")
  endif()
  # files: every bundled file; reference: the local potential of Si and Cu
  # crystals against stored Quantum ESPRESSO values; scf_reference: energies and
  # bands against stored pw.x runs; the other scf tests: see run_tests.py.
  foreach(_t files reference spin spin_reference scf_reference scf_invariance scf_cutoff scf_input symmetry symmetry_dos_relax bands bands_reference dos dos_parts dos_electrons dos_reference metals metals_reference
             forces forces_reference stress_reference relax relax_cell relax_reference vibrations charge tight compute_on)
    add_test(NAME pw_${_t} COMMAND ${PW_PYTHON3} ${_pw_root}/tests/pw/run_tests.py
             $<TARGET_FILE:ecce-pw> ${_pw_pseudo} ${_t})
  endforeach()
  # 77: the file of pw.x numbers has not been made yet
  set_tests_properties(pw_spin_reference pw_bands_reference pw_dos_reference pw_forces_reference pw_stress_reference pw_relax_reference PROPERTIES SKIP_RETURN_CODE 77)
  set_tests_properties(pw_scf_reference pw_scf_invariance pw_scf_cutoff pw_scf_input pw_symmetry pw_symmetry_dos_relax pw_bands pw_bands_reference pw_dos pw_dos_parts pw_dos_electrons pw_dos_reference pw_metals pw_metals_reference
    pw_forces pw_forces_reference pw_stress_reference pw_relax pw_relax_cell pw_relax_reference pw_vibrations pw_charge PROPERTIES
    TIMEOUT 600 ENVIRONMENT "OMP_NUM_THREADS=2" PROCESSORS 2)
endif()
