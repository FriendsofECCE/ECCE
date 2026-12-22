# ecce-qm: small built-in HF/DFT engine for teaching molecules.
# Builds inside the ECCE tree (add_subdirectory) or on its own:
#     cmake -S src/qm -B build-qm -G Ninja && cmake --build build-qm -j2
#     ctest --test-dir build-qm
cmake_minimum_required(VERSION 3.16)
if(NOT CMAKE_PROJECT_NAME OR CMAKE_PROJECT_NAME STREQUAL "ecce_qm")
  project(ecce_qm CXX C)
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
  endif()
  enable_testing()
  set(ECCE_QM_STANDALONE ON)
endif()

include(FetchContent)
# The fetched projects ask for CMake < 3.5, which CMake 4 (macOS and MSYS2
# runners) refuses.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
# Static dependencies built into ecce-qm; their headers and libraries are not
# part of any package (EXCLUDE_FROM_ALL also drops their install rules).
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.28)
  set(_qm_fc_exclude EXCLUDE_FROM_ALL)
else()
  set(_qm_fc_exclude)
endif()
# Apple's compiler understands the OpenMP pragmas but ships no runtime.  Its
# static library (packaging/macos/build-deps.sh) goes into ecce-qm itself, so
# the app has no dylib to find, rewrite and sign, and Homebrew's, built for
# the build machine's macOS only, is never picked up.
if(APPLE AND NOT TARGET OpenMP::OpenMP_CXX)
  find_library(ECCE_QM_LIBOMP NAMES libomp.a)
  find_path(ECCE_QM_LIBOMP_INCLUDE NAMES omp.h)
  if(ECCE_QM_LIBOMP AND ECCE_QM_LIBOMP_INCLUDE)
    add_library(OpenMP::OpenMP_CXX INTERFACE IMPORTED)
    set_target_properties(OpenMP::OpenMP_CXX PROPERTIES
      INTERFACE_COMPILE_OPTIONS "SHELL:-Xpreprocessor -fopenmp"
      INTERFACE_INCLUDE_DIRECTORIES "${ECCE_QM_LIBOMP_INCLUDE}"
      INTERFACE_LINK_LIBRARIES "${ECCE_QM_LIBOMP}")
    message(STATUS "ecce-qm: static OpenMP runtime ${ECCE_QM_LIBOMP}")
    # The runtime is redistributed inside ecce-qm, so its licence goes along.
    if(NOT ECCE_QM_STANDALONE)
      install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/libomp/LICENSE.TXT
              DESTINATION doc/licenses RENAME libomp-LICENSE.TXT COMPONENT client)
    endif()
  endif()
endif()
if(NOT TARGET OpenMP::OpenMP_CXX)
  find_package(OpenMP COMPONENTS CXX)
endif()
option(ECCE_QM_REQUIRE_OPENMP "Stop the configuration when ecce-qm would run on one core" OFF)
if(ECCE_QM_REQUIRE_OPENMP AND NOT TARGET OpenMP::OpenMP_CXX)
  message(FATAL_ERROR "ecce-qm: no OpenMP, so it would run on one core (macOS: packaging/macos/build-deps.sh builds libomp.a)")
endif()

# --- Eigen (header only, MPL-2.0) ------------------------------------------
find_package(Eigen3 3.3 CONFIG QUIET)
if(NOT TARGET Eigen3::Eigen)
  FetchContent_Declare(eigen
    GIT_REPOSITORY https://gitlab.com/libeigen/eigen.git
    GIT_TAG 3.4.0 GIT_SHALLOW ON ${_qm_fc_exclude})
  set(EIGEN_BUILD_DOC OFF)
  # Eigen 3.4 asks for CMake 3.5, so its option(BUILD_TESTING) would ignore
  # this OFF and add its ~1000 own tests to ctest
  set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
  set(BUILD_TESTING OFF)
  set(EIGEN_BUILD_PKGCONFIG OFF)
  FetchContent_MakeAvailable(eigen)
endif()

