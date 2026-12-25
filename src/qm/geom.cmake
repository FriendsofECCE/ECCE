# The molecule and the geometry optimiser, which need nothing but Eigen: one
# library for ecce-qm and ecce-xtb. The caller provides Eigen3::Eigen.
if(NOT TARGET eccegeom)
  add_library(eccegeom STATIC ${CMAKE_CURRENT_LIST_DIR}/molecule.cpp ${CMAKE_CURRENT_LIST_DIR}/optimizer.cpp)
  set_target_properties(eccegeom PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_compile_features(eccegeom PUBLIC cxx_std_17)
  target_link_libraries(eccegeom PUBLIC Eigen3::Eigen)
endif()
