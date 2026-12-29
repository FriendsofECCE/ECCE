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
# OpenMP, Eigen, libxc (target qm_xc).
include(${CMAKE_CURRENT_SOURCE_DIR}/deps.cmake)
# The OpenMP runtime is redistributed inside ecce-qm, so its licence goes along.
if(ECCE_QM_STATIC_LIBOMP AND NOT ECCE_QM_STANDALONE)
  install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/libomp/LICENSE.TXT
          DESTINATION doc/licenses RENAME libomp-LICENSE.TXT COMPONENT client)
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

# D3(BJ) dispersion (target ecce_d3), shared with ecce-pw.
include(${CMAKE_CURRENT_SOURCE_DIR}/d3/d3.cmake)
# The layer for graphics cards (docs/pw/gpu.md).
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../gpu ${CMAKE_CURRENT_BINARY_DIR}/gpu)

# --- the library and the command line tool ---------------------------------
include(${CMAKE_CURRENT_SOURCE_DIR}/geom.cmake)
add_library(eccems STATIC
  basislib.cpp basis.cpp ecp.cpp integrals.cpp df.cpp ao.cpp kernels_base.cpp grid.cpp xc.cpp
  scf.cpp align.cpp charges.cpp gradient.cpp hessian.cpp polar.cpp excited.cpp localise.cpp solvent.cpp input.cpp output.cpp d3.cpp atom.cpp mp2.cpp
  card.cpp gpu_kernels.c)
target_include_directories(eccems PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${libcint_SOURCE_DIR}/include
  PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../../include)
