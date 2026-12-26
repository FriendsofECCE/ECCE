# ecce-md: small built-in classical MD engine for teaching (#1031).
# Builds inside the ECCE tree (add_subdirectory) or on its own:
#     cmake -S src/md -B build-md -G Ninja && cmake --build build-md -j2
#     ctest --test-dir build-md
cmake_minimum_required(VERSION 3.16)
if(NOT CMAKE_PROJECT_NAME OR CMAKE_PROJECT_NAME STREQUAL "ecce_md")
  project(ecce_md CXX)
  if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
  endif()
  enable_testing()
endif()

# On a Mac the static runtime ecce-qm uses, whose target is not visible here;
# find_package would take Homebrew's dylib, which no user has.
if(APPLE AND NOT TARGET OpenMP::OpenMP_CXX)
  find_library(ECCE_QM_LIBOMP NAMES libomp.a)
  find_path(ECCE_QM_LIBOMP_INCLUDE NAMES omp.h)
  if(ECCE_QM_LIBOMP AND ECCE_QM_LIBOMP_INCLUDE)
    add_library(OpenMP::OpenMP_CXX INTERFACE IMPORTED)
    set_target_properties(OpenMP::OpenMP_CXX PROPERTIES
      INTERFACE_COMPILE_OPTIONS "SHELL:-Xpreprocessor -fopenmp"
      INTERFACE_INCLUDE_DIRECTORIES "${ECCE_QM_LIBOMP_INCLUDE}"
      INTERFACE_LINK_LIBRARIES "${ECCE_QM_LIBOMP}")
  endif()
endif()
# Without it every pragma is ignored: right results on one core.
if(NOT TARGET OpenMP::OpenMP_CXX)
  find_package(OpenMP COMPONENTS CXX)
endif()

add_library(eccemd STATIC
  system.cpp constraints.cpp neighbor.cpp forces.cpp bonded.cpp beads.cpp ewald.cpp integrate.cpp ensemble.cpp models.cpp input.cpp output.cpp)
target_include_directories(eccemd PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(eccemd PUBLIC cxx_std_17)
# sqrt without the errno call: a factor in the pair loop, no change of result.
target_compile_options(eccemd PRIVATE -O3 -fno-math-errno)
if(TARGET OpenMP::OpenMP_CXX)
  target_link_libraries(eccemd PUBLIC OpenMP::OpenMP_CXX)
endif()
set_target_properties(eccemd PROPERTIES OUTPUT_NAME ecce-md-lib)

add_executable(ecce-md main.cpp)
target_link_libraries(ecce-md PRIVATE eccemd)

# --- tests ------------------------------------------------------------------
get_filename_component(_md_tests "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/md" ABSOLUTE)
add_executable(md_unit_test ${_md_tests}/unit_test.cpp)
target_link_libraries(md_unit_test PRIVATE eccemd)
add_test(NAME md_unit COMMAND md_unit_test)
# Its systems are too small to gain from threads.
set_tests_properties(md_unit PROPERTIES ENVIRONMENT "OMP_NUM_THREADS=1")
find_program(MD_PYTHON3 NAMES python3)
if(MD_PYTHON3)
  # nve: argon over 20 ps at three time steps; reference: LAMMPS's numbers for
  # one configuration, stored, and lmp itself when installed (md_lammps, 77 = skip);
  # nvt, npt: averages against stored LAMMPS runs (ensemble_reference.json).
  foreach(_t nve nvt npt conserved threads restart equilibration minimize water equipartition models input reference lammps)
    add_test(NAME md_${_t} COMMAND ${MD_PYTHON3} ${_md_tests}/run_tests.py $<TARGET_FILE:ecce-md> ${_t})
    set_tests_properties(md_${_t} PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  endforeach()
  # beads: LAMMPS's numbers stored, and lmp itself (md_beads_lammps).
  foreach(_t beads beads_melt beads_sheet beads_lammps)
    add_test(NAME md_${_t} COMMAND ${MD_PYTHON3} ${_md_tests}/bead_tests.py $<TARGET_FILE:ecce-md> ${_t})
    set_tests_properties(md_${_t} PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  endforeach()
  set_tests_properties(md_beads_melt md_beads_sheet PROPERTIES PROCESSORS 2)
  set_tests_properties(md_nve md_nvt md_npt md_conserved md_threads md_water md_equipartition md_models PROPERTIES PROCESSORS 4)
endif()
