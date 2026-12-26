# eccegpu: ECCE's programs on an NVIDIA graphics card (docs/ml/gpu.md).
# Nothing of NVIDIA's is needed here: the PTX text is committed.
if(TARGET eccegpu)
  return()
endif()
add_library(eccegpu STATIC ${CMAKE_CURRENT_LIST_DIR}/device.cpp)
target_include_directories(eccegpu PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_compile_features(eccegpu PUBLIC cxx_std_17)
target_link_libraries(eccegpu PUBLIC ${CMAKE_DL_LIBS})
if(TARGET OpenMP::OpenMP_CXX)
  target_link_libraries(eccegpu PUBLIC OpenMP::OpenMP_CXX)
endif()

add_executable(gpu-selftest ${CMAKE_CURRENT_LIST_DIR}/tests/selftest.cpp ${CMAKE_CURRENT_LIST_DIR}/selftest_kernels.c)
target_link_libraries(gpu-selftest PRIVATE eccegpu)
add_test(NAME gpu_selftest COMMAND gpu-selftest host)
set_tests_properties(gpu_selftest PROPERTIES ENVIRONMENT "OMP_NUM_THREADS=2" PROCESSORS 2)
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME gpu_ptx_current COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/ptx_checksum.py --check
           ${CMAKE_CURRENT_LIST_DIR}/selftest_kernels.c)
endif()