target_link_libraries(eccems PUBLIC eccegeom ecce_d3 Eigen3::Eigen cint qm_xc PRIVATE eccegpu)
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
# The orbitals of a restricted open shell give back its density (#1546).
add_executable(qm_rohf_spaces_test ${_qm_tests}/rohf_spaces_test.cpp)
target_link_libraries(qm_rohf_spaces_test PRIVATE eccems)
add_test(NAME qm_rohf_spaces COMMAND qm_rohf_spaces_test ${_ecce_root}/data/admin/basissets)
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
  if(ECCE_QM_CAN_AVX2 AND CMAKE_NM)
    add_test(NAME qm_avx2_apart COMMAND ${QM_PYTHON3} ${_qm_tests}/../pw/avx2_apart.py ${CMAKE_NM} "$<JOIN:$<TARGET_OBJECTS:eccems>,|>")
  endif()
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
  # Linear molecules: analytic against numerical frequencies, one to four threads.
  add_test(NAME qm_linear_hessian COMMAND ${QM_PYTHON3} ${_qm_tests}/linear_hessian_test.py
           $<TARGET_FILE:ecce-qm> ${_ecce_root}/data/admin/basissets)
  set_tests_properties(qm_linear_hessian PROPERTIES TIMEOUT 1200)
  # Weak bonds and heavy atoms: the grid moves with the atoms in the analytic Hessian too.
  add_test(NAME qm_weak_hessian COMMAND ${QM_PYTHON3} ${_qm_tests}/weak_hessian_test.py
           $<TARGET_FILE:ecce-qm> ${_ecce_root}/data/admin/basissets)
  set_tests_properties(qm_weak_hessian PROPERTIES TIMEOUT 900)
  add_test(NAME qm_ghost COMMAND ${QM_PYTHON3} ${_qm_tests}/ghost_test.py
           $<TARGET_FILE:ecce-qm> ${_ecce_root}/data/admin/basissets)
  set_tests_properties(qm_ghost PROPERTIES TIMEOUT 600)
  add_test(NAME qm_ecp COMMAND ${QM_PYTHON3} ${_qm_tests}/ecp/ecp_test.py
           $<TARGET_FILE:ecce-qm> ${_ecce_root}/data/admin/basissets)
  set_tests_properties(qm_ecp PROPERTIES TIMEOUT 900)
  add_test(NAME qm_ecp_freq COMMAND ${QM_PYTHON3} ${_qm_tests}/ecp/ecp_freq_test.py
           $<TARGET_FILE:ecce-qm> ${_ecce_root}/data/admin/basissets)
  set_tests_properties(qm_ecp_freq PROPERTIES TIMEOUT 900)
  add_test(NAME qm_charges COMMAND ${QM_PYTHON3} ${_qm_tests}/charges_test.py $<TARGET_FILE:ecce-qm>)
  add_test(NAME qm_scf_trace COMMAND ${QM_PYTHON3} ${_qm_tests}/scf_trace_test.py $<TARGET_FILE:ecce-qm>)
  add_test(NAME qm_scf_trace_deck COMMAND ${QM_PYTHON3} ${_qm_tests}/scf_trace_deck_test.py)
  add_test(NAME qm_bond_orders COMMAND ${QM_PYTHON3} ${_qm_tests}/bond_orders_test.py $<TARGET_FILE:ecce-qm> --slow)
  set_tests_properties(qm_bond_orders PROPERTIES TIMEOUT 600)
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
  add_test(NAME qm_scf_cycles COMMAND ${QM_PYTHON3} ${_qm_tests}/scf_cycles_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_scf_cycles PROPERTIES TIMEOUT 600)
  # Restricted open shell of a high-spin ion; stability check beyond Ar (#1546).
  add_test(NAME qm_rohf_metal COMMAND ${QM_PYTHON3} ${_qm_tests}/rohf_metal_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_rohf_metal PROPERTIES TIMEOUT 600)
  add_test(NAME qm_stability COMMAND ${QM_PYTHON3} ${_qm_tests}/stability_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_stability PROPERTIES TIMEOUT 600)
  add_test(NAME qm_single_precision COMMAND ${QM_PYTHON3} ${_qm_tests}/single_precision_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_single_precision PROPERTIES TIMEOUT 900)
  add_test(NAME qm_ptx_current COMMAND ${QM_PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/../gpu/ptx_checksum.py --check ${CMAKE_CURRENT_SOURCE_DIR}/gpu_kernels.c)
  # The small first grid finds the state of the plain SCF and ends whenever it
  # does: difficult closed shells, from atoms and from stored orbitals.
  add_test(NAME qm_state_sweep COMMAND ${QM_PYTHON3} ${_qm_tests}/state_sweep.py $<TARGET_FILE:ecce-qm> --fit)
  set_tests_properties(qm_state_sweep PROPERTIES TIMEOUT 3600 PROCESSORS 4)
  # A second start at a small gap reaches the lower of two solutions, at the
  # first geometry only.
  # An ensemble refined in one run: runtypes refine_energy and refine_opt (#1590).
  add_test(NAME qm_refine COMMAND ${QM_PYTHON3} ${_qm_tests}/refine_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_refine PROPERTIES TIMEOUT 600)
  add_test(NAME qm_second_start COMMAND ${QM_PYTHON3} ${_qm_tests}/second_start_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_second_start PROPERTIES TIMEOUT 1200 PROCESSORS 4)
  # guess_mix: the broken-symmetry singlet where it is lower, also along a run.
  add_test(NAME qm_broken_symmetry COMMAND ${QM_PYTHON3} ${_qm_tests}/broken_symmetry_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_broken_symmetry PROPERTIES TIMEOUT 900 PROCESSORS 4)
  add_test(NAME qm_broken_symmetry_deck COMMAND ${QM_PYTHON3} ${_qm_tests}/broken_symmetry_deck_test.py)
  add_test(NAME qm_range_separated_deck COMMAND ${QM_PYTHON3} ${_qm_tests}/range_separated_deck_test.py)
  add_test(NAME qm_meta_gga_deck COMMAND ${QM_PYTHON3} ${_qm_tests}/meta_gga_deck_test.py)
  add_test(NAME qm_mp2_deck COMMAND ${QM_PYTHON3} ${_qm_tests}/mp2_deck_test.py)
  # Frequencies, IR intensities and thermochemistry against ORCA
  # (tests/qm/freq_oracle.json), ROHF O2 against its energy curvature.
  add_test(NAME qm_freq_quick COMMAND ${QM_PYTHON3} ${_qm_tests}/freq_test.py $<TARGET_FILE:ecce-qm> --quick)
  add_test(NAME qm_freq COMMAND ${QM_PYTHON3} ${_qm_tests}/freq_test.py $<TARGET_FILE:ecce-qm>)
  # Static polarisability (finite field) against ORCA and NWChem, Raman
  # activities and depolarisation ratios against ORCA (tests/qm/polar_oracle.json,
  # raman_oracle.json); the deck test needs no engine.
  add_test(NAME qm_raman_quick COMMAND ${QM_PYTHON3} ${_qm_tests}/raman_test.py $<TARGET_FILE:ecce-qm> --quick)
  add_test(NAME qm_raman COMMAND ${QM_PYTHON3} ${_qm_tests}/raman_test.py $<TARGET_FILE:ecce-qm>)
  # Excited states (CIS, TDA) against ORCA (tests/qm/excited).
  add_test(NAME qm_range_separated COMMAND ${QM_PYTHON3} ${_qm_tests}/range_separated/range_separated_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_range_separated PROPERTIES TIMEOUT 1800)
  # r2SCAN, TPSS and TPSSh against Psi4 and ORCA (tests/qm/meta_gga/README.md, #1570).
  add_test(NAME qm_meta_gga COMMAND ${QM_PYTHON3} ${_qm_tests}/meta_gga/meta_gga_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_meta_gga PROPERTIES TIMEOUT 1800)
  # MP2 against Psi4, counterpoise, refusals (tests/qm/mp2/README.md, #1570).
  add_test(NAME qm_mp2 COMMAND ${QM_PYTHON3} ${_qm_tests}/mp2/mp2_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_mp2 PROPERTIES TIMEOUT 900)
  # The functional's exchange and correlation apart, exact exchange: Psi4 and the H atom (#1570).
  add_test(NAME qm_xc_parts COMMAND ${QM_PYTHON3} ${_qm_tests}/xc_parts/xc_parts_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_xc_parts PROPERTIES TIMEOUT 900)
  add_test(NAME qm_excited COMMAND ${QM_PYTHON3} ${_qm_tests}/excited/excited_test.py $<TARGET_FILE:ecce-qm>)
  # Orbitals of equal energy lie along the symmetry axes; nothing else changes.
  add_test(NAME qm_align COMMAND ${QM_PYTHON3} ${_qm_tests}/align_test.py $<TARGET_FILE:ecce-qm>)
  set_tests_properties(qm_align PROPERTIES TIMEOUT 1200)
  # The ECCE-QM basis list: the deck ai.ecceqm writes and the bare name agree
  # with each other and with ORCA.
  add_test(NAME qm_basis_deck COMMAND ${QM_PYTHON3} ${_qm_tests}/basis_deck_test.py $<TARGET_FILE:ecce-qm>)
  # The Basis Set Tool: a library basis outside the quick-pick list, written
  # as basis_data, gives the same energy as its bare library name.
  add_test(NAME qm_basis_set_tool COMMAND ${QM_PYTHON3} ${_qm_tests}/basis_set_tool_test.py $<TARGET_FILE:ecce-qm>)
  # CPCM solvation energies against ORCA (oracle numbers in the script).
  add_test(NAME qm_solvent COMMAND ${QM_PYTHON3} ${_qm_tests}/solvent_test.py $<TARGET_FILE:ecce-qm>)
  add_test(NAME qm_raman_deck COMMAND ${QM_PYTHON3} ${_qm_tests}/raman_deck_test.py)
  add_test(NAME qm_excited_deck COMMAND ${QM_PYTHON3} ${_qm_tests}/excited_deck_test.py)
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
  add_test(NAME qm_rigid_scan COMMAND ${QM_PYTHON3} ${_qm_tests}/rigid_scan_test.py $<TARGET_FILE:ecce-qm>)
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
