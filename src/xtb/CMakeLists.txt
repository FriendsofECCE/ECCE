# SPDX-License-Identifier: ECL-2.0
# ecce-se: GFN2-xTB energies, optimisations and frequencies, written from the published equations
# (#1520). The program of the code ECCE-SE (packs/ECCE-SE). On its own:
#     cmake -S src/xtb -B build-xtb -G Ninja && cmake --build build-xtb -j2
#     ctest --test-dir build-xtb
cmake_minimum_required(VERSION 3.16)
if(NOT CMAKE_PROJECT_NAME OR CMAKE_PROJECT_NAME STREQUAL "ecce_xtb")
  project(ecce_xtb CXX)
  if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
  endif()
  enable_testing()
endif()

# In the ECCE build: OpenMP and Eigen exactly as ecce-qm has them (static libomp
# on macOS). Targets of find_package belong to one folder, so they are found again.
if(NOT CMAKE_PROJECT_NAME STREQUAL "ecce_xtb")
  include(FetchContent)
  include(${CMAKE_CURRENT_SOURCE_DIR}/../qm/deps.cmake)
endif()
# The same Eigen as src/qm/deps.cmake, without the libxc that file also brings.
if(NOT TARGET Eigen3::Eigen)
  find_package(Eigen3 3.3 CONFIG QUIET)
endif()
if(NOT TARGET Eigen3::Eigen)
  include(FetchContent)
  set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
  set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
  set(BUILD_TESTING OFF)
  set(EIGEN_BUILD_DOC OFF)
  set(EIGEN_BUILD_PKGCONFIG OFF)
  FetchContent_Declare(eigen
    GIT_REPOSITORY https://gitlab.com/libeigen/eigen.git
    GIT_TAG 3.4.0 GIT_SHALLOW ON)
  FetchContent_MakeAvailable(eigen)
endif()
# Without it every pragma is ignored: right results on one core.
if(NOT TARGET OpenMP::OpenMP_CXX)
  find_package(OpenMP COMPONENTS CXX)
endif()

include(${CMAKE_CURRENT_SOURCE_DIR}/../qm/geom.cmake)
add_library(eccextb STATIC molecule.cpp data.cpp integrals.cpp d4.cpp gfn2.cpp orbitals.cpp gradient.cpp solvent.cpp conformers.cpp)
target_include_directories(eccextb PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(eccextb PUBLIC cxx_std_17)
target_link_libraries(eccextb PUBLIC eccegeom Eigen3::Eigen)
if(TARGET OpenMP::OpenMP_CXX)
  target_link_libraries(eccextb PUBLIC OpenMP::OpenMP_CXX)
endif()
set_target_properties(eccextb PROPERTIES OUTPUT_NAME ecce-se-lib)
add_executable(ecce-se main.cpp input.cpp run.cpp)
target_link_libraries(ecce-se PRIVATE eccextb)

# --- tests ------------------------------------------------------------------
get_filename_component(_xtb_tests "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/xtb" ABSOLUTE)
add_executable(xtb-conformers-test ${_xtb_tests}/conformers_test.cpp)
target_link_libraries(xtb-conformers-test PRIVATE eccextb)
add_test(NAME xtb_conformers COMMAND xtb-conformers-test)
add_executable(xtb-solvent-test ${_xtb_tests}/solvent_test.cpp)
target_link_libraries(xtb-solvent-test PRIVATE eccextb)
add_test(NAME xtb_solvent COMMAND xtb-solvent-test)
set_tests_properties(xtb_solvent PROPERTIES ENVIRONMENT "OMP_NUM_THREADS=2")
add_executable(xtb-gradient-terms ${_xtb_tests}/gradient_terms.cpp)
target_link_libraries(xtb-gradient-terms PRIVATE eccextb)
find_program(XTB_PYTHON3 NAMES python3)
if(XTB_PYTHON3)
  add_test(NAME xtb_reference COMMAND ${XTB_PYTHON3} ${_xtb_tests}/run_tests.py $<TARGET_FILE:ecce-se>)
  add_test(NAME xtb_opt_hess COMMAND ${XTB_PYTHON3} ${_xtb_tests}/opt_hess_test.py $<TARGET_FILE:ecce-se>)
  set_tests_properties(xtb_opt_hess PROPERTIES ENVIRONMENT "OMP_NUM_THREADS=2" TIMEOUT 300)
  set_tests_properties(xtb_reference PROPERTIES ENVIRONMENT "OMP_NUM_THREADS=2")
endif()
if(XTB_PYTHON3)
  add_test(NAME eccese_code COMMAND ${XTB_PYTHON3} ${_xtb_tests}/ecce_code_test.py $<TARGET_FILE:ecce-se>)
  set_tests_properties(eccese_code PROPERTIES ENVIRONMENT "OMP_NUM_THREADS=2" TIMEOUT 120)
endif()
foreach(_mol glycine dimethylsulfone chlorobenzene)
  add_test(NAME xtb_gradient_terms_${_mol} COMMAND xtb-gradient-terms ${_xtb_tests}/molecules/${_mol}.xyz)
  set_tests_properties(xtb_gradient_terms_${_mol} PROPERTIES ENVIRONMENT "OMP_NUM_THREADS=2")
endforeach()
