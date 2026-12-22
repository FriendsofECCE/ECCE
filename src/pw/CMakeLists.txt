# ecce-pw: small built-in plane-wave DFT code for teaching (#1032).  So far the
# pseudopotential part (#1184): UPF reader and form factors.
# Builds inside the ECCE tree (add_subdirectory) or on its own:
#     cmake -S src/pw -B build-pw -G Ninja && cmake --build build-pw -j2
#     ctest --test-dir build-pw
cmake_minimum_required(VERSION 3.16)
if(NOT CMAKE_PROJECT_NAME OR CMAKE_PROJECT_NAME STREQUAL "ecce_pw")
  project(ecce_pw CXX)
  if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
  endif()
  enable_testing()
endif()

add_library(eccepw STATIC xml.cpp upf.cpp radial.cpp formfactor.cpp)
target_include_directories(eccepw PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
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
find_program(PW_PYTHON3 NAMES python3)
if(PW_PYTHON3)
  # files: every bundled file; reference: the local potential of Si and Cu
  # crystals against stored Quantum ESPRESSO values.
  foreach(_t files reference)
    add_test(NAME pw_${_t} COMMAND ${PW_PYTHON3} ${_pw_root}/tests/pw/run_tests.py
             $<TARGET_FILE:ecce-pw> ${_pw_pseudo} ${_t})
  endforeach()
endif()
