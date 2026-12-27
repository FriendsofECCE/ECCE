# The molecule, the geometry optimiser, the transition-state search, the IRC, the vibrations, their output and the solvent cavity, which
# need nothing but Eigen: one library for ecce-qm and ecce-se. The caller
# provides Eigen3::Eigen and, if there is one, OpenMP::OpenMP_CXX.
if(NOT TARGET eccegeom)
  add_library(eccegeom STATIC ${CMAKE_CURRENT_LIST_DIR}/molecule.cpp ${CMAKE_CURRENT_LIST_DIR}/optimizer.cpp
    ${CMAKE_CURRENT_LIST_DIR}/vibration.cpp ${CMAKE_CURRENT_LIST_DIR}/geomout.cpp
    ${CMAKE_CURRENT_LIST_DIR}/lebedev.cpp ${CMAKE_CURRENT_LIST_DIR}/cavity.cpp
    ${CMAKE_CURRENT_LIST_DIR}/tspath.cpp ${CMAKE_CURRENT_LIST_DIR}/tscheck.cpp ${CMAKE_CURRENT_LIST_DIR}/irc.cpp)
  target_include_directories(eccegeom PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../../include)
  set_target_properties(eccegeom PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_compile_features(eccegeom PUBLIC cxx_std_17)
  target_link_libraries(eccegeom PUBLIC Eigen3::Eigen)
  if(TARGET OpenMP::OpenMP_CXX)
    target_link_libraries(eccegeom PUBLIC OpenMP::OpenMP_CXX)
  endif()
endif()
