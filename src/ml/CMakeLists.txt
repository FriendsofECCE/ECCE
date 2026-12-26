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

add_library(ecceml STATIC torchfile.cpp so3.cpp model.cpp evaluator.cpp published.cpp)
# util/Filesystem.H, and ghc::filesystem for it below macOS 10.15.
target_include_directories(ecceml PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/../../include ${CMAKE_CURRENT_SOURCE_DIR}/../../third_party)
target_link_libraries(ecceml PUBLIC Eigen3::Eigen)
if(TARGET OpenMP::OpenMP_CXX)
  target_link_libraries(ecceml PUBLIC OpenMP::OpenMP_CXX)
endif()
target_compile_options(ecceml PRIVATE -O3)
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
add_test(NAME ml_program COMMAND ecce-ml ${_ml_data}/density.model ${_ml_data}/silicon.xyz --threads 2)
add_test(NAME ml_program_not_a_model COMMAND ecce-ml ${_ml_data}/silicon.xyz ${_ml_data}/silicon.xyz)
set_tests_properties(ml_program_not_a_model PROPERTIES PASS_REGULAR_EXPRESSION "ecce-ml: The model file cannot be read")
set_tests_properties(ml_program PROPERTIES PASS_REGULAR_EXPRESSION "energy 1[.]6470832[0-9]* eV")
# Optimisation, dynamics and vibrations: linked into ecce-mlp-driver (src/mlp).
if(TARGET ecce-mlp-driver)
  find_package(Python3 COMPONENTS Interpreter)
  if(Python3_Interpreter_FOUND)
    add_test(NAME ml_driver COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/driver_test.py
             $<TARGET_FILE:ecce-mlp-driver> $<TARGET_FILE:ecce-ml> ${_ml_data})
    set_tests_properties(ml_driver PROPERTIES TIMEOUT 300 PROCESSORS 2)
  endif()
endif()
