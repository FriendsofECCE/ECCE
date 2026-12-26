# Included from the root CMakeLists when ecce-results is built.
add_test(NAME resultsh5 COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/resultsh5/run_tests.py $<TARGET_FILE:ecce-results>)

# ecce-results links the data-store libraries, which need an ECCE_HOME.
set_tests_properties(resultsh5 PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=resultsh5;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/resultsh5-home")

# MOPAC's .aux: overlap matrix, turned molecules, linear molecules, C.I. (#690).
add_test(NAME resultsh5_mopac
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/resultsh5/mopac_aux_test.py $<TARGET_FILE:ecce-results>)
set_tests_properties(resultsh5_mopac PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=resultsh5;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/resultsh5-home")
add_executable(mopac_turn_test tests/resultsh5/mopac_turn_test.C)
target_link_libraries(mopac_turn_test PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES} Threads::Threads)
add_test(NAME resultsh5_mopac_turn COMMAND mopac_turn_test
  ${CMAKE_SOURCE_DIR}/tests/resultsh5/fixtures/mopac_ch2fcl_a.aux
  ${CMAKE_SOURCE_DIR}/tests/resultsh5/fixtures/mopac_ch2fcl_b.aux)
add_executable(cell_overlap_test tests/resultsh5/cell_overlap_test.C)
target_link_libraries(cell_overlap_test PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES} Threads::Threads)
add_test(NAME resultsh5_cell_overlap COMMAND cell_overlap_test)

add_test(NAME resultsh5_mopac_calc
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/resultsh5/mopac_calc_test.py $<TARGET_FILE:ecce-results>)

# results.h5 written from parsed calculations (#690).
add_executable(results_calc_test tests/resultsh5/results_calc_test.C)
target_include_directories(results_calc_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(results_calc_test PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES} Threads::Threads)
add_test(NAME resultsh5_calc
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/resultsh5/run_calc_tests.py
          $<TARGET_FILE:results_calc_test> $<TARGET_FILE:ecce-results>)
set_tests_properties(resultsh5_calc PROPERTIES TIMEOUT 900)

# Vibrations and /trace against the programs' raw output; ECCE-QM's own file
# against the one from the parsed properties (#690, #883).
if(TARGET ecce-qm)
add_test(NAME resultsh5_trace
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/resultsh5/trace_vib_test.py
          $<TARGET_FILE:ecce-results> $<TARGET_FILE:ecce-qm>)
set_tests_properties(resultsh5_trace PROPERTIES TIMEOUT 600)
endif()

# ORCA's segmented cc-pVTZ against ECCE's general contraction (#942).
add_test(NAME resultsh5_orca_segmented
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/resultsh5/orca_segmented_test.py
          $<TARGET_FILE:ecce-results>)
set_tests_properties(resultsh5_orca_segmented PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=resultsh5;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/resultsh5-home")

# An ORCA basis named only on the route card: results.h5 from the printed basis (#1055).
add_test(NAME resultsh5_routecard_basis
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/resultsh5/routecard_basis_test.py
          $<TARGET_FILE:ecce-results>)
set_tests_properties(resultsh5_routecard_basis PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=resultsh5;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/resultsh5-home")

# Band path, density of states, cell, forces and stress of plane-wave runs (#690).
add_test(NAME resultsh5_bands
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/resultsh5/bands_test.py
          $<TARGET_FILE:results_calc_test> $<TARGET_FILE:ecce-results>)
set_tests_properties(resultsh5_bands PROPERTIES TIMEOUT 300)