# --- libxc (MPL-2.0): system package if present, else vendored -------------
# Debian: apt install libxc-dev
find_package(PkgConfig QUIET)
set(_have_xc OFF)
if(PkgConfig_FOUND AND NOT ECCE_QM_VENDOR_LIBXC)
  pkg_check_modules(XC IMPORTED_TARGET libxc>=5.1)
  if(XC_FOUND)
    add_library(qm_xc INTERFACE)
    target_link_libraries(qm_xc INTERFACE PkgConfig::XC)
    set(_have_xc ON)
    message(STATUS "ecce-qm: using system libxc ${XC_VERSION}")
  endif()
endif()
if(NOT _have_xc)
  message(STATUS "ecce-qm: system libxc not found, vendoring libxc 7.0.0")
  FetchContent_Declare(libxc
    GIT_REPOSITORY https://gitlab.com/libxc/libxc.git
    GIT_TAG 7.0.0 GIT_SHALLOW ON ${_qm_fc_exclude})
  set(BUILD_SHARED_LIBS OFF)
  set(BUILD_TESTING OFF)
  set(ENABLE_FORTRAN OFF)
  set(ENABLE_PYTHON OFF)
  set(ENABLE_XHOST OFF)
  set(DISABLE_FXC OFF)  # the analytic DFT Hessian needs the kernel
  set(DISABLE_KXC ON)
  set(DISABLE_LXC ON)
  FetchContent_MakeAvailable(libxc)
  add_library(qm_xc INTERFACE)
  target_link_libraries(qm_xc INTERFACE xc)
  target_include_directories(qm_xc INTERFACE
    ${libxc_BINARY_DIR}/src ${libxc_BINARY_DIR} ${libxc_SOURCE_DIR}/src)
endif()

# --- libcint (Apache-2.0): not packaged in Debian, always vendored ---------
FetchContent_Declare(libcint
  GIT_REPOSITORY https://github.com/sunqm/libcint.git
  GIT_TAG v6.1.3 GIT_SHALLOW ON ${_qm_fc_exclude}
  PATCH_COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/patch_libcint.cmake)
set(ENABLE_STATIC ON)
set(WITH_RANGE_COULOMB OFF)
set(BUILD_MARCH_NATIVE OFF)
FetchContent_MakeAvailable(libcint)

# --- D3 reference data: converted at build time from the unchanged
# simple-dftd3/mctc-lib files (third_party/simple-dftd3-data) --------------
get_filename_component(_d3_data "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/simple-dftd3-data" ABSOLUTE)
add_executable(qm_d3_data_gen tools/d3_data_gen.cpp)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/d3_data.inc
  COMMAND qm_d3_data_gen ${_d3_data}/reference.f90 ${_d3_data}/r4r2.f90
          ${_d3_data}/mctc-lib/covrad.f90 ${CMAKE_CURRENT_BINARY_DIR}/d3_data.inc
  DEPENDS qm_d3_data_gen ${_d3_data}/reference.f90 ${_d3_data}/r4r2.f90 ${_d3_data}/mctc-lib/covrad.f90
  COMMENT "Converting the D3 reference data")

# --- the library and the command line tool ---------------------------------
add_library(eccems STATIC
  molecule.cpp basislib.cpp basis.cpp integrals.cpp df.cpp ao.cpp kernels_base.cpp grid.cpp xc.cpp
  scf.cpp charges.cpp gradient.cpp hessian.cpp optimizer.cpp tscheck.cpp tspath.cpp irc.cpp vibration.cpp polar.cpp localise.cpp solvent.cpp input.cpp output.cpp d3.cpp atom.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/d3_data.inc)
target_include_directories(eccems PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${libcint_SOURCE_DIR}/include
  PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../../include)
target_link_libraries(eccems PUBLIC Eigen3::Eigen cint qm_xc)
if(TARGET OpenMP::OpenMP_CXX)
  target_link_libraries(eccems PUBLIC OpenMP::OpenMP_CXX)
