# ecce_d3: the D3(BJ) dispersion correction, for ecce-qm, ecce-pw and ecce-ml.  Its
# reference data are converted at build time from the unchanged
# simple-dftd3/mctc-lib files (third_party/simple-dftd3-data).
if(NOT TARGET ecce_d3)
  get_filename_component(_d3_data "${CMAKE_CURRENT_LIST_DIR}/../../../third_party/simple-dftd3-data" ABSOLUTE)
  add_executable(qm_d3_data_gen ${CMAKE_CURRENT_LIST_DIR}/../tools/d3_data_gen.cpp)
  target_compile_features(qm_d3_data_gen PRIVATE cxx_std_17)
  add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/d3_data.inc
    COMMAND qm_d3_data_gen ${_d3_data}/reference.f90 ${_d3_data}/r4r2.f90
            ${_d3_data}/mctc-lib/covrad.f90 ${CMAKE_CURRENT_BINARY_DIR}/d3_data.inc
    DEPENDS qm_d3_data_gen ${_d3_data}/reference.f90 ${_d3_data}/r4r2.f90 ${_d3_data}/mctc-lib/covrad.f90
    COMMENT "Converting the D3 reference data")
  add_library(ecce_d3 STATIC ${CMAKE_CURRENT_LIST_DIR}/d3_core.cpp ${CMAKE_CURRENT_BINARY_DIR}/d3_data.inc)
  target_include_directories(ecce_d3 PUBLIC ${CMAKE_CURRENT_LIST_DIR} PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
  target_compile_features(ecce_d3 PUBLIC cxx_std_17)
  if(TARGET OpenMP::OpenMP_CXX)
    target_link_libraries(ecce_d3 PUBLIC OpenMP::OpenMP_CXX)
  endif()
  set_target_properties(ecce_d3 PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()
