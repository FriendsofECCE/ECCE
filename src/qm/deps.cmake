# OpenMP, Eigen and libxc for the built-in codes: included by src/qm, src/pw
# and (without libxc) src/ml,
# each of which may be configured first, alone, or after the other.  find_package
# targets are visible in one directory only, hence a lookup in each.
# The fetched projects ask for CMake < 3.5, which CMake 4 (macOS and MSYS2
# runners) refuses.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
# Static dependencies built into ecce-qm; their headers and libraries are not
# part of any package (EXCLUDE_FROM_ALL also drops their install rules).
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.28)
  set(_qm_fc_exclude EXCLUDE_FROM_ALL)
else()
  set(_qm_fc_exclude)
endif()
# Apple's compiler understands the OpenMP pragmas but ships no runtime.  Its
# static library (packaging/macos/build-deps.sh) goes into ecce-qm itself, so
# the app has no dylib to find, rewrite and sign, and Homebrew's, built for
# the build machine's macOS only, is never picked up.
if(APPLE AND NOT TARGET OpenMP::OpenMP_CXX)
  find_library(ECCE_QM_LIBOMP NAMES libomp.a)
  find_path(ECCE_QM_LIBOMP_INCLUDE NAMES omp.h)
  if(ECCE_QM_LIBOMP AND ECCE_QM_LIBOMP_INCLUDE)
    add_library(OpenMP::OpenMP_CXX INTERFACE IMPORTED)
    set_target_properties(OpenMP::OpenMP_CXX PROPERTIES
      INTERFACE_COMPILE_OPTIONS "SHELL:-Xpreprocessor -fopenmp"
      INTERFACE_INCLUDE_DIRECTORIES "${ECCE_QM_LIBOMP_INCLUDE}"
      INTERFACE_LINK_LIBRARIES "${ECCE_QM_LIBOMP}")
    message(STATUS "ecce-qm: static OpenMP runtime ${ECCE_QM_LIBOMP}")
    set(ECCE_QM_STATIC_LIBOMP ON)
  endif()
endif()
if(NOT TARGET OpenMP::OpenMP_CXX)
  find_package(OpenMP COMPONENTS CXX)
endif()
option(ECCE_QM_REQUIRE_OPENMP "Stop the configuration when ecce-qm would run on one core" OFF)
if(ECCE_QM_REQUIRE_OPENMP AND NOT TARGET OpenMP::OpenMP_CXX)
  message(FATAL_ERROR "ecce-qm: no OpenMP, so it would run on one core (macOS: packaging/macos/build-deps.sh builds libomp.a)")
endif()

# --- Eigen (header only, MPL-2.0) ------------------------------------------
# A fetched Eigen is one target for the whole tree: do not look for another.
if(NOT TARGET Eigen3::Eigen)
  find_package(Eigen3 3.3 CONFIG QUIET)
endif()
if(NOT TARGET Eigen3::Eigen)
  FetchContent_Declare(eigen
    GIT_REPOSITORY https://gitlab.com/libeigen/eigen.git
    GIT_TAG 3.4.0 GIT_SHALLOW ON ${_qm_fc_exclude})
  set(EIGEN_BUILD_DOC OFF)
  # Eigen 3.4 asks for CMake 3.5, so its option(BUILD_TESTING) would ignore
  # this OFF and add its ~1000 own tests to ctest
  set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
  set(BUILD_TESTING OFF)
  set(EIGEN_BUILD_PKGCONFIG OFF)
  FetchContent_MakeAvailable(eigen)
endif()

if(ECCE_DEPS_WITHOUT_XC)
  return()
endif()

# --- libxc (MPL-2.0): system package if present, else vendored -------------
# Debian: apt install libxc-dev
find_package(PkgConfig QUIET)
set(_have_xc OFF)
if(PkgConfig_FOUND AND NOT ECCE_QM_VENDOR_LIBXC)
  pkg_check_modules(XC IMPORTED_TARGET libxc>=5.1)
  if(XC_FOUND)
    if(NOT TARGET qm_xc)
      add_library(qm_xc INTERFACE)
      target_link_libraries(qm_xc INTERFACE PkgConfig::XC)
    endif()
    set(_have_xc ON)
    message(STATUS "ecce-qm: using system libxc ${XC_VERSION}")
  endif()
endif()
if(NOT _have_xc AND NOT TARGET qm_xc)
  message(STATUS "ecce-qm: system libxc not found, vendoring libxc 7.0.0")
  FetchContent_Declare(libxc
    GIT_REPOSITORY https://gitlab.com/libxc/libxc.git
    GIT_TAG 7.0.0 GIT_SHALLOW ON ${_qm_fc_exclude})
  set(BUILD_SHARED_LIBS OFF)
  set(BUILD_TESTING OFF)
  set(ENABLE_FORTRAN OFF)
  set(ENABLE_PYTHON OFF)
  set(ENABLE_XHOST OFF)
  set(DISABLE_FXC OFF)  # the analytic DFT Hessian needs the kernel
  set(DISABLE_KXC ON)
  set(DISABLE_LXC ON)
  FetchContent_MakeAvailable(libxc)
  add_library(qm_xc INTERFACE)
  target_link_libraries(qm_xc INTERFACE xc)
  target_include_directories(qm_xc INTERFACE
    ${libxc_BINARY_DIR}/src ${libxc_BINARY_DIR} ${libxc_SOURCE_DIR}/src)
endif()
