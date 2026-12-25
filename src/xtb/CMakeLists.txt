# SPDX-License-Identifier: LGPL-3.0-or-later
# ecce-xtb: GFN2-xTB single-point energies, written from the published equations
# (#1520). A program of its own under the LGPL: never link eccextb into ECCE's
# libraries, and copy no code of ECCE's (ECL-2.0) into it. Not part of the ECCE build yet; on its own:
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

add_library(eccextb STATIC molecule.cpp data.cpp integrals.cpp d4.cpp gfn2.cpp gradient.cpp)
target_include_directories(eccextb PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(eccextb PUBLIC cxx_std_17)
target_link_libraries(eccextb PUBLIC Eigen3::Eigen)
if(TARGET OpenMP::OpenMP_CXX)
  target_link_libraries(eccextb PUBLIC OpenMP::OpenMP_CXX)
endif()
set_target_properties(eccextb PROPERTIES OUTPUT_NAME ecce-xtb-lib)
add_executable(ecce-xtb main.cpp)
target_link_libraries(ecce-xtb PRIVATE eccextb)

# --- tests ------------------------------------------------------------------
get_filename_component(_xtb_tests "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/xtb" ABSOLUTE)
add_executable(xtb-gradient-terms ${_xtb_tests}/gradient_terms.cpp)
target_link_libraries(xtb-gradient-terms PRIVATE eccextb)
find_program(XTB_PYTHON3 NAMES python3)
if(XTB_PYTHON3)
  add_test(NAME xtb_reference COMMAND ${XTB_PYTHON3} ${_xtb_tests}/run_tests.py $<TARGET_FILE:ecce-xtb>)
  set_tests_properties(xtb_reference PROPERTIES ENVIRONMENT "OMP_NUM_THREADS=2")
endif()
foreach(_mol glycine dimethylsulfone chlorobenzene)
  add_test(NAME xtb_gradient_terms_${_mol} COMMAND xtb-gradient-terms ${_xtb_tests}/molecules/${_mol}.xyz)
  set_tests_properties(xtb_gradient_terms_${_mol} PROPERTIES ENVIRONMENT "OMP_NUM_THREADS=2")
endforeach()