endif()
# The inner loops of the grid a second time for AVX2 + FMA, used when the
# processor has them (kernels.hpp); everything else keeps the platform's
# baseline, so one package runs on every machine.
include(CheckCXXSourceCompiles)
set(CMAKE_REQUIRED_FLAGS "-mavx2 -mfma")
check_cxx_source_compiles("#if !defined(__x86_64__) || !defined(__AVX2__)
#error no
#endif
int main() { return __builtin_cpu_supports(\"avx2\"); }" ECCE_QM_CAN_AVX2)
unset(CMAKE_REQUIRED_FLAGS)
set_source_files_properties(kernels_base.cpp PROPERTIES COMPILE_OPTIONS "-O3")
if(ECCE_QM_CAN_AVX2)
  target_sources(eccems PRIVATE kernels_avx2.cpp)
  target_compile_definitions(eccems PUBLIC ECCE_QM_AVX2)
  set(_avx2 -O3 -mavx2 -mfma)
  # GCC does not keep the Windows stack aligned to 32 bytes but spills AVX
  # registers with aligned moves (GCC bug 54412); the assembler makes them
  # unaligned ones.
  if(WIN32)
    list(APPEND _avx2 -Wa,-muse-unaligned-vector-move)
  endif()
  set_source_files_properties(kernels_avx2.cpp PROPERTIES COMPILE_OPTIONS "${_avx2}")
endif()
set_target_properties(eccems PROPERTIES POSITION_INDEPENDENT_CODE ON OUTPUT_NAME ecce-qm-lib)
get_filename_component(_ecce_root "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
target_compile_definitions(eccems PRIVATE
  ECCE_QM_DEFAULT_BASIS_DIR="${_ecce_root}/data/admin/basissets")

add_executable(ecce-qm main.cpp results_h5.cpp)
target_link_libraries(ecce-qm PRIVATE eccems)
# results.h5 (#690): the same layout and checks as ECCE's own writer, from
# the sources eccetdat uses; only inside the ECCE tree with HDF5.
if(ECCE_HAVE_RESULTSH5)
  set(_qm_r5 ${_ecce_root}/src/tdat/resultsh5/ResultsBasis.C ${_ecce_root}/src/tdat/resultsh5/ResultsH5Io.C
             ${_ecce_root}/src/tdat/chemistry/EspField.C ${_ecce_root}/src/tdat/chemistry/CoulombIntegrals.C)
  set_source_files_properties(${_qm_r5} PROPERTIES LANGUAGE CXX)
  target_sources(ecce-qm PRIVATE ${_qm_r5})
  target_include_directories(ecce-qm PRIVATE ${_ecce_root}/include ${_ecce_root}/src/tdat/resultsh5 ${HDF5_INCLUDE_DIRS})
  target_compile_definitions(ecce-qm PRIVATE ECCE_QM_RESULTS_H5)
  target_link_libraries(ecce-qm PRIVATE ${HDF5_LIBRARIES})
endif()
# Shipped stripped on every platform (the debug info of the fetched libraries
# makes it 150 MB otherwise).
if(APPLE)
  target_link_options(ecce-qm PRIVATE -Wl,-S -Wl,-x)
else()
  target_link_options(ecce-qm PRIVATE -s)
endif()

# --- tests (oracle numbers: tests/qm/oracle.json, see tests/qm/gen_oracle.py) ---
set(_qm_tests ${_ecce_root}/tests/qm)
add_executable(qm_unit_test ${_qm_tests}/unit_test.cpp)
target_link_libraries(qm_unit_test PRIVATE eccems)
add_test(NAME qm_unit COMMAND qm_unit_test ${_ecce_root}/data/admin/basissets)
add_executable(qm_dft_hessian_check EXCLUDE_FROM_ALL ${_qm_tests}/dft_hessian_check.cpp)
target_link_libraries(qm_dft_hessian_check PRIVATE eccems)
add_executable(qm_d3_test ${_qm_tests}/d3_test.cpp)
target_link_libraries(qm_d3_test PRIVATE eccems)
add_test(NAME qm_d3 COMMAND qm_d3_test ${_qm_tests}/d3bj_orca.txt)
add_executable(qm_opt_translation_test ${_qm_tests}/opt_translation_test.cpp)
target_link_libraries(qm_opt_translation_test PRIVATE eccems)
add_test(NAME qm_opt_translation COMMAND qm_opt_translation_test)
# Transition-state search from both ends (#1480): the path, without energies.
add_executable(qm_ts_path_test ${_qm_tests}/tspath_test.cpp)
target_link_libraries(qm_ts_path_test PRIVATE eccems)
add_test(NAME qm_ts_path COMMAND qm_ts_path_test)
add_executable(qm_df_hessian_test ${_qm_tests}/df_hessian_test.cpp)
target_link_libraries(qm_df_hessian_test PRIVATE eccems)
add_test(NAME qm_fitted_hessian COMMAND qm_df_hessian_test ${_ecce_root}/data/admin/basissets)
set_tests_properties(qm_fitted_hessian PROPERTIES TIMEOUT 1800)
find_program(QM_PYTHON3 NAMES python3)
if(QM_PYTHON3)
  add_test(NAME qm_scf_quick COMMAND ${QM_PYTHON3} ${_qm_tests}/run_tests.py $<TARGET_FILE:ecce-qm> --quick)
  add_test(NAME qm_scf COMMAND ${QM_PYTHON3} ${_qm_tests}/run_tests.py $<TARGET_FILE:ecce-qm>)
  # Valence orbital order of the lab diatomics at the Structure Library's
  # bond lengths; exits 77 (skip) without ecce-qm.
  add_test(NAME qm_diatomic_order COMMAND ${QM_PYTHON3} ${_qm_tests}/diatomic_order_test.py
           $<TARGET_FILE:ecce-qm> ${_ecce_root}/data/admin/basissets)
  set_tests_properties(qm_diatomic_order PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  # Loewdin, CHELPG and Merz-Kollman charges against ORCA and Gaussian 16;
  # exits 77 (skip) when neither is installed.
  # Restricted open-shell atoms H-Ar, Ca-Cu converge, above the UHF/UKS energy (#790).
  add_test(NAME qm_roks_atoms COMMAND ${QM_PYTHON3} ${_qm_tests}/roks_atoms_test.py
           $<TARGET_FILE:ecce-qm> ${_ecce_root}/data/admin/basissets)
  set_tests_properties(qm_roks_atoms PROPERTIES TIMEOUT 1800)
  # Atoms that stopped at the last cycle, with one thread and with three (#797).
  add_test(NAME qm_free_atoms COMMAND ${QM_PYTHON3} ${_qm_tests}/free_atoms_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_free_atoms PROPERTIES TIMEOUT 600)
  add_test(NAME qm_ghost COMMAND ${QM_PYTHON3} ${_qm_tests}/ghost_test.py
           $<TARGET_FILE:ecce-qm> ${_ecce_root}/data/admin/basissets)
  set_tests_properties(qm_ghost PROPERTIES TIMEOUT 600)
  add_test(NAME qm_charges COMMAND ${QM_PYTHON3} ${_qm_tests}/charges_test.py $<TARGET_FILE:ecce-qm>)
  add_test(NAME qm_charges_deck COMMAND ${QM_PYTHON3} ${_qm_tests}/charges_deck_test.py)
  set_tests_properties(qm_charges PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
  # Analytic gradient against finite differences, and optimisations against
  # ORCA (tests/qm/opt_oracle.json); the full lists run without --quick.
  add_test(NAME qm_gradient_quick COMMAND ${QM_PYTHON3} ${_qm_tests}/gradient_test.py $<TARGET_FILE:ecce-qm> --quick)
  add_test(NAME qm_opt_quick COMMAND ${QM_PYTHON3} ${_qm_tests}/opt_test.py $<TARGET_FILE:ecce-qm> --quick)
  add_test(NAME qm_gradient COMMAND ${QM_PYTHON3} ${_qm_tests}/gradient_test.py $<TARGET_FILE:ecce-qm>)
  add_test(NAME qm_opt COMMAND ${QM_PYTHON3} ${_qm_tests}/opt_test.py $<TARGET_FILE:ecce-qm>)
  # Density fitting (#1472): energies against ORCA's RI-JK and the exact ones,
  # the fitted gradient against finite differences of the fitted energy.
  add_test(NAME qm_density_fitting COMMAND ${QM_PYTHON3} ${_qm_tests}/df_test.py $<TARGET_FILE:ecce-qm>)
  add_test(NAME qm_df_deck COMMAND ${QM_PYTHON3} ${_qm_tests}/df_deck_test.py $<TARGET_FILE:ecce-qm>)
  add_test(NAME qm_gradient_fitted COMMAND ${QM_PYTHON3} ${_qm_tests}/gradient_test.py $<TARGET_FILE:ecce-qm> --quick --fit)
  set_tests_properties(qm_density_fitting qm_df_deck qm_gradient_fitted PROPERTIES TIMEOUT 3600)
  # The fast paths of the DFT grid (AVX2 loops, small grid for the first SCF
  # cycles, threads) against the plain one (#1473).
  add_test(NAME qm_grid_speed COMMAND ${QM_PYTHON3} ${_qm_tests}/grid_speed_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_grid_speed PROPERTIES TIMEOUT 1800)
  # The small first grid finds the state of the plain SCF and ends whenever it
  # does: difficult closed shells, from atoms and from stored orbitals.
  add_test(NAME qm_state_sweep COMMAND ${QM_PYTHON3} ${_qm_tests}/state_sweep.py $<TARGET_FILE:ecce-qm> --fit)
  set_tests_properties(qm_state_sweep PROPERTIES TIMEOUT 3600 PROCESSORS 4)
  # A second start at a small gap reaches the lower of two solutions, at the
  # first geometry only.
  add_test(NAME qm_second_start COMMAND ${QM_PYTHON3} ${_qm_tests}/second_start_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_second_start PROPERTIES TIMEOUT 1200 PROCESSORS 4)
  # Frequencies, IR intensities and thermochemistry against ORCA
  # (tests/qm/freq_oracle.json), ROHF O2 against its energy curvature.
  add_test(NAME qm_freq_quick COMMAND ${QM_PYTHON3} ${_qm_tests}/freq_test.py $<TARGET_FILE:ecce-qm> --quick)
  add_test(NAME qm_freq COMMAND ${QM_PYTHON3} ${_qm_tests}/freq_test.py $<TARGET_FILE:ecce-qm>)
  # Static polarisability (finite field) against ORCA and NWChem, Raman
  # activities and depolarisation ratios against ORCA (tests/qm/polar_oracle.json,
  # raman_oracle.json); the deck test needs no engine.
  add_test(NAME qm_raman_quick COMMAND ${QM_PYTHON3} ${_qm_tests}/raman_test.py $<TARGET_FILE:ecce-qm> --quick)
  add_test(NAME qm_raman COMMAND ${QM_PYTHON3} ${_qm_tests}/raman_test.py $<TARGET_FILE:ecce-qm>)
  # The ECCE-QM basis list: the deck ai.ecceqm writes and the bare name agree
  # with each other and with ORCA.
  add_test(NAME qm_basis_deck COMMAND ${QM_PYTHON3} ${_qm_tests}/basis_deck_test.py $<TARGET_FILE:ecce-qm>)
  # The Basis Set Tool: a library basis outside the quick-pick list, written
  # as basis_data, gives the same energy as its bare library name.
  add_test(NAME qm_basis_set_tool COMMAND ${QM_PYTHON3} ${_qm_tests}/basis_set_tool_test.py $<TARGET_FILE:ecce-qm>)
  # CPCM solvation energies against ORCA (oracle numbers in the script).
  add_test(NAME qm_solvent COMMAND ${QM_PYTHON3} ${_qm_tests}/solvent_test.py $<TARGET_FILE:ecce-qm>)
  add_test(NAME qm_raman_deck COMMAND ${QM_PYTHON3} ${_qm_tests}/raman_deck_test.py)
  add_test(NAME qm_localise_deck COMMAND ${QM_PYTHON3} ${_qm_tests}/localise_deck_test.py)
  set_tests_properties(qm_raman_quick PROPERTIES TIMEOUT 1800)
  set_tests_properties(qm_raman PROPERTIES TIMEOUT 7200)
  # Constrained optimisation with a dummy atom (NH3 + X, fixed X-N-H angles)
  # against NWChem, bond and angle constraints against ORCA; exits 77 (skip)
  # when neither is installed.
  add_test(NAME qm_constraints COMMAND ${QM_PYTHON3} ${_qm_tests}/constraint_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_constraints PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
  # Relaxed scans (#450) against ORCA (tests/qm/scan_oracle.json), and the
  # parser keys made of them; the full list adds B3LYP ethane and UHF H2.
  add_test(NAME qm_scan_quick COMMAND ${QM_PYTHON3} ${_qm_tests}/scan_test.py $<TARGET_FILE:ecce-qm> --quick)
  add_test(NAME qm_scan COMMAND ${QM_PYTHON3} ${_qm_tests}/scan_test.py $<TARGET_FILE:ecce-qm>)
  # point_orbitals no: no per-point orbital blocks in a scan or IRC (#1114).
  add_test(NAME qm_point_orbitals COMMAND ${QM_PYTHON3} ${_qm_tests}/point_orbitals_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_point_orbitals PROPERTIES TIMEOUT 300)
  add_test(NAME qm_scan_deck COMMAND ${QM_PYTHON3} ${_qm_tests}/scan_deck_test.py $<TARGET_FILE:ecce-qm>)
  # Transition-state search (#452): HCN <-> HNC against ORCA OptTS (tests/qm/ts_oracle.json).
  add_test(NAME qm_ts_quick COMMAND ${QM_PYTHON3} ${_qm_tests}/ts_test.py $<TARGET_FILE:ecce-qm> --quick)
  add_test(NAME qm_ts COMMAND ${QM_PYTHON3} ${_qm_tests}/ts_test.py $<TARGET_FILE:ecce-qm>)
  # The same from several slightly moved scan points (#509, #1474).
  add_test(NAME qm_ts_scanpoint COMMAND ${QM_PYTHON3} ${_qm_tests}/ts_scanpoint_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_ts_scanpoint PROPERTIES TIMEOUT 1200)
  # From reactant and product (#1480), against a search from a known structure.
  add_test(NAME qm_ts_two_ends COMMAND ${QM_PYTHON3} ${_qm_tests}/ts_two_ends_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_ts_two_ends PROPERTIES TIMEOUT 600)
  # IRC (#452 stage 2): HCN <-> HNC against ORCA's IRC (tests/qm/irc_oracle.json).
  add_test(NAME qm_irc COMMAND ${QM_PYTHON3} ${_qm_tests}/irc_test.py $<TARGET_FILE:ecce-qm> --quick)
  set_tests_properties(qm_irc PROPERTIES TIMEOUT 600)
  # IRC from a start a little off the saddle: the two ends must differ (#764).
  add_test(NAME qm_irc_offset COMMAND ${QM_PYTHON3} ${_qm_tests}/irc_offset_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_irc_offset PROPERTIES TIMEOUT 300)
  # Cl- + CH3Br from a start off the saddle: ends are the two different complexes (#764).
  add_test(NAME qm_irc_sn2 COMMAND ${QM_PYTHON3} ${_qm_tests}/irc_sn2_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_irc_sn2 PROPERTIES TIMEOUT 600)
  set_tests_properties(qm_ts_quick PROPERTIES TIMEOUT 600)
  set_tests_properties(qm_ts PROPERTIES TIMEOUT 3600)
  set_tests_properties(qm_scan_quick PROPERTIES TIMEOUT 1800)
  set_tests_properties(qm_scan PROPERTIES TIMEOUT 7200)
  set_tests_properties(qm_freq_quick PROPERTIES TIMEOUT 1800)
  set_tests_properties(qm_freq PROPERTIES TIMEOUT 7200)
  set_tests_properties(qm_gradient_quick qm_opt_quick PROPERTIES TIMEOUT 1800)
  set_tests_properties(qm_gradient qm_opt PROPERTIES TIMEOUT 7200)
  set_tests_properties(qm_scf_quick PROPERTIES TIMEOUT 3600)
  set_tests_properties(qm_scf PROPERTIES TIMEOUT 7200)
endif()
