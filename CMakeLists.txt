cmake_minimum_required(VERSION 3.16)
# Packages keep the symbol table on Linux (only debug sections are stripped),
# so users' crash backtraces name functions.  Set before any install() rule.
if(UNIX AND NOT APPLE)
  set(CMAKE_STRIP "${CMAKE_CURRENT_SOURCE_DIR}/packaging/strip-keep-symbols.sh")
endif()
project(ECCE CXX C Fortran)

# Python 3 drives many tests and build steps.  It is looked for here, before
# anything uses it: the find_program calls further down populate the cache, so
# a tree configured a second time had the tests that are guarded by
# if(PYTHON3_EXECUTABLE) and a *fresh* tree silently did not -- five of them,
# tools_check_props through tools_gbsdav_converter, which is every test of the
# offload scripts.  A new offload build tree gated without them (2026-12-09).
find_program(PYTHON3_EXECUTABLE NAMES python3)

# #1219: shipped wording names units by symbol; menu items say what they do.
add_test(NAME wording_1219
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/wording/wording_1219_test.py
                 ${CMAKE_SOURCE_DIR})
add_executable(wording_unit_labels_test tests/wording/unit_label_test.C)
target_link_libraries(wording_unit_labels_test PRIVATE ecceutil)
add_test(NAME wording_unit_labels COMMAND wording_unit_labels_test)

# ------------------------------------------------------------------------
# This replaces the wx-independent portion of the old build_ecce / recursive
# Makefile system (build/build_ecce, build/make/Makefile.*). It targets the
# distro-packaged versions of wxWidgets/Xerces-C/Mesa rather than building
# vendored copies from build/3rdparty-dists/ as the old system did.
#
# Status: covers src/util, src/tdat, src/dsm, src/viz, src/comm, src/inv
# (minus src/inv/wxinv, which needs wxWidgets and hasn't been ported to
# wx 3.2 yet). src/apps, src/wxgui, src/wxviz are not yet included here -
# they need the wx 2.8->3.2 port first. See
# claude/ecce-modernization-status.md in the project docs for full status.
# ------------------------------------------------------------------------

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Every .c (not .C) file in this tree (under src/inv/dbnodes,
# src/inv/flclient, src/inv/image, src/wxgui/wxplotctrl)
# is vendored ~1990s third-party C, riddled with K&R-style empty-parens
# forward declarations (e.g. `char *foo();`, later defined and called with
# real arguments) -- valid, unambiguous C when empty parens
# mean "unspecified arguments" (K&R/C89 through GNU's own default
# extensions), a hard error under newer C standard defaults where empty
# parens instead mean "takes no arguments". Confirmed via real Fedora CI
# build failures (newer default GCC) not reproducible on Debian/Ubuntu
# (older default GCC) -- pin C compilation tree-wide to gnu17 rather than
# rewriting decades-old third-party prototypes file by file as each one
# surfaces on whichever platform's default happens to be newest this
# month. Only affects .c compilation -- CMAKE_CXX_STANDARD above is
# separate and unaffected.
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# ------------------------------------------------------------------------
# Road to 9.0, step 1: split the single monolithic package into
# ecce-client (GUI apps, input generators/parsers, codereg dialogs, the
# job-side scripts the Launcher copies to compute hosts, the per-session
# gateway scripts, ecce-remote-setup) and ecce-server (the per-user
# or central WebDAV data server and its content, its mosquitto
# dependency, and the ecce-server-tui administration interface).
# Every install() rule below carries a
# COMPONENT tag either way -- that costs nothing when this is OFF, since
# plain `cpack`/`cpack -G DEB` ignores COMPONENT entirely and produces
# one monolithic package exactly as before (CPACK_DEB_COMPONENT_INSTALL
# defaults OFF). Turning this ON is what makes CPack actually split them.
# ON from 9.0 (ecce-client and ecce-server); 8.x release branches are monolithic.
option(ECCE_SPLIT_PACKAGES "Package ecce-client and ecce-server separately instead of one monolithic package" ON)

add_compile_options(
  "$<$<COMPILE_LANGUAGE:CXX>:-Wall>"
  "$<$<COMPILE_LANGUAGE:CXX>:-Wno-deprecated>"
  "$<$<COMPILE_LANGUAGE:CXX>:-Wno-sign-compare>"
  "$<$<COMPILE_LANGUAGE:CXX>:-Wno-non-virtual-dtor>"
)

find_package(XercesC REQUIRED)
find_package(OpenGL REQUIRED)
find_package(wxWidgets 3.2 REQUIRED COMPONENTS core base gl aui net html)
include(${wxWidgets_USE_FILE})
find_package(PkgConfig)
# X11/GLX/EGL are the viewer's window-system layer (GlPlatform) on Linux and
# the BSDs only; macOS and Windows use wx's own GL canvas (#232).
if(UNIX AND NOT APPLE)
  set(_ecce_gl_x11_default ON)
else()
  set(_ecce_gl_x11_default OFF)
endif()
option(ECCE_GL_X11 "Viewer GL through X11/GLX/EGL (GlPlatform); OFF on macOS/Windows" ${_ecce_gl_x11_default})
if(ECCE_GL_X11)
  find_package(X11 REQUIRED)
  set(ECCE_X11_LIBS X11::X11)
  add_compile_definitions(ECCE_GL_X11=1)
else()
  set(ECCE_X11_LIBS "")
  add_compile_definitions(ECCE_GL_X11=0)
endif()
# ESP grid evaluation runs on worker threads (ComputeMoCmd).
find_package(Threads REQUIRED)
link_libraries(Threads::Threads)
if(ECCE_GL_X11 AND NOT X11_Xt_FOUND)
  message(FATAL_ERROR "libXt (X Toolkit Intrinsics) headers not found - included by include/inv/SoWx/SoWxViewer.H")
endif()

# Old build used "-I/usr/include/freetype2/freetype" as a baseline include
# dir everywhere, because most FreeType headers this codebase includes
# unqualified (e.g. <ftoutln.h>) live one level below the freetype2 package's
# normal include root. Keep that same include shape rather than switching to
# find_package(Freetype), to stay behavior-identical to the verified Make
# build. (One file, flclient/flfreetype.c, also needs <ft2build.h> itself,
# which lives at the freetype2 root one level up - handled separately below,
# on just the ecceinv target, matching the old per-directory Makefile.)
# Homebrew's freetype2 package lands at /opt/homebrew (Apple Silicon) or
# /usr/local (Intel Mac) instead of /usr -- neither hardcoded Linux path
# above exists there at all, and find_path() silently returns
# "...-NOTFOUND" rather than erroring, which only surfaces later as a
# baffling "Found relative path while evaluating include directories"
# CMake generate-step error. Confirmed via a real macOS CI run.
# PATH_SUFFIXES covers prefixes such as MSYS2's /ucrt64 (#133).
find_path(FREETYPE_UNQUALIFIED_INCLUDE_DIR ftoutln.h
  PATH_SUFFIXES freetype2/freetype
  PATHS /usr/include/freetype2/freetype /usr/include/freetype
        /opt/homebrew/include/freetype2/freetype
        /usr/local/include/freetype2/freetype)
if(NOT FREETYPE_UNQUALIFIED_INCLUDE_DIR)
  message(FATAL_ERROR "FreeType's freetype/ include subdir (ftoutln.h) not found -- searched the usual Linux and Homebrew locations")
endif()

include_directories(
  ${CMAKE_SOURCE_DIR}/include
  ${FREETYPE_UNQUALIFIED_INCLUDE_DIR}
)

# #166: build against the system Coin3D instead of the
# vendored Inventor core in src/inv. <inv/X/Y.H> includes are forwarded to
# <Inventor/X/Y.h> by a generated overlay that is searched before include/.
option(ECCE_USE_COIN "Build against the system Coin3D (default). OFF builds the vendored Inventor core in src/inv, kept as a fallback for one release (#166)" ON)
if(ECCE_USE_COIN)
  file(GLOB _coin_scan LIST_DIRECTORIES true ${CMAKE_SOURCE_DIR}/src/*)
  list(FILTER _coin_scan EXCLUDE REGEX "/src/inv$")
  file(GLOB _coin_scan_inc LIST_DIRECTORIES true ${CMAKE_SOURCE_DIR}/include/*)
  list(FILTER _coin_scan_inc EXCLUDE REGEX "/include/inv$")
  list(APPEND _coin_scan ${_coin_scan_inc})
  # Coin 4.0.10 as packaged by EPEL/Fedora installs under include/Coin4, so
  # the directory holding Inventor/ is found, not assumed to be /usr/include.
  find_path(COIN_INCLUDE_DIR Inventor/SbString.h PATH_SUFFIXES Coin4 Coin3 Coin REQUIRED)
  execute_process(COMMAND python3 ${CMAKE_SOURCE_DIR}/tools/coin/gen_shim.py
                          ${CMAKE_SOURCE_DIR} ${CMAKE_BINARY_DIR}/coin-shim ${COIN_INCLUDE_DIR} ${_coin_scan}
                  RESULT_VARIABLE _shim_rc)
  if(NOT _shim_rc EQUAL 0)
    message(FATAL_ERROR "gen_shim.py failed")
  endif()
  include_directories(BEFORE ${CMAKE_BINARY_DIR}/coin-shim)
  if(NOT COIN_INCLUDE_DIR STREQUAL "/usr/include")
    include_directories(${COIN_INCLUDE_DIR})
  endif()
  add_compile_definitions(OIV_COIN)
  find_library(COIN_LIBRARY Coin REQUIRED)
endif()

if(WIN32)
  # MSYS2's Coin is a DLL; moiv is a static library of ours. GL/gl.h pulls in
  # <windows.h>, whose full form drags in rpcndr.h's `byte`, ambiguous with
  # std::byte under `using namespace std`; and its min/max macros break
  # std::min/std::max. _POSIX_THREAD_SAFE_FUNCTIONS declares gmtime_r and
  # localtime_r (#133).
  add_compile_definitions(COIN_DLL CHEMKIT_NOT_DLL WIN32_LEAN_AND_MEAN NOMINMAX
                          _POSIX_THREAD_SAFE_FUNCTIONS=200112L)
  # PosixCompat.H in every C++ file: it supplies the POSIX calls and strips
  # the windows.h macros (ERROR, OPAQUE, ...) that wx pulls in first.
  # win32compat/ stands in for the <sys/wait.h>-style headers MinGW lacks.
  add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${CMAKE_SOURCE_DIR}/include/util/PosixCompat.H>")
  include_directories(${CMAKE_SOURCE_DIR}/include/win32compat)
endif()

if(APPLE)
  # ~90 files across the tree spell OpenGL headers the Linux/X11 way
  # ("GL/gl.h", "GL/glu.h") -- Apple's own OpenGL framework headers live
  # under "OpenGL/" instead. A forwarding shim here (packaging/macos-
  # compat/GL/{gl,glu}.h) avoids editing every one of those call sites;
  # placed last so it never shadows a real GL/ dir if one somehow exists.
  include_directories(AFTER ${CMAKE_SOURCE_DIR}/packaging/macos-compat)
  # ghc::filesystem for util/Filesystem.H below macOS 10.15.
  include_directories(AFTER ${CMAKE_SOURCE_DIR}/third_party)
  # Some dependencies (HDF5) have @rpath install names; the installed (staged)
  # programs need an rpath to their lib directory or dyld refuses to start
  # them. bundle_libs.py replaces these rpaths when it builds ECCE.app.
  set(CMAKE_INSTALL_RPATH_USE_LINK_PATH ON)
endif()

set(ECCE_VERSION_RAW "")
if(EXISTS ${CMAKE_SOURCE_DIR}/data/client/config/Version)
  file(STRINGS ${CMAKE_SOURCE_DIR}/data/client/config/Version ECCE_VERSION_RAW LIMIT_COUNT 1)
  # file(STRINGS ...) is a configure-time read, not a build dependency --
  # CMake won't notice this file changed on a later `cmake --build` alone.
  # Registering it here makes an edit to the Version file trigger an
  # automatic reconfigure the next time anything is built.
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/data/client/config/Version)
endif()

# ------------------------------------------------------------------------
# Helper: define a static library from an explicit list of source
# directories (matches the old build's grouping of multiple src/<mod>/<sub>
# directories into one libecceXXX.a - see per-directory LIBRARY= lines in
# the old Makefiles for the mapping this replicates).
# ------------------------------------------------------------------------
function(ecce_library name)
  set(_srcs)
  foreach(dir ${ARGN})
    file(GLOB _dir_srcs CONFIGURE_DEPENDS
      ${CMAKE_SOURCE_DIR}/${dir}/*.C
      ${CMAKE_SOURCE_DIR}/${dir}/*.c)
    list(APPEND _srcs ${_dir_srcs})
  endforeach()
  add_library(${name} STATIC ${_srcs})
  target_include_directories(${name} PRIVATE ${XercesC_INCLUDE_DIRS})
  if(WIN32)
    # The libraries reference each other in cycles; GNU ld needs them repeated.
    set_target_properties(${name} PROPERTIES LINK_INTERFACE_MULTIPLICITY 3)
  endif()
endfunction()

# Codes as packs (#475): the search path for code files and the ecce-pack tests.
# OFF has every code but the pack_only ones built in; the packs tests exist
# only when ON.
option(ECCE_CODE_PACKS "Code packs: look for a code's files in user and system pack folders before the install (#475)" ON)
if(ECCE_CODE_PACKS AND NOT PYTHON3_EXECUTABLE)
  # Without it the packages would lack the codes of packs/preinstalled.txt.
  message(FATAL_ERROR "ECCE_CODE_PACKS needs python3, which makes the packs")
endif()

# With the option, each packs/<name>/pack.txt names built-in files that leave
# the main install for that pack's zip. ECCE_PACK_EXCLUDE_<dir> are PATTERN
# arguments for the install(DIRECTORY) of data/client, scripts/parsers and
# scripts/codereg; empty with the option off, so those installs are unchanged.
set(ECCE_PACK_EXCLUDE_client)
set(ECCE_PACK_EXCLUDE_parsers)
set(ECCE_PACK_EXCLUDE_codereg)
set(ECCE_PACK_SPECS)
set(ECCE_PACK_LEFT_OUT)
file(GLOB _pack_specs ${CMAKE_SOURCE_DIR}/packs/*/pack.txt)
# The built-in engines. ecce-pw needs libxc and Eigen as ecce-qm does, so a
# build without ecce-qm, which downloads nothing, has no ecce-pw either.
option(ECCE_BUILD_QM "Build ecce-qm, the built-in HF/DFT engine" ON)
option(ECCE_BUILD_PW "Build and test ecce-pw, the built-in plane-wave code" ${ECCE_BUILD_QM})
option(ECCE_BUILD_ML "Build, test and install ecce-ml, which runs MACE models without PyTorch" ${ECCE_BUILD_QM})
option(ECCE_BUILD_MD "Build, test and install ecce-md, the built-in MD engine" ON)
option(ECCE_BUILD_SE "Build, test and install ecce-se, the built-in GFN2-xTB engine" ${ECCE_BUILD_QM})
# Whether PW and MD are codes in the menus (#1189, #1181). A pack with "offer
# SWITCH" in its pack.txt is neither built nor installed while that switch is off.
option(ECCE_OFFER_PW "Offer the built-in plane-wave code ECCE-PW as a code in the menus" ${ECCE_BUILD_PW})
option(ECCE_OFFER_SE "Offer the built-in semi-empirical code ECCE-SE as a code in the menus" ${ECCE_BUILD_SE})
option(ECCE_OFFER_MD "Offer the built-in MD engine ECCE-MD as a code in the menus" ${ECCE_BUILD_MD})
if(ECCE_OFFER_MD AND NOT ECCE_BUILD_MD)
  message(FATAL_ERROR "ECCE_OFFER_MD needs ECCE_BUILD_MD")
endif()
if(ECCE_OFFER_SE AND NOT ECCE_BUILD_SE)
  message(FATAL_ERROR "ECCE_OFFER_SE needs ECCE_BUILD_SE")
endif()
if(ECCE_OFFER_PW AND NOT ECCE_BUILD_PW)
  message(FATAL_ERROR "ECCE_OFFER_PW needs ECCE_BUILD_PW")
endif()
set(ECCE_PACK_WITHOUT)
foreach(_spec ${_pack_specs})
  file(STRINGS ${_spec} _offer REGEX "^offer[ \t]")
  if(_offer)
    string(REGEX REPLACE "^offer[ \t]+([A-Za-z0-9_]+).*" "\\1" _offer "${_offer}")
    if(NOT ${_offer})
      get_filename_component(_name ${_spec} DIRECTORY)
      get_filename_component(_name ${_name} NAME)
      list(APPEND ECCE_PACK_WITHOUT ${_name})
      list(REMOVE_ITEM _pack_specs ${_spec})
      list(APPEND ECCE_PACK_LEFT_OUT ${_spec})
    endif()
  endif()
endforeach()
if(ECCE_CODE_PACKS)
  set(ECCE_PACK_SPECS ${_pack_specs})
  # A packaged code still registered there (MOPAC) must leave the installed
  # descriptors too: code_packs writes copies without it, installed instead.
  if(PYTHON3_EXECUTABLE)
    list(APPEND ECCE_PACK_EXCLUDE_client REGEX "/config/ResourceDescriptor(Rxn)?\\.xml$" EXCLUDE)
  endif()
else()
  # A pack_only code exists as a pack or not at all: its files stay out of an
  # OFF install too, which would otherwise ship them unused.
  foreach(_spec ${_pack_specs})
    file(STRINGS ${_spec} _only REGEX "^pack_only[ \t]+yes")
    get_filename_component(_folder ${_spec} DIRECTORY)
    if(_only)
      list(APPEND ECCE_PACK_LEFT_OUT ${_spec})
    elseif(EXISTS ${_folder}/resource.xml)
      # Its files are built in here, so its registration must be too.
      get_filename_component(_name ${_folder} NAME)
      install(FILES ${_folder}/resource.xml DESTINATION data/client/config/codes
              RENAME ${_name}.xml COMPONENT client)
    endif()
  endforeach()
endif()
if(ECCE_PACK_SPECS OR ECCE_PACK_LEFT_OUT)
  foreach(_spec ${ECCE_PACK_SPECS} ${ECCE_PACK_LEFT_OUT})
    file(STRINGS ${_spec} _lines)
    foreach(_line ${_lines})
      string(REGEX REPLACE "#.*" "" _line "${_line}")
      string(REGEX MATCHALL "[^ \t]+" _words "${_line}")
      list(LENGTH _words _n)
      if(_n LESS 2)
        continue()
      endif()
      list(GET _words 0 _part)
      list(REMOVE_AT _words 0)
      set(_dir "")
      if(_part STREQUAL "cap")
        set(_dir data/client/cap)
        set(_var client)
      elseif(_part STREQUAL "pixmaps")
        set(_dir data/client/pixmaps)
        set(_var client)
      elseif(_part STREQUAL "verify")
        set(_dir data/client/config/verify)
        set(_var client)
      elseif(_part STREQUAL "parsers")
        set(_dir scripts/parsers)
        set(_var parsers)
      elseif(_part STREQUAL "codereg")
        set(_dir scripts/codereg)
        set(_var codereg)
      endif()
      if(_dir STREQUAL "")
        continue()
      endif()
      get_filename_component(_folder ${_spec} DIRECTORY)
      foreach(_glob ${_words})
        # A file in the pack's own folder is not in the install to begin with.
        file(GLOB _own ${_folder}/${_part}/${_glob})
        if(_own)
          continue()
        endif()
        file(GLOB _hits RELATIVE ${CMAKE_SOURCE_DIR}/${_dir} ${CMAKE_SOURCE_DIR}/${_dir}/${_glob})
        if(NOT _hits)
          message(FATAL_ERROR "${_spec}: no file matches ${_dir}/${_glob}")
        endif()
        foreach(_hit ${_hits})
          list(APPEND ECCE_PACK_EXCLUDE_${_var} PATTERN "${_hit}" EXCLUDE)
        endforeach()
      endforeach()
    endforeach()
  endforeach()
endif()


# --- src/util -> libecceutil.a ---
ecce_library(ecceutil
  src/util/chemutil
  src/util/command
  src/util/events
  src/util/exceptions
  src/util/genutil
  src/util/jms
  src/util/mdanalysis
  src/util/numerics
  src/util/units
)
target_compile_definitions(ecceutil PRIVATE ECCE_VERSION=\"${ECCE_VERSION_RAW}\")
if(ECCE_CODE_PACKS)
  target_compile_definitions(ecceutil PRIVATE ECCE_CODE_PACKS=1)
endif()
# A build that is not exactly the release tag names its commit in About, so
# a tester can tell which build they have.
set(ECCE_BUILD_COMMIT "")
find_package(Git QUIET)
if(GIT_FOUND AND EXISTS ${CMAKE_SOURCE_DIR}/.git)
  execute_process(COMMAND ${GIT_EXECUTABLE} -C ${CMAKE_SOURCE_DIR} rev-parse --short=8 HEAD
                  OUTPUT_VARIABLE _ecce_head OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  execute_process(COMMAND ${GIT_EXECUTABLE} -C ${CMAKE_SOURCE_DIR} tag --points-at HEAD
                  OUTPUT_VARIABLE _ecce_tags OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  string(REGEX MATCH "(^|\n)v${ECCE_VERSION_RAW}(\n|$)" _ecce_release "${_ecce_tags}")
  if(_ecce_head AND NOT _ecce_release)
    set(ECCE_BUILD_COMMIT "${_ecce_head}")
  endif()
  # Re-read on every commit: an incremental build otherwise kept naming the
  # commit of its first configure.
  if(EXISTS ${CMAKE_SOURCE_DIR}/.git/logs/HEAD)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                 ${CMAKE_SOURCE_DIR}/.git/logs/HEAD)
  endif()
endif()
target_compile_definitions(ecceutil PRIVATE ECCE_BUILD_COMMIT=\"${ECCE_BUILD_COMMIT}\")
# Messaging (src/util/jms) is MQTT 5 on libmosquitto.
pkg_check_modules(MOSQUITTO REQUIRED IMPORTED_TARGET libmosquitto)
target_link_libraries(ecceutil PUBLIC PkgConfig::MOSQUITTO)
# mosquitto 2.1 moved strerror, reason_string and the property calls into
# libmosquitto_common, which libmosquitto.pc does not name (MSYS2 2.1.4).
find_library(MOSQUITTO_COMMON_LIBRARY NAMES mosquitto_common
             HINTS ${MOSQUITTO_LIBRARY_DIRS})
if(MOSQUITTO_COMMON_LIBRARY)
  target_link_libraries(ecceutil PUBLIC ${MOSQUITTO_COMMON_LIBRARY})
endif()
if(WIN32)
  # POSIX regex (libtre) and Winsock, which libssh's callers use directly.
  target_link_libraries(ecceutil PUBLIC regex ws2_32)
endif()

# ------------------------------------------------------------------------
# Where an installed ECCE lives, and where its ecce-<app> wrappers go.
#
# Both default to what the .deb ships (/opt/ecce and /usr/bin), so packaging
# is unaffected. They are cache variables so that a developer can install to
# somewhere writable and skip sudo entirely:
#
#   cmake -B build-user -GNinja \
#         -DCMAKE_INSTALL_PREFIX=$HOME/.local/ecce \
#         -DECCE_HOME_DIR=$HOME/.local/ecce \
#         -DECCE_WRAPPER_DESTINATION=$HOME/.local/bin
#   cmake --build build-user --target install
#
# That matters for more than convenience: tests/apps can only exercise an
# INSTALLED build, so without this every test of a C++ change needs root.
# ------------------------------------------------------------------------
set(ECCE_HOME_DIR "/opt/ecce" CACHE PATH
    "Directory an installed ECCE runs from; wrappers export it as ECCE_HOME")
set(ECCE_WRAPPER_DESTINATION "/usr/bin" CACHE PATH
    "Where the ecce-<app> wrapper scripts are installed")
# A relocatable install (ECCE.app, which can be put anywhere) has wrappers
# that find ECCE_HOME relative to themselves; nothing from the build
# machine's paths may end up in it. Linux packages keep the fixed path.
option(ECCE_RELOCATABLE "Wrappers find ECCE_HOME relative to their own location" ${APPLE})
if(ECCE_RELOCATABLE)
  file(RELATIVE_PATH ECCE_HOME_REL "${ECCE_WRAPPER_DESTINATION}" "${ECCE_HOME_DIR}")
  file(READ ${CMAKE_SOURCE_DIR}/packaging/ecce-home.sh.in ECCE_HOME_SH)
  string(REPLACE "@ECCE_HOME_REL@" "${ECCE_HOME_REL}" ECCE_HOME_SH "${ECCE_HOME_SH}")
  string(STRIP "${ECCE_HOME_SH}" ECCE_HOME_SH)
else()
  set(ECCE_HOME_SH "export ECCE_HOME=\${ECCE_HOME:-${ECCE_HOME_DIR}}")
endif()


# results.h5: ECCE's internal results format and converters (wx-free).  The
# library is part of eccetdat: the job store writes the file and the orbital
# views read it, and both sit on top of tdat.
# Declared here, before the test blocks that ask for it; a fresh configure
# would otherwise see it undefined there and skip those tests.
option(ECCE_WITH_HDF5 "Build ecce-results and the results.h5 library (needs libhdf5-dev, C API)" ON)
set(ECCE_HAVE_RESULTSH5 OFF)
if(ECCE_WITH_HDF5)
  find_package(HDF5 COMPONENTS C)
  if(HDF5_FOUND)
    set(ECCE_HAVE_RESULTSH5 ON)
  else()
    message(STATUS "HDF5 not found: ecce-results and results.h5 are not built")
  endif()
endif()
if(ECCE_HAVE_RESULTSH5)
  add_compile_definitions(ECCE_HAVE_HDF5)
endif()

# --- src/tdat -> libeccetdat.a ---
ecce_library(eccetdat
  src/tdat/calcorg
  src/tdat/chemistry
  src/tdat/ffield
  src/tdat/nwmdtask
  src/tdat/properties
  src/tdat/reaction
  src/tdat/resources
  src/tdat/thermo
)
if(ECCE_HAVE_RESULTSH5)
  target_sources(eccetdat PRIVATE
    src/tdat/resultsh5/ResultsBasis.C src/tdat/resultsh5/ResultsH5Io.C
    src/tdat/resultsh5/ResultsConvert.C src/tdat/resultsh5/FragmentAnalysis.C
    src/tdat/resultsh5/NaturalPopulation.C src/tdat/resultsh5/MopacAux.C)
  target_include_directories(eccetdat PRIVATE ${HDF5_INCLUDE_DIRS})
  target_link_libraries(eccetdat PUBLIC ${HDF5_LIBRARIES})
endif()

# --- src/dsm -> 5 separate libraries, matching the old per-subdir mapping ---
ecce_library(eccexml    src/dsm/chemistry src/dsm/xml)
ecce_library(eccecipc   src/dsm/cipc)
if(WIN32)
  target_link_libraries(eccecipc PUBLIC ws2_32)
endif()
find_package(OpenSSL REQUIRED)
target_link_libraries(eccecipc PUBLIC OpenSSL::SSL OpenSSL::Crypto)
ecce_library(eccedav    src/dsm/dav)
ecce_library(eccedsi    src/dsm/edsiimpl)
target_link_libraries(eccedsi PUBLIC eccedock)
ecce_library(eccefaces  src/dsm/faces)

# --- src/viz -> libeccevizsg.a ---
ecce_library(eccevizsg
  src/viz/atomnodes
  src/viz/nodes
  src/viz/propsgcommands
  src/viz/sgcommands
)

# --- src/comm -> 4 separate libraries ---
ecce_library(eccecomm   src/comm/commtools)
ecce_library(eccecommxt src/comm/commxt)
ecce_library(eccercmd   src/comm/rcommand)
# SftpEDSI runs its operations through RCommand.
target_link_libraries(eccedsi PUBLIC eccercmd)
# Example outputs ship gzip-compressed (StoredCalcCopy::gunzip).
find_package(ZLIB REQUIRED)
target_link_libraries(eccedsi PUBLIC ZLIB::ZLIB)
target_link_libraries(eccetdat PUBLIC ecceutil)
# RCommand uses AuthCache: without this a program that links eccedsi but
# names eccetdat earlier fails with GNU ld (mold does not care about order).
# On Windows the apps link one RESCAN group, and eccercmd joins it instead
# (ecce_app): a dependency back into the group would be a cycle CMake refuses.
if(NOT WIN32)
  target_link_libraries(eccercmd PUBLIC eccetdat ecceutil)
  if(WIN32)
    target_link_libraries(eccercmd PUBLIC advapi32)  # SecretStore: Credential Manager
  endif()
endif()
# SshTransport needs libssh >= 0.10; without it the glob's copy is dropped
# and nothing else changes.
pkg_check_modules(LIBSSH IMPORTED_TARGET libssh>=0.10)
# ssh machines need libssh or the OpenSSH client; a build without libssh would
# only have the second, so configuration fails unless -DECCE_REQUIRE_LIBSSH=OFF.
option(ECCE_REQUIRE_LIBSSH "Fail configuration when libssh >= 0.10 is not found" ON)
if(ECCE_REQUIRE_LIBSSH AND NOT LIBSSH_FOUND)
  message(FATAL_ERROR "ECCE_REQUIRE_LIBSSH is ON but libssh >= 0.10 was not found (install libssh-dev / libssh-devel)")
endif()
if(LIBSSH_FOUND)
  target_link_libraries(eccercmd PUBLIC PkgConfig::LIBSSH)
  target_compile_definitions(eccercmd PUBLIC ECCE_HAVE_LIBSSH=1)
else()
  get_target_property(_rcmd_srcs eccercmd SOURCES)
  list(FILTER _rcmd_srcs EXCLUDE REGEX "/(SshTransport|SshMaster)\\.C$")
  set_property(TARGET eccercmd PROPERTY SOURCES ${_rcmd_srcs})
endif()
# --- src/inv -> libecceinv.a + libeccemoiv.a (libeccewxinv.a needs wx, TODO) ---
# Old build's src/inv/flclient/Makefile adds `pkg-config --cflags-only-I freetype2`
# on top of the baseline include dir: some FreeType headers (ft2build.h) live at
# the top of the freetype2 include tree, others (ftoutln.h etc, used elsewhere in
# this codebase) live one level down - both are needed.
# Same Homebrew-path gap as FREETYPE_UNQUALIFIED_INCLUDE_DIR above.
find_path(FREETYPE_ROOT_INCLUDE_DIR ft2build.h
  PATH_SUFFIXES freetype2
  PATHS /usr/include/freetype2 /usr/include
        /opt/homebrew/include/freetype2
        /usr/local/include/freetype2)
if(NOT FREETYPE_ROOT_INCLUDE_DIR)
  message(FATAL_ERROR "FreeType's ft2build.h not found -- searched the usual Linux and Homebrew locations")
endif()
if(ECCE_USE_COIN)
  # Only the FreeType font layer (flclient) is kept from the vendored core.
  ecce_library(ecceinv src/inv/flclient)
  target_compile_definitions(ecceinv PRIVATE NDEBUG)
  target_include_directories(ecceinv PRIVATE ${FREETYPE_ROOT_INCLUDE_DIR})
  target_link_libraries(ecceinv PUBLIC ${COIN_LIBRARY} OpenGL::GL OpenGL::GLU)
else()
  ecce_library(ecceinv
    src/inv/dbelements
    src/inv/dbengines
    src/inv/dbfields
    src/inv/dbnodes
    src/inv/dbsb
    src/inv/dbso
    src/inv/dbupgraders
    src/inv/flclient
    src/inv/image
    src/inv/interaction
    src/inv/nodekits
  )
  target_compile_definitions(ecceinv PRIVATE NDEBUG)
  target_link_libraries(ecceinv PRIVATE OpenGL::GL OpenGL::GLU)
  target_include_directories(ecceinv PRIVATE ${FREETYPE_ROOT_INCLUDE_DIR})
endif()
ecce_library(eccemoiv src/inv/moiv)
target_compile_definitions(eccemoiv PRIVATE NDEBUG)
target_link_libraries(eccemoiv PRIVATE OpenGL::GL OpenGL::GLU)

# ------------------------------------------------------------------------
# wxWidgets 2.8 -> 3.2 port (in progress). See
# claude/ecce-modernization-status.md in the project docs for what's done.
# ------------------------------------------------------------------------

# --- src/inv/wxinv -> libeccewxinv.a (Open Inventor / wxWidgets bridge) ---
ecce_library(eccewxinv src/inv/wxinv)
target_compile_definitions(eccewxinv PRIVATE NDEBUG ${wxWidgets_DEFINITIONS})
target_include_directories(eccewxinv PRIVATE ${wxWidgets_INCLUDE_DIRS})
target_link_libraries(eccewxinv PRIVATE ${wxWidgets_LIBRARIES} OpenGL::GL OpenGL::GLU)
if(ECCE_USE_COIN AND ECCE_GL_X11)
  find_package(OpenGL REQUIRED COMPONENTS EGL)
  target_link_libraries(eccewxinv PUBLIC OpenGL::EGL ${CMAKE_DL_LIBS})
endif()

# --- src/wxviz -> libeccewxviz.a ---
ecce_library(eccewxviz src/wxviz/viewer src/wxviz/viztools)
target_compile_definitions(eccewxviz PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(eccewxviz PRIVATE ${wxWidgets_INCLUDE_DIRS})
target_link_libraries(eccewxviz PRIVATE ${wxWidgets_LIBRARIES} OpenGL::GL OpenGL::GLU)

# --- src/wxgui -> 5 separate libraries, matching the old per-subdir mapping ---
ecce_library(eccewxgui
  src/wxgui/ewxClasses
  src/wxgui/jms
  src/wxgui/pertable
  src/wxgui/wxdialogs
  src/wxgui/wxtools
)
target_compile_definitions(eccewxgui PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(eccewxgui PRIVATE ${wxWidgets_INCLUDE_DIRS})
target_link_libraries(eccewxgui PRIVATE ${wxWidgets_LIBRARIES})

# ewxApp.C installs a g_log_set_writer_func() filter for a known-benign
# wxWidgets/GTK3 backend warning (see the comment there) -- needs GLib's
# own headers directly, which wxWidgets_INCLUDE_DIRS doesn't expose.
# GTK only: wx's macOS and Windows ports do not use GLib.
if(NOT APPLE)
  pkg_check_modules(GLIB2 REQUIRED glib-2.0)
  target_include_directories(eccewxgui PRIVATE ${GLIB2_INCLUDE_DIRS})
  target_link_libraries(eccewxgui PRIVATE ${GLIB2_LIBRARIES})
endif()

# ewxRaiseWindow() (ewxWindowUtils.C) calls gtk_window_present*() and, on an
# X11 display only, gdk_x11_get_server_time() (#120); needs gtk+-3.0 headers
# and library, same as eccewxplotctrl below.
pkg_check_modules(GTK3 QUIET gtk+-3.0)
if(GTK3_FOUND)
  target_include_directories(eccewxgui PRIVATE ${GTK3_INCLUDE_DIRS})
  target_link_libraries(eccewxgui PRIVATE ${GTK3_LIBRARIES} ${ECCE_X11_LIBS})
endif()

# WindowShot.C reads a window back from the window server on macOS.
if(APPLE)
  target_link_libraries(eccewxgui PRIVATE "-framework ApplicationServices")
endif()

ecce_library(eccewxguicomm src/wxgui/comm)
target_compile_definitions(eccewxguicomm PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(eccewxguicomm PRIVATE ${wxWidgets_INCLUDE_DIRS})
target_link_libraries(eccewxguicomm PRIVATE ${wxWidgets_LIBRARIES})

ecce_library(eccewxguimd src/wxgui/mdtools)
target_compile_definitions(eccewxguimd PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(eccewxguimd PRIVATE ${wxWidgets_INCLUDE_DIRS})
target_link_libraries(eccewxguimd PRIVATE ${wxWidgets_LIBRARIES})
# GROMACS Prepare shows the dialog a code pack brings for its source.
target_link_libraries(eccewxguimd PUBLIC ecce-details-wx)

ecce_library(eccewxguibasis src/wxgui/basistools)
target_compile_definitions(eccewxguibasis PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(eccewxguibasis PRIVATE ${wxWidgets_INCLUDE_DIRS})
target_link_libraries(eccewxguibasis PRIVATE ${wxWidgets_LIBRARIES})

ecce_library(eccewxplotctrl src/wxgui/wxplotctrl)
target_compile_definitions(eccewxplotctrl PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(eccewxplotctrl PRIVATE ${wxWidgets_INCLUDE_DIRS})
target_link_libraries(eccewxplotctrl PRIVATE ${wxWidgets_LIBRARIES})
# Old build's src/wxgui/wxplotctrl/Makefile adds `pkg-config --cflags-only-I
# gtk+-2.0` - this build targets wx3.2's GTK3 backend, so gtk+-3.0 is the
# equivalent (the old gtk+-2.0 dev package isn't even installed here).
pkg_check_modules(GTK3 QUIET gtk+-3.0)
if(GTK3_FOUND)
  target_include_directories(eccewxplotctrl PRIVATE ${GTK3_INCLUDE_DIRS})
endif()

ecce_library(eccewxthings src/wxgui/wxthings)
target_compile_definitions(eccewxthings PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(eccewxthings PRIVATE ${wxWidgets_INCLUDE_DIRS})
target_link_libraries(eccewxthings PRIVATE ${wxWidgets_LIBRARIES})

# ------------------------------------------------------------------------
# src/apps -> the final executables. Each old src/apps/<name>/Makefile
# defined PROGRAMS (usually one, matching the directory name) built from
# every .C file in that directory, plus an ECCE_LIBS list of which of the
# static libraries above to link against - see src/apps/<name>/Makefile in
# git history for the exact old lists these were transcribed from. A few
# apps (davutils, ecmd, jobstore) never included Makefile.wx at all and
# have no wx dependency; the rest all do. builder and vizthumbnail also
# pull in Makefile.gl (they link the Open Inventor/visualization stack).
# ------------------------------------------------------------------------

# Helper: define an executable from every .C source file in one directory.
# link_libs are this app's own ECCE_LIBS list (as CMake target names, i.e.
# without the old "-l" prefix - note libecceedsi.a is the CMake target
# "eccedsi" here, not "ecceedsi", see the src/dsm section above).
# MAIN names the one source of a thin main whose other code is the object
# libraries in OBJECTS (ecce_tool_objects); without MAIN, every .C file.
function(ecce_app name dir)
  cmake_parse_arguments(ECCE_APP "WX;GL" "MAIN" "LINK;OBJECTS" ${ARGN})
  if(ECCE_APP_MAIN)
    set(_srcs ${CMAKE_SOURCE_DIR}/${dir}/${ECCE_APP_MAIN})
    foreach(_o ${ECCE_APP_OBJECTS})
      list(APPEND _srcs $<TARGET_OBJECTS:${_o}>)
    endforeach()
  else()
    file(GLOB _srcs CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/${dir}/*.C)
  endif()
  add_executable(${name} ${_srcs})
  target_include_directories(${name} PRIVATE ${XercesC_INCLUDE_DIRS})
  if(ECCE_APP_WX)
    target_compile_definitions(${name} PRIVATE ${wxWidgets_DEFINITIONS})
    target_include_directories(${name} PRIVATE ${wxWidgets_INCLUDE_DIRS})
    target_link_libraries(${name} PRIVATE ${wxWidgets_LIBRARIES})
  endif()
  if(ECCE_APP_GL)
    target_link_libraries(${name} PRIVATE OpenGL::GL OpenGL::GLU)
  endif()
  if(WIN32)
    # The static libraries reference each other in cycles; GNU ld rescans a group.
    # eccedsi needs eccercmd (SftpEDSI), which must be inside the group.
    if("eccedsi" IN_LIST ECCE_APP_LINK AND NOT "eccercmd" IN_LIST ECCE_APP_LINK)
      list(APPEND ECCE_APP_LINK eccercmd)
    endif()
    target_link_libraries(${name} PRIVATE
      "$<LINK_GROUP:RESCAN,${ECCE_APP_LINK}>" ${XercesC_LIBRARIES})
  else()
    target_link_libraries(${name} PRIVATE ${ECCE_APP_LINK} ${XercesC_LIBRARIES})
  endif()
endfunction()

# Organizer, Builder and Calculation Editor are object libraries without
# their *App.C (which holds IMPLEMENT_APP), so that one program can hold
# several of them (#983); the programs stay thin mains over them. OBJECT,
# not STATIC, so every object is linked as before, including those reached
# only through static registration. The program takes the objects alone
# ($<TARGET_OBJECTS>); LINK here only gives the compile its include paths.
function(ecce_tool_objects lib dir)
  cmake_parse_arguments(T "" "" "SOURCES;EXCLUDE;LINK;INCLUDE" ${ARGN})
  if(T_SOURCES)
    set(_srcs ${T_SOURCES})
  else()
    file(GLOB _srcs CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/${dir}/*.C)
  endif()
  foreach(_f ${T_EXCLUDE})
    list(REMOVE_ITEM _srcs ${CMAKE_SOURCE_DIR}/${dir}/${_f})
  endforeach()
  add_library(${lib} OBJECT ${_srcs})
  target_compile_definitions(${lib} PRIVATE ${wxWidgets_DEFINITIONS})
  target_include_directories(${lib} PRIVATE ${XercesC_INCLUDE_DIRS}
    ${wxWidgets_INCLUDE_DIRS} ${T_INCLUDE})
  target_link_libraries(${lib} PRIVATE ${T_LINK})
endfunction()

# --- apps with no wx dependency ---
ecce_app(load_tgbs src/apps/davutils
  LINK eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil)
ecce_app(ecmd src/apps/ecmd
  LINK eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil)
# jobstore builds two independent single-file programs from this directory,
# each with its own main() - not combined into one binary (matches the old
# Makefile's "multiple PROGRAMS -> each from its own matching .o" rule).
add_executable(eccejobmaster src/apps/jobstore/eccejobmaster.C)
target_include_directories(eccejobmaster PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(eccejobmaster PRIVATE
  eccecommxt eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
  ${XercesC_LIBRARIES})
add_executable(eccejobcontrol src/apps/jobstore/eccejobcontrol.C)
target_include_directories(eccejobcontrol PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(eccejobcontrol PRIVATE
  eccecommxt eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
  ${XercesC_LIBRARIES})
# The wrappers ask it which data mode a session is in (#216).
add_executable(ecce-localdata src/apps/localdata/ecce-localdata.C)
target_include_directories(ecce-localdata PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-localdata PRIVATE ecceutil ${XercesC_LIBRARIES})
# The start question and Edit > Change Server... window (#240, #1155). Its
# question-free modes run before wx starts, so a plain start stays quick.
add_executable(ecce-first-start src/apps/firststart/ecce-first-start.C)
target_compile_definitions(ecce-first-start PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(ecce-first-start PRIVATE ${XercesC_INCLUDE_DIRS}
                           ${wxWidgets_INCLUDE_DIRS})
target_link_libraries(ecce-first-start PRIVATE ecceutil ${XercesC_LIBRARIES}
                      OpenSSL::SSL OpenSSL::Crypto ${wxWidgets_LIBRARIES})
if(WIN32)
  target_link_libraries(ecce-first-start PRIVATE ws2_32)
  set_target_properties(ecce-first-start PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
install(TARGETS ecce-first-start RUNTIME DESTINATION bin COMPONENT client)
# Launches Ready calculations inside the running session (#687).
add_executable(ecce-launch src/apps/launch/ecce-launch.C)
target_include_directories(ecce-launch PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-launch PRIVATE eccetdat ecceutil ${XercesC_LIBRARIES})
# Copies a calculation for rerun through the running Organizer (#825).
add_executable(ecce-rerun src/apps/launch/ecce-rerun.C)
target_include_directories(ecce-rerun PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-rerun PRIVATE eccetdat ecceutil ${XercesC_LIBRARIES})
# Terminates running calculations inside the running session (#695).
add_executable(ecce-terminate src/apps/launch/ecce-terminate.C)
target_include_directories(ecce-terminate PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-terminate PRIVATE eccetdat ecceutil ${XercesC_LIBRARIES})
# Sets a calculation's Annotation from the command line (#742); without a
# running session it writes through the data layer, as launchjob does.
add_executable(ecce-annotate src/apps/launch/ecce-annotate.C)
target_include_directories(ecce-annotate PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-annotate PRIVATE
  eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
  eccetdat ecceutil ${XercesC_LIBRARIES})
# Move and rename through the running Organizer (#824): one source, two tools.
foreach(_mv ecce-move ecce-rename ecce-copy ecce-mkdir)
  add_executable(${_mv} src/apps/launch/ecce-move.C)
  target_include_directories(${_mv} PRIVATE ${XercesC_INCLUDE_DIRS})
  target_link_libraries(${_mv} PRIVATE
    eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
    eccetdat ecceutil ${XercesC_LIBRARIES})
endforeach()
target_compile_definitions(ecce-rename PRIVATE ECCE_RENAME_COMMAND)
target_compile_definitions(ecce-copy PRIVATE ECCE_COPY_COMMAND)
target_compile_definitions(ecce-mkdir PRIVATE ECCE_MKDIR_COMMAND)
# Make Workflow / Move into Workflow from the command line (#807).
add_executable(ecce-workflow src/apps/launch/ecce-workflow.C)
target_include_directories(ecce-workflow PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-workflow PRIVATE
  eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
  eccetdat ecceutil ${XercesC_LIBRARIES})
# One calculation's setup applied to a list of structures (#621).
add_executable(ecce-series src/apps/launch/ecce-series.C)
target_include_directories(ecce-series PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-series PRIVATE
  eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
  eccetdat ecceutil ${XercesC_LIBRARIES})
# A table of names and SMILES as one calculation per row (#961).
add_executable(ecce-batch-smiles src/apps/launch/ecce-batch-smiles.C)
target_include_directories(ecce-batch-smiles PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-batch-smiles PRIVATE
  eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
  eccetdat ecceutil ${XercesC_LIBRARIES})
# The comparison view of a docking series: one row per ligand (#1373).
add_executable(ecce-dock-compare src/apps/dockcompare/ecce-dock-compare.C)
target_include_directories(ecce-dock-compare PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-dock-compare PRIVATE
  eccecommxt eccecomm eccercmd eccedsi eccedock eccedav eccecipc eccefaces eccexml
  eccetdat ecceutil ${XercesC_LIBRARIES})
# MLP site screening: host + one calculation per site, and the results (#728).
add_executable(ecce-site-screen src/apps/launch/ecce-site-screen.C)
target_include_directories(ecce-site-screen PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-site-screen PRIVATE
  eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
  eccetdat ecceutil ${XercesC_LIBRARIES})
# Reconnects calculations inside the running session.
add_executable(ecce-reconnect src/apps/launch/ecce-reconnect.C)
target_include_directories(ecce-reconnect PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-reconnect PRIVATE eccetdat ecceutil ${XercesC_LIBRARIES})
# Copies run-directory files into a calculation's Outputs inside the session.
add_executable(ecce-reparse src/apps/launch/ecce-reparse.C)
target_include_directories(ecce-reparse PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-reparse PRIVATE eccetdat ecceutil ${XercesC_LIBRARIES})

add_executable(ecce-fetch src/apps/launch/ecce-fetch.C)
target_include_directories(ecce-fetch PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-fetch PRIVATE eccetdat ecceutil ${XercesC_LIBRARIES})

add_executable(ecce-remote src/apps/launch/ecce-remote.C)
target_include_directories(ecce-remote PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-remote PRIVATE eccetdat ecceutil ${XercesC_LIBRARIES})
# ecce-machine-put and ecce-machine-run: the same program under two names (#1002).
foreach(_n ecce-machine-put ecce-machine-run)
  add_executable(${_n} src/apps/launch/ecce-remote.C)
  target_include_directories(${_n} PRIVATE ${XercesC_INCLUDE_DIRS})
  target_link_libraries(${_n} PRIVATE eccetdat ecceutil ${XercesC_LIBRARIES})
endforeach()
# The compute nodes a machine's jobs must not run on (#1401).
add_executable(ecce-exclude-nodes src/apps/launch/ecce-exclude-nodes.C)
target_include_directories(ecce-exclude-nodes PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-exclude-nodes PRIVATE eccetdat ecceutil ${XercesC_LIBRARIES})
# Speed distributions and MSD of a GROMACS run (the Builder's MD panels).
add_executable(mdanalysis src/apps/mdanalysis/mdanalysis.C)

target_link_libraries(mdanalysis PRIVATE ecceutil ${XercesC_LIBRARIES})
# The numerics of the analysis scripts (WHAM, diffraction, PCA and PLS), which so
# need no numpy (#1167).  -O3: the sums rely on the vectoriser, off at -O2.
if(NOT MSVC)
  set_source_files_properties(src/util/numerics/Diffraction.C src/util/numerics/Latent.C PROPERTIES COMPILE_OPTIONS -O3)
endif()
add_executable(ecce-numerics src/apps/numerics/ecce-numerics.C)
target_link_libraries(ecce-numerics PRIVATE ecceutil ${XercesC_LIBRARIES})
# An MO's atomic-orbital composition from a calculation folder (#161).
# Installed as bin/mocomp; its wrapper is ecce-mocomp like every CLI app's.
add_executable(mocomp src/apps/mocomp/mocomp.C)
target_include_directories(mocomp PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(mocomp PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES})
# Fragment-orbital composition of a calculation's MOs (#301); a development
# tool like mocomp, not installed.
add_executable(fragorb tools/modiagram/fragorb.C)
target_include_directories(fragorb PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(fragorb PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES})
# The density or one MO on a plane through a molecule (#215); a development
# tool like fragorb, not installed.
add_executable(densityplane src/apps/densityplane/densityplane.C)
target_include_directories(densityplane PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(densityplane PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES})
# Orbitals and density along a line through two atoms, or averaged about an
# atom; a development tool like densityplane, not installed.
add_executable(lineprofile src/apps/lineprofile/lineprofile.C)
target_include_directories(lineprofile PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(lineprofile PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES})
# PDBQT preparation for docking (#455).  wx-free and self-contained so the
# command, the job script and the editor cannot drift apart.
ecce_library(eccedock src/dock)
# Spawn, which starts Open Babel (#415).
# DockObabel.C needs ecceutil, which is not said here: eccetdat links eccedock, and
# the apps' RESCAN group would go round in a circle.  Who links eccedock adds it.
# Structure files read by the docking library open as a Fragment (#1343).
target_link_libraries(eccetdat PUBLIC eccedock)
add_executable(ecce-pdbqt src/apps/pdbqt/ecce-pdbqt.C)
target_link_libraries(ecce-pdbqt PRIVATE eccedock ecceutil)
# The receptor/ligand split for docking, shared by every caller (#1335).
add_executable(ecce-docksplit src/apps/docksplit/ecce-docksplit.C)
target_link_libraries(ecce-docksplit PRIVATE eccedock ecceutil)

# Coordination shells, hydrogen bonds and patterns (#693); the rules are in
# src/util/genutil/Contacts.C, shared with the Contacts panel.
add_executable(ecce-contacts src/apps/contacts/ecce-contacts.C)
target_link_libraries(ecce-contacts PRIVATE ecceutil)

# Binding-pocket detection (#1320): LIGSITE-style grid enclosure, wx-free.
add_executable(ecce-pockets src/apps/pockets/ecce-pockets.C)
target_link_libraries(ecce-pockets PRIVATE eccedock eccetdat ecceutil)
# Area and volume of the molecular surfaces, against exact formulas (#969).
add_executable(molsurface_test tests/surface/molsurface_test.C)
target_link_libraries(molsurface_test PRIVATE eccedock ecceutil)
add_test(NAME molsurface COMMAND molsurface_test)
# Accessible and excluded area per atom, polar and apolar (#1332).
add_executable(ecce-surface src/apps/surface/ecce-surface.C)
target_link_libraries(ecce-surface PRIVATE eccetdat eccedock ecceutil)
add_executable(surfacearea_test tests/surface/surfacearea_test.C)
target_link_libraries(surfacearea_test PRIVATE eccetdat eccedock ecceutil)
add_test(NAME surfacearea COMMAND surfacearea_test)
add_test(NAME surface_cli COMMAND ${PYTHON3_EXECUTABLE}
  ${CMAKE_SOURCE_DIR}/tests/surface/surface_cli_test.py $<TARGET_FILE:ecce-surface>)
add_executable(pocketfinder_test tests/dock/pocketfinder_test.C)
target_link_libraries(pocketfinder_test PRIVATE eccedock eccetdat ecceutil)
add_test(NAME pocketfinder
  COMMAND pocketfinder_test ${CMAKE_SOURCE_DIR}/tests/dock/fixtures/1iep.pdb)
set_tests_properties(pocketfinder PROPERTIES SKIP_RETURN_CODE 77
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=pocketfinder;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/pocketfinder-home")

# Recompute H, S, G from a calculation's stored frequencies with a chosen
# low-frequency treatment (#692); the thermochemistry lives in tdat/thermo.
add_executable(ecce-thermo
  src/apps/thermo/ecce-thermo.C src/apps/thermo/ThermoGather.C)
target_include_directories(ecce-thermo PRIVATE
  ${CMAKE_SOURCE_DIR}/src/apps/thermo ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-thermo PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil ${XercesC_LIBRARIES})
# ELF, LOL, RDG and sign(lambda2)rho as cube files from stored orbitals (#799, #800).
add_executable(ecce-density-field src/apps/densityfield/ecce-density-field.C)
target_include_directories(ecce-density-field PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-density-field PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES} Threads::Threads)
# Shared gathering with Organizer; the comparison itself lives in eccetdat.
add_executable(ecce-force-compare src/apps/forcecompare/forcecompare.C
  src/apps/organizer/CompareForcesGather.C
  src/apps/organizer/CompareEnergies.C src/apps/organizer/CompareEnergiesGather.C)
target_include_directories(ecce-force-compare PRIVATE
  ${CMAKE_SOURCE_DIR}/src/apps/organizer ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-force-compare PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil ${XercesC_LIBRARIES})

# Split density of states and charge difference of periodic cells (#704).
add_executable(ecce-periodic src/apps/periodic/periodic.C)
target_include_directories(ecce-periodic PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(ecce-periodic PRIVATE
  eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil ${XercesC_LIBRARIES})

# flock(1) for the session scripts where util-linux is absent (macOS).
if(NOT WIN32)   # the Windows client has no session scripts (#133)
  add_executable(ecce-flock src/apps/flock/ecce-flock.c)
  # `ecce` asks it whether this user's ECCE already runs before starting a
  # gateway that would sign in (#1069). libexec, as eccebroker: a program in
  # bin with a session id counts as an open ECCE window.
  add_executable(ecce-one-instance src/apps/oneinstance/ecce-one-instance.C
                 src/wxgui/jms/OneInstanceChannel.C)
  target_compile_definitions(ecce-one-instance PRIVATE ${wxWidgets_DEFINITIONS})
  target_include_directories(ecce-one-instance PRIVATE ${wxWidgets_INCLUDE_DIRS})
  target_link_libraries(ecce-one-instance PRIVATE ${wxWidgets_LIBRARIES})
  install(TARGETS ecce-one-instance RUNTIME DESTINATION libexec COMPONENT client)
endif()
# The server half of "ecce -admin" on a -remote client (SiteRequest).
add_executable(ecce-site-admin src/apps/siteadmin/ecce-site-admin.C)
target_link_libraries(ecce-site-admin PRIVATE eccetdat ecceutil)
# ECCE's connection master for the built-in ssh client (#1284).
if(LIBSSH_FOUND)
  add_executable(eccesshmaster src/apps/sshmaster/eccesshmaster.C)
  target_include_directories(eccesshmaster PRIVATE ${XercesC_INCLUDE_DIRS})
  target_link_libraries(eccesshmaster PRIVATE
    eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
    ${XercesC_LIBRARIES})
endif()
add_executable(eccejobstore src/apps/jobstore/eccejobstore.C)
target_include_directories(eccejobstore PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(eccejobstore PRIVATE
  eccecommxt eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
  ${XercesC_LIBRARIES})

# --- wx apps ---
set(ECCE_CALCED_LINK eccewxguibasis ecce-details-wx eccecomm eccercmd eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil)
ecce_tool_objects(calced-objs src/apps/calced EXCLUDE CalcEdApp.C
  LINK ${ECCE_CALCED_LINK})
ecce_app(calced src/apps/calced WX MAIN CalcEdApp.C OBJECTS calced-objs
  LINK ${ECCE_CALCED_LINK})
ecce_app(gateway src/apps/gateway WX
  LINK eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil)
set(ECCE_LAUNCHER_LINK eccecommxt eccecomm eccercmd eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil)
ecce_tool_objects(launcher-objs src/apps/launcher EXCLUDE WxLauncherApp.C
  LINK ${ECCE_LAUNCHER_LINK})
ecce_app(launcher src/apps/launcher WX MAIN WxLauncherApp.C OBJECTS launcher-objs
  LINK ${ECCE_LAUNCHER_LINK})
set(ECCE_MACHBROWSER_LINK eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccercmd eccetdat ecceutil)
ecce_tool_objects(machbrowser-objs src/apps/machbrowser EXCLUDE MachineBrowserApp.C
  LINK ${ECCE_MACHBROWSER_LINK})
ecce_app(machbrowser src/apps/machbrowser WX MAIN MachineBrowserApp.C OBJECTS machbrowser-objs
  LINK ${ECCE_MACHBROWSER_LINK})
# eccercmd for RCommand::localityNote (#144), the same decision the launch makes.
# eccecomm for CodePrograms, the program names Find and first start share.
set(ECCE_MACHREGISTER_LINK eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccercmd eccecomm eccetdat ecceutil)
ecce_tool_objects(machregister-objs src/apps/machregister EXCLUDE WxMachineRegisterApp.C
  LINK ${ECCE_MACHREGISTER_LINK})
ecce_app(machregister src/apps/machregister WX MAIN WxMachineRegisterApp.C OBJECTS machregister-objs
  LINK ${ECCE_MACHREGISTER_LINK})
# The MD editors also open in the Organizer's process (#983).
set(ECCE_MDED_LINK eccewxguimd eccewxgui eccewxplotctrl eccewxthings eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil)
foreach(_md mddynamics:MDDynamicsApp mdenergy:MDEnergyApp mdoptimize:MDOptimizeApp gmxprepare:GmxPrepareApp)
  string(REPLACE ":" ";" _md "${_md}")
  list(GET _md 0 _md_dir)
  list(GET _md 1 _md_main)
  ecce_tool_objects(${_md_dir}-objs src/apps/${_md_dir} EXCLUDE ${_md_main}.C LINK ${ECCE_MDED_LINK})
  ecce_app(${_md_dir} src/apps/${_md_dir} WX MAIN ${_md_main}.C OBJECTS ${_md_dir}-objs
    LINK ${ECCE_MDED_LINK})
endforeach()
set(ECCE_MDPREP_LINK eccewxgui eccewxplotctrl eccewxthings eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil)
ecce_tool_objects(mdprepare-objs src/apps/mdprepare EXCLUDE PrepareApp.C
  LINK ${ECCE_MDPREP_LINK})
ecce_app(mdprepare src/apps/mdprepare WX MAIN PrepareApp.C OBJECTS mdprepare-objs
  LINK ${ECCE_MDPREP_LINK})
ecce_app(msgdialog src/apps/messagedialog WX
  LINK eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil)
ecce_app(metadyn src/apps/metadyn WX
  LINK eccecomm eccercmd eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil)
set(ECCE_ORGANIZER_LINK eccewxguicomm eccecommxt eccecomm eccercmd eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil)
# Organizer sources the Builder uses too ("New Calculation from Selected"
# makes workflow steps, #708; the wait of an import, #628): compiled once,
# linked into both.
set(ECCE_ORGANIZER_SHARED WorkflowSteps.C Recipe.C KeyData.C ReconnectSelected.C
  CompareEnergies.C CompareEnergiesGather.C)
list(TRANSFORM ECCE_ORGANIZER_SHARED PREPEND ${CMAKE_SOURCE_DIR}/src/apps/organizer/
  OUTPUT_VARIABLE _org_shared)
ecce_tool_objects(organizer-shared-objs src/apps/organizer SOURCES ${_org_shared}
  LINK ${ECCE_ORGANIZER_LINK})
ecce_tool_objects(organizer-objs src/apps/organizer
  EXCLUDE CalcMgrApp.C ${ECCE_ORGANIZER_SHARED}
  LINK ${ECCE_ORGANIZER_LINK}
  INCLUDE ${CMAKE_SOURCE_DIR}/src/apps/builder)  # XYPlotCanvas.H (#709)
ecce_app(hostkeydialog src/apps/hostkeydialog WX
  LINK eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil)
ecce_app(passdialog src/apps/passdialog WX
  LINK eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil)
set(ECCE_PERTABLE_LINK eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil)
ecce_tool_objects(pertable-objs src/apps/pertable EXCLUDE PerTabApp.C
  LINK ${ECCE_PERTABLE_LINK})
ecce_app(pertable src/apps/pertable WX MAIN PerTabApp.C OBJECTS pertable-objs
  LINK ${ECCE_PERTABLE_LINK})
ecce_app(solvate src/apps/solvate WX
  LINK eccecomm eccercmd eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil)

# Native replacement for the wxPython Details dialogs: reads the .dlg files
# next to scripts/codereg/*.py.  The engine is src/wxgui/details: a wx-free
# core (parser, rules, model; unit-tested by details_unit) and a wx view.  It
# links nothing else of ECCE's; JCode::getTheoryRunTypeEditorNames starts it
# unless ECCE_PYTHON_DIALOGS is set.  Not in ECCE_GUI_APPS: no wrapper script,
# it is never run by hand.
add_library(ecce-details-core STATIC
  src/wxgui/details/DetailsRules.cpp src/wxgui/details/DetailsModel.cpp)
target_include_directories(ecce-details-core PUBLIC src/wxgui/details)
add_library(ecce-details-wx STATIC src/wxgui/details/DetailsPanel.cpp)
target_compile_definitions(ecce-details-wx PUBLIC ${wxWidgets_DEFINITIONS})
target_include_directories(ecce-details-wx PUBLIC ${wxWidgets_INCLUDE_DIRS})
target_link_libraries(ecce-details-wx PUBLIC ecce-details-core
                      ${wxWidgets_LIBRARIES})
add_executable(ecce-dialog src/apps/codereg-dialog/ecce-dialog.cpp
  src/wxgui/ewxClasses/WheelScrolls.C)
target_include_directories(ecce-dialog PRIVATE ${CMAKE_SOURCE_DIR}/include ${GTK3_INCLUDE_DIRS})
target_link_libraries(ecce-dialog PRIVATE ecce-details-wx ${GTK3_LIBRARIES})
if(WIN32)
  set_target_properties(ecce-dialog PROPERTIES WIN32_EXECUTABLE ON)
endif()
add_executable(details_unit_test tests/details/details_unit_test.cpp)
target_link_libraries(details_unit_test PRIVATE ecce-details-core)
add_executable(details_grow_test tests/details/details_grow_test.cpp)
target_link_libraries(details_grow_test PRIVATE ecce-details-wx)
add_executable(details_width_test tests/details/details_width_test.cpp)
target_link_libraries(details_width_test PRIVATE ecce-details-wx)
install(TARGETS ecce-dialog RUNTIME DESTINATION bin COMPONENT client)

# --- wx + GL apps ---
set(ECCE_BUILDER_LINK eccedock eccewxguicomm eccewxviz eccewxinv eccevizsg eccemoiv ecceinv eccecommxt eccecomm eccercmd
       eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
       ${ECCE_X11_LIBS} jpeg freetype)
ecce_tool_objects(builder-objs src/apps/builder EXCLUDE BuilderApp.C
  LINK ${ECCE_BUILDER_LINK} OpenGL::GL OpenGL::GLU
  INCLUDE ${CMAKE_SOURCE_DIR}/src/apps/organizer)
# "New Calculation from Selected" makes workflow steps (#708).
ecce_app(builder src/apps/builder WX GL MAIN BuilderApp.C
  OBJECTS builder-objs organizer-shared-objs LINK ${ECCE_BUILDER_LINK})
target_include_directories(builder PRIVATE ${CMAKE_SOURCE_DIR}/src/apps/organizer)
# The Organizer opens Builder, Calculation Editor and MD editor windows in
# its own process with ECCE_ONE_PROCESS=1 (#983), so it links their objects.
ecce_app(organizer src/apps/organizer WX GL MAIN CalcMgrApp.C
  OBJECTS organizer-objs organizer-shared-objs builder-objs calced-objs
    mddynamics-objs mdenergy-objs mdoptimize-objs gmxprepare-objs mdprepare-objs launcher-objs
    pertable-objs machbrowser-objs machregister-objs
  LINK eccewxguimd eccewxguibasis ecce-details-wx ${ECCE_BUILDER_LINK})
target_include_directories(organizer PRIVATE ${CMAKE_SOURCE_DIR}/src/apps/builder)
ecce_app(vizthumbnail src/apps/vizthumbnail WX GL
  LINK eccewxviz eccewxinv eccevizsg eccemoiv ecceinv eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil ${ECCE_X11_LIBS} jpeg freetype)

# Headless scene renderer for comparing the vendored and Coin viewer builds
# (tools/coin/compare.sh); built only on request.
ecce_app(viewer-scenes tools/coin WX GL
  LINK eccewxviz eccewxinv eccevizsg eccemoiv ecceinv eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil ${ECCE_X11_LIBS} jpeg freetype)
set_target_properties(viewer-scenes PROPERTIES EXCLUDE_FROM_ALL TRUE)

# Renders .rgb files through VizRender and converts them (tests/look/imageconv.py).
ecce_app(render-rgb tests/look/imageconv WX GL
  LINK eccewxviz eccewxinv eccevizsg eccemoiv ecceinv eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil ${ECCE_X11_LIBS} jpeg freetype)
set_target_properties(render-rgb PROPERTIES EXCLUDE_FROM_ALL TRUE)

# Paints the spectrum canvas onto a bitmap (tests/spectrum, #214); needs a
# display (xvfb-run).  Built with `all`: spectrum_canvas fails without it.
ecce_app(spectrum-render tools/spectrum WX LINK eccetdat ecceutil)
target_include_directories(spectrum-render PRIVATE ${CMAKE_SOURCE_DIR}/src/apps/builder)

# Coin only: the EGL offscreen path with no wx and no display.
if(ECCE_USE_COIN)
  add_executable(offscreen-check EXCLUDE_FROM_ALL tools/coin/offscreen/offscreen-check.C)
  # eccewxinv's SoWxRenderArea uses GLPath, which lives in ecceutil.
  target_link_libraries(offscreen-check PRIVATE eccewxinv ecceutil ${COIN_LIBRARY} ${wxWidgets_LIBRARIES} OpenGL::GL)
  target_include_directories(offscreen-check PRIVATE ${wxWidgets_INCLUDE_DIRS})
endif()
# Coin's glue display is the offscreen one, not an EGL X11 display (#237);
# ctest coin_egl_display. Exports eglglue_display, as an EGL-only Coin does.
if(ECCE_USE_COIN AND ECCE_GL_X11)
  add_executable(egl-display-check tools/coin/offscreen/egl-display-check.C)
  # eccewxinv's SoWxRenderArea uses GLPath, which lives in ecceutil.
  target_link_libraries(egl-display-check PRIVATE eccewxinv ecceutil ${COIN_LIBRARY} ${wxWidgets_LIBRARIES} OpenGL::GL)
  target_include_directories(egl-display-check PRIVATE ${wxWidgets_INCLUDE_DIRS})
  set_target_properties(egl-display-check PROPERTIES ENABLE_EXPORTS ON)
endif()

# Frame-time benchmark for the molecule viewer (tools/viewer-bench); built
# only on request, by tools/viewer-bench/run.sh.
# It calls glX directly, so only where the viewer's GL is X11.
if(ECCE_GL_X11)
  ecce_app(viewer-bench tools/viewer-bench WX GL
    LINK eccewxviz eccewxinv eccevizsg eccemoiv ecceinv eccewxgui eccewxplotctrl eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil ${ECCE_X11_LIBS} jpeg freetype)
  set_target_properties(viewer-bench PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()

# --- src/apps/symmetry -> standalone symmetry helpers, no wx involvement.
# Mirrors the old Makefile's "default:" target exactly (testnames is a
# dev/test-only program the old default build skipped - left out here too).
# Each program links only the specific .f/.f90 object files its old Makefile
# rule listed, not every source file in the directory (unlike ecce_app(),
# which links a whole directory - this old Makefile was per-program instead).
function(ecce_fortran_app name)
  cmake_parse_arguments(ECCE_FAPP "" "" "SOURCES" ${ARGN})
  add_executable(${name} ${ECCE_FAPP_SOURCES})
  # Several of these programs independently compile the same spnames.f90 /
  # spgen.f90 module sources - give each target its own .mod output
  # directory so Ninja doesn't see two targets writing the same
  # spnames.mod/spgen.mod file (they're identical content, but CMake/Ninja
  # doesn't know that and refuses to build with a shared output).
  set_target_properties(${name} PROPERTIES
    Fortran_MODULE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/${name}.mod)
  # The Fortran runtime comes with the compiler, not the OS: link it in
  # so the app bundles no libgfortran and its minimum macOS stays ours.
  if(APPLE)
    target_link_options(${name} PRIVATE -static-libgfortran -static-libgcc -static-libquadmath)
  endif()
endfunction()

set(_sym_dir ${CMAKE_SOURCE_DIR}/src/apps/symmetry)
ecce_fortran_app(autosym
  SOURCES ${_sym_dir}/autosym.f ${_sym_dir}/geom_hnd.f ${_sym_dir}/deter3.f ${_sym_dir}/errquit.f)
# The migrated point-group helpers share the molecular tables and group
# closure code with cleansym_cpp. The Fortran binaries stay installed:
# SymmetryOps.C says which of the two runs by default (#1458).
set(_sym_cpp_common ${_sym_dir}/spnames.cpp
  ${_sym_dir}/spgen_periodic.cpp ${_sym_dir}/gensym.cpp
  ${_sym_dir}/deter3.cpp ${_sym_dir}/errquit.cpp
  ${_sym_dir}/symmetry_fragments.cpp)
# The C++ port, the default since #1458; the Fortran is the reference. Which of
# several equivalent frames they choose can hang on the last bit, so neither
# may fuse multiply and add (arm64 compilers do by default).
add_executable(autosym_cpp ${_sym_dir}/autosym.cpp ${_sym_cpp_common})
target_compile_options(autosym PRIVATE -ffp-contract=off)
if(NOT MSVC)
  target_compile_options(autosym_cpp PRIVATE -ffp-contract=off)
endif()
ecce_fortran_app(getfrag
  SOURCES ${_sym_dir}/getfrag.f ${_sym_dir}/findfrag.f ${_sym_dir}/spnames.f90 ${_sym_dir}/spgen.f90
          ${_sym_dir}/deter3.f ${_sym_dir}/dctr.f ${_sym_dir}/gensym.f ${_sym_dir}/errquit.f)
add_executable(getfrag_cpp ${_sym_dir}/getfrag.cpp ${_sym_cpp_common})
# Which of several equivalent atoms they keep hangs on the last bit too.
target_compile_options(getfrag PRIVATE -ffp-contract=off)
if(NOT MSVC)
  target_compile_options(getfrag_cpp PRIVATE -ffp-contract=off)
endif()
ecce_fortran_app(genmol
  SOURCES ${_sym_dir}/genmol.f ${_sym_dir}/dosymops.f ${_sym_dir}/spnames.f90 ${_sym_dir}/spgen.f90
          ${_sym_dir}/deter3.f ${_sym_dir}/dctr.f ${_sym_dir}/gensym.f ${_sym_dir}/errquit.f)
add_executable(genmol_cpp ${_sym_dir}/genmol.cpp ${_sym_cpp_common})
ecce_fortran_app(genmollat
  SOURCES ${_sym_dir}/genmollat.f ${_sym_dir}/dosymops.f ${_sym_dir}/spnames.f90 ${_sym_dir}/spgen.f90
          ${_sym_dir}/deter3.f ${_sym_dir}/dctr.f ${_sym_dir}/gensym.f ${_sym_dir}/errquit.f)
add_executable(genmollat_cpp ${_sym_dir}/genmollat.cpp ${_sym_cpp_common})
# Added for the symmetry analysis behind the MO diagrams (#132): gensym
# already turns a group name into its operation matrices, and nothing
# outside these Fortran tools could reach them.
ecce_fortran_app(symops
  SOURCES ${_sym_dir}/symops.f ${_sym_dir}/spnames.f90 ${_sym_dir}/spgen.f90
          ${_sym_dir}/deter3.f ${_sym_dir}/dctr.f ${_sym_dir}/gensym.f ${_sym_dir}/errquit.f)
add_executable(symops_cpp ${_sym_dir}/symops.cpp ${_sym_cpp_common})
ecce_fortran_app(cleansym
  SOURCES ${_sym_dir}/cleansym.f ${_sym_dir}/sym_avg.f ${_sym_dir}/spnames.f90 ${_sym_dir}/spgen.f90
          ${_sym_dir}/deter3.f ${_sym_dir}/dctr.f ${_sym_dir}/gensym.f ${_sym_dir}/errquit.f)
# C++ port of the complete cleansym molecular operation/projection path.
# The default since #1458; ECCE_CXX_SYMMETRY=0 selects the Fortran one.
add_executable(cleansym_cpp
  ${_sym_dir}/cleansym.cpp ${_sym_dir}/sym_avg.cpp ${_sym_dir}/spnames.cpp
  ${_sym_dir}/spgen_periodic.cpp ${_sym_dir}/gensym.cpp ${_sym_dir}/deter3.cpp
  ${_sym_dir}/errquit.cpp)

# ------------------------------------------------------------------------
# The messaging gateway: packaging/gateway/ecce-gateway-* start a per-user
# mosquitto on a Unix socket (or point the processes at a central or shared
# broker) and write the broker file src/util/jms/MqttLink.C reads. The
# broker is the distribution's mosquitto package; nothing is built here.
# ------------------------------------------------------------------------

# Help content: the pages the Help buttons open, read from this install
# (data/client/WebHelp/EcceHelp) in every deployment mode, a central server
# included (BrowserHelp.C). Extract the vendored help content
# (data/admin/dataserver/help/eccehelp.tar) into the layout help.urls'
# entries expect: an "EcceHelp/" subdirectory containing homepage.html, etc.
# The tarball's PNNL cgi-bin (cshelp, toolhelp, the feedback forms) is
# dropped: the pages need none of it, and it was the only Perl left on the
# data server.
set(_ecce_help_tarball ${CMAKE_SOURCE_DIR}/data/admin/dataserver/help/eccehelp.tar)
if(EXISTS ${_ecce_help_tarball})
  add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/ecce-help-extracted/EcceHelp/homepage.html
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/ecce-help-extracted/EcceHelp
    COMMAND ${CMAKE_COMMAND} -E chdir ${CMAKE_BINARY_DIR}/ecce-help-extracted/EcceHelp
            ${CMAKE_COMMAND} -E tar xf ${_ecce_help_tarball}
    # The vendored tarball itself ships 3 genuinely corrupt entries under
    # basis/ and builder/ -- filenames containing literal HTML markup
    # (quotes, "<", ">", spaces, e.g. `overview_top"> <!-- #begineditable
    # "title.html`), not real help pages. Confirmed via `tar tf` against
    # the tarball directly -- this is decades-old corruption in the
    # vendored PNNL content itself, not something this build introduced.
    # Harmless for a DEB build (dpkg-deb tolerates the odd filename) but
    # a real, reproducible CI failure for RPM packaging specifically
    # ("CPack Error: Problem compressing the directory" -- rpmbuild's
    # file-list handling rejects them outright), and not guaranteed safe
    # on every filesystem/locale a DEB build might run under either.
    # None of these 3 files are reachable from help.urls or any real
    # navigation path (their "content" is a stray HTML comment fragment,
    # not a page), so deleting them costs nothing.
    COMMAND bash -c "find '${CMAKE_BINARY_DIR}/ecce-help-extracted/EcceHelp' -name '*begineditable*' -delete"
    COMMAND ${CMAKE_COMMAND} -E remove_directory ${CMAKE_BINARY_DIR}/ecce-help-extracted/EcceHelp/cgi-bin
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    COMMENT "Extracting vendored ECCE help content"
  )
  add_custom_target(ecce_help ALL
    DEPENDS ${CMAKE_BINARY_DIR}/ecce-help-extracted/EcceHelp/homepage.html)

  # Client content: every mode opens these pages as files.
  install(DIRECTORY ${CMAKE_BINARY_DIR}/ecce-help-extracted/EcceHelp
          DESTINATION data/client/WebHelp
          COMPONENT client)
  set(ECCE_HELP_AVAILABLE TRUE)
else()
  message(WARNING "No vendored help tarball at ${_ecce_help_tarball} - "
                   "Help buttons will open the home-page fallback with no content.")
  set(ECCE_HELP_AVAILABLE FALSE)
endif()

if(EXISTS ${CMAKE_SOURCE_DIR}/siteconfig/DataServers)
  file(READ ${CMAKE_SOURCE_DIR}/siteconfig/DataServers _dataservers_contents)
  # The checked-in template points at the
  # real PNNL production server; repoint it at the data server this
  # package installs and starts locally (see ecce-dataserver-start for
  # the matching port). Both the default <Url> and the <BasisSet> URL
  # share this hostname, and nothing else in the file does, so one
  # substring replace covers both.
  string(REPLACE "eccetera.emsl.pnl.gov" "localhost"
    _dataservers_contents "${_dataservers_contents}")
  file(WRITE ${CMAKE_BINARY_DIR}/siteconfig-local/DataServers "${_dataservers_contents}")
endif()

if(EXISTS ${CMAKE_SOURCE_DIR}/siteconfig/site_runtime)
  file(READ ${CMAKE_SOURCE_DIR}/siteconfig/site_runtime _site_runtime_contents)
  # ECCE_AUTO_ACCOUNTS drives EDSIServerCentral::checkServerSetup()'s
  # self-service account-creation POST against cgi-bin/ecce_accounts,
  # which this package doesn't install (the Perl CGI auto-provisioning
  # flow is deliberately deferred, see packaging/dataserver/ -- a missing
  # CGI degrades gracefully in the client, but there's no reason to
  # attempt a request that can never succeed). Flip it off; accounts are
  # created with ecce-dataserver-adduser instead.
  string(REGEX REPLACE
    "ECCE_AUTO_ACCOUNTS[ \t]+yes"
    "ECCE_AUTO_ACCOUNTS no"
    _site_runtime_contents "${_site_runtime_contents}")
  file(WRITE ${CMAKE_BINARY_DIR}/siteconfig-local/site_runtime "${_site_runtime_contents}")
endif()

# Single directory install for everything in siteconfig/ *except* the
# files rewritten above, which install from their resolved
# siteconfig-local/ copies instead. (Deliberately one combined
# install(DIRECTORY) rather than one per rewritten file above -- two
# separate install(DIRECTORY siteconfig/ ...) calls with different
# exclude sets would both run at install time and race on which version
# of the non-excluded files wins.)
# siteconfig/ is entirely client-side config: it tells a CLIENT install
# where to find servers (DataServers, RemoteServer/),
# what compute resources/queues exist (Machines, Queues, CONFIG-Examples),
# and how it should behave (site_runtime). Nothing under server/ reads
# any of it -- the data server and broker are configured from
# packaging/dataserver and packaging/gateway instead. So it goes whole
# into the client component with no split needed.
# The Windows and macOS clients do not ship the example "dummy" machine
# (manual submission to an unreachable cluster): a desktop install starts
# with localhost alone.
set(_siteconfig_excludes)
if(WIN32 OR APPLE)
  file(READ ${CMAKE_SOURCE_DIR}/siteconfig/Machines _machines)
  string(REGEX REPLACE "# A machine ECCE never contacts[^\n]*\n(#[^\n]*\n)*dummy\t[^\n]*\n" ""
         _machines "${_machines}")
  file(WRITE ${CMAKE_BINARY_DIR}/siteconfig-local/Machines "${_machines}")
  file(READ ${CMAKE_SOURCE_DIR}/siteconfig/Queues _queues)
  string(REPLACE "Queues: localhost dummy" "Queues: localhost" _queues "${_queues}")
  string(REGEX REPLACE "\ndummy\\|[^\n]*" "" _queues "${_queues}")
  file(WRITE ${CMAKE_BINARY_DIR}/siteconfig-local/Queues "${_queues}")
  install(FILES ${CMAKE_BINARY_DIR}/siteconfig-local/Machines
                ${CMAKE_BINARY_DIR}/siteconfig-local/Queues
          DESTINATION siteconfig COMPONENT client)
  set(_siteconfig_excludes PATTERN "Machines" EXCLUDE PATTERN "Queues" EXCLUDE
      PATTERN "CONFIG.dummy" EXCLUDE PATTERN "dummy.Q" EXCLUDE)
endif()
install(DIRECTORY ${CMAKE_SOURCE_DIR}/siteconfig/ DESTINATION siteconfig
        COMPONENT client
        PATTERN "RemoteServer" EXCLUDE
        PATTERN "DataServers" EXCLUDE
        PATTERN "site_runtime" EXCLUDE
        ${_siteconfig_excludes})
install(FILES ${CMAKE_BINARY_DIR}/siteconfig-local/DataServers
              ${CMAKE_BINARY_DIR}/siteconfig-local/site_runtime
        DESTINATION siteconfig
        COMPONENT client)

# ecce-gateway-{start,stop,status,reap}: start and stop the session's
# broker and keep the broker files: ECCE's own for a local session (#990,
# #1007), mosquitto for a server account. (ecce-broker-win is only the
# ECCE_BROKER=mosquitto escape hatch on Windows.) Client-side, since a client
# on its own machine runs its own broker unless it uses -remote.
install(PROGRAMS
          ${CMAKE_SOURCE_DIR}/packaging/gateway/ecce-gateway-start
          ${CMAKE_SOURCE_DIR}/packaging/gateway/ecce-gateway-stop
          ${CMAKE_SOURCE_DIR}/packaging/gateway/ecce-gateway-status
          ${CMAKE_SOURCE_DIR}/packaging/gateway/ecce-gateway-reap
          ${CMAKE_SOURCE_DIR}/packaging/gateway/ecce-find-mosquitto
          ${CMAKE_SOURCE_DIR}/packaging/windows/ecce-broker-win
          ${CMAKE_SOURCE_DIR}/packaging/nwchem/ecce-nwchem-datadir
        DESTINATION bin
        COMPONENT client)
# ecce.cmd's background antivirus check and start-up card (#522).
if(WIN32)
  install(PROGRAMS
            ${CMAKE_SOURCE_DIR}/packaging/windows/ecce-prewarm
            ${CMAKE_SOURCE_DIR}/packaging/windows/ecce-splash
          DESTINATION bin
          COMPONENT client)
endif()
# Sourced by the scripts above, the wrappers and `ecce` (#233).
install(FILES ${CMAKE_SOURCE_DIR}/packaging/gateway/ecce-session-lib.sh
        DESTINATION bin
        COMPONENT client)
# Deployment mode 3, the site's shared broker (GETTING_STARTED.md,
# "Deployment modes"). ecce-broker-setup writes siteconfig/SharedBroker,
# which the clients read, so it goes with them; ecce-broker-run and the
# unit run the broker, so they go with its config. The unit is installed
# beside that config rather than into /usr/lib/systemd/system, so a
# non-root prefix install still works; ecce-broker-setup prints the
# `systemctl link` for it.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/packaging/gateway/ecce-broker-setup
        DESTINATION bin
        COMPONENT client)
# Ubuntu 26.04's mosquitto AppArmor profile (#646); run by the client's
# maintainer scripts.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/packaging/gateway/ecce-apparmor-mosquitto
        DESTINATION bin
        COMPONENT client)
install(PROGRAMS ${CMAKE_SOURCE_DIR}/packaging/gateway/ecce-broker-run
        DESTINATION bin
        COMPONENT server)
if(NOT APPLE AND NOT WIN32)   # no systemd there
  configure_file(${CMAKE_SOURCE_DIR}/packaging/gateway/ecce-broker.service.in
                 ${CMAKE_BINARY_DIR}/systemd/ecce-broker.service @ONLY)
  install(FILES ${CMAKE_BINARY_DIR}/systemd/ecce-broker.service
          DESTINATION server/systemd
          COMPONENT server)
endif()
# The broker plugin that checks logins against the data server's users
# file (a central server's broker, ecce-gateway-start). Needs mosquitto's
# plugin header and apr-util, whose apr_password_validate reads htpasswd's
# hash formats.
if(NOT APPLE AND NOT WIN32)   # macOS and Windows run no central server
  pkg_check_modules(APRUTIL REQUIRED IMPORTED_TARGET apr-util-1)
  find_path(MOSQUITTO_PLUGIN_INCLUDE_DIR mosquitto_plugin.h REQUIRED)
  add_library(ecce_users_auth MODULE src/mqttauth/ecce_users_auth.c)
  set_target_properties(ecce_users_auth PROPERTIES PREFIX "")
  target_include_directories(ecce_users_auth PRIVATE ${MOSQUITTO_PLUGIN_INCLUDE_DIR})
  target_link_libraries(ecce_users_auth PRIVATE PkgConfig::APRUTIL)
  install(TARGETS ecce_users_auth LIBRARY DESTINATION server COMPONENT server)
endif()
# The per-user access rules of a mosquitto serving clients over TCP: the
# shared broker's and a central server's.
install(FILES ${CMAKE_SOURCE_DIR}/packaging/gateway/ecce-mosquitto.acl
        DESTINATION server RENAME mosquitto.acl
        COMPONENT server)
set(_bs_wrapper ${CMAKE_BINARY_DIR}/wrappers/ecce-broker-setup)
file(WRITE ${_bs_wrapper}
"#!/bin/bash
${ECCE_HOME_SH}
exec \"$ECCE_HOME/bin/ecce-broker-setup\" \"$@\"
")
install(PROGRAMS ${_bs_wrapper} DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT client)

# Also put the gateway control scripts on PATH directly (like the ecce-<app>
# wrappers) so `ecce-gateway-status` etc. work without needing $ECCE_HOME.
foreach(_gw start stop status reap)
  set(_gw_wrapper ${CMAKE_BINARY_DIR}/wrappers/ecce-gateway-${_gw})
  file(WRITE ${_gw_wrapper}
"#!/bin/bash
${ECCE_HOME_SH}
export ECCE_REALUSERHOME=\${ECCE_REALUSERHOME:-$HOME}
exec \"$ECCE_HOME/bin/ecce-gateway-${_gw}\" \"$@\"
")
  install(PROGRAMS ${_gw_wrapper} DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT client)
endforeach()

# ------------------------------------------------------------------------
# ECCE data server (EDSI/WebDAV) - the other half of old ECCE's server
# side, independent of the JMS gateway above. Runs as a per-user,
# non-root Debian apache2 instance under $ECCE_REALUSERHOME/.ECCE/
# dataserver -- see packaging/dataserver/httpd.conf.ecce and
# ecce-dataserver-start for the full rationale. Requires the apache2 and
# apache2-utils packages at runtime (see CPACK_DEBIAN_PACKAGE_DEPENDS
# below); nothing to vendor/extract here since both are ordinary Debian
# packages.
# ------------------------------------------------------------------------
# The data-server service tools, and the TUI that administers them, ship with
# ecce-server. The TUI runs as the account that owns the Apache instance.
install(PROGRAMS
          ${CMAKE_SOURCE_DIR}/packaging/dataserver/ecce-dataserver-start
          ${CMAKE_SOURCE_DIR}/packaging/dataserver/ecce-dataserver-notice
          ${CMAKE_SOURCE_DIR}/packaging/dataserver/ecce-dataserver-stop
          ${CMAKE_SOURCE_DIR}/packaging/dataserver/ecce-dataserver-status
          ${CMAKE_SOURCE_DIR}/packaging/dataserver/ecce-dataserver-adduser
          ${CMAKE_SOURCE_DIR}/packaging/dataserver/ecce-dataserver-deluser
          ${CMAKE_SOURCE_DIR}/packaging/dataserver/ecce-dataserver-cert-generate
          ${CMAKE_SOURCE_DIR}/packaging/dataserver/ecce-site-publish
        DESTINATION bin
        COMPONENT server)
install(PROGRAMS ${CMAKE_SOURCE_DIR}/packaging/dataserver/ecce-server-tui
        DESTINATION bin
        COMPONENT server)
install(PROGRAMS ${CMAKE_SOURCE_DIR}/packaging/dataserver/ecce-server-web
        DESTINATION bin
        COMPONENT server)
install(DIRECTORY ${CMAKE_SOURCE_DIR}/packaging/dataserver/tui/ecce_server_tui
        DESTINATION lib
        COMPONENT server)
install(PROGRAMS
          ${CMAKE_SOURCE_DIR}/packaging/dataserver/ecce-change-password
          ${CMAKE_SOURCE_DIR}/packaging/dataserver/ecce-user-groups
        DESTINATION server/cgi-bin
        COMPONENT server)
install(FILES ${CMAKE_SOURCE_DIR}/packaging/dataserver/httpd.conf.ecce
        DESTINATION server/httpd-conf
        COMPONENT server)
# ecce-remote-setup and ecce-diagnose, by contrast, run on and describe
# the CLIENT installation (ecce-remote-setup writes this client's own
# siteconfig/RemoteServer/; ecce-diagnose collects this install's own
# state) -- they belong with ecce-client even though they live under
# packaging/dataserver/ and packaging/ for historical reasons.
install(PROGRAMS
          ${CMAKE_SOURCE_DIR}/packaging/dataserver/ecce-remote-setup
          ${CMAKE_SOURCE_DIR}/packaging/ecce-diagnose
          ${CMAKE_SOURCE_DIR}/packaging/ecce_report.py
        DESTINATION bin
        COMPONENT client)

# ecce-site-publish is a server program too; ecce-site-admin ships with the
# client (a server has both) and must be on the PATH an ssh command gets.
set(_pub_wrapper ${CMAKE_BINARY_DIR}/wrappers/ecce-site-publish)
file(WRITE ${_pub_wrapper}
"#!/bin/bash
${ECCE_HOME_SH}
export ECCE_REALUSERHOME=\${ECCE_REALUSERHOME:-$HOME}
exec \"$ECCE_HOME/bin/ecce-site-publish\" \"$@\"
")
install(PROGRAMS ${_pub_wrapper} DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT server)
set(_sadm_wrapper ${CMAKE_BINARY_DIR}/wrappers/ecce-site-admin)
file(WRITE ${_sadm_wrapper}
"#!/bin/bash
${ECCE_HOME_SH}
export ECCE_REALUSERHOME=\${ECCE_REALUSERHOME:-$HOME}
exec \"$ECCE_HOME/bin/ecce-site-admin\" \"$@\"
")
install(PROGRAMS ${_sadm_wrapper} DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT client)
# ecce-launch is run from a terminal, so its wrapper takes the session's data
# mode (a path argument is turned into a URL in that folder) but starts nothing.
set(_launch_wrapper ${CMAKE_BINARY_DIR}/wrappers/ecce-launch)
file(WRITE ${_launch_wrapper}
"#!/bin/bash
${ECCE_HOME_SH}
export ECCE_REALUSER=\${ECCE_REALUSER:-$(id -un)}
export ECCE_REALUSERHOME=\${ECCE_REALUSERHOME:-$HOME}
export HOST=\${HOST:-$(hostname)}
if [ -z \"\${ECCE_LOCAL_DATA+x}\" ] && [ -z \"$ECCE_REMOTE_SERVER\" ] && [ -x \"$ECCE_HOME/bin/ecce-localdata\" ]; then
  ECCE_LOCAL_DATA=$(\"$ECCE_HOME/bin/ecce-localdata\" 2>/dev/null) || ECCE_LOCAL_DATA=
  export ECCE_LOCAL_DATA
fi
exec \"$ECCE_HOME/bin/ecce-launch\" \"$@\"
")
install(PROGRAMS ${_launch_wrapper} DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT client)
foreach(_ds start stop status adduser deluser cert-generate)
  set(_ds_wrapper ${CMAKE_BINARY_DIR}/wrappers/ecce-dataserver-${_ds})
  file(WRITE ${_ds_wrapper}
"#!/bin/bash
${ECCE_HOME_SH}
export ECCE_REALUSERHOME=\${ECCE_REALUSERHOME:-$HOME}
export ECCE_REALUSER=\${ECCE_REALUSER:-\$(id -un)}
exec \"$ECCE_HOME/bin/ecce-dataserver-${_ds}\" \"$@\"
")
  install(PROGRAMS ${_ds_wrapper} DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT server)
endforeach()

set(_server_tui_wrapper ${CMAKE_BINARY_DIR}/wrappers/ecce-server-tui)
file(WRITE ${_server_tui_wrapper}
"#!/bin/bash
${ECCE_HOME_SH}
export ECCE_REALUSERHOME=\${ECCE_REALUSERHOME:-$HOME}
exec \"$ECCE_HOME/bin/ecce-server-tui\" \"$@\"
")
install(PROGRAMS ${_server_tui_wrapper} DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT server)

set(_server_web_wrapper ${CMAKE_BINARY_DIR}/wrappers/ecce-server-web)
file(WRITE ${_server_web_wrapper}
"#!/bin/bash
${ECCE_HOME_SH}
export ECCE_REALUSERHOME=\${ECCE_REALUSERHOME:-$HOME}
exec \"$ECCE_HOME/bin/ecce-server-web\" \"$@\"
")
install(PROGRAMS ${_server_web_wrapper} DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT server)

# The same wrapper for the central-server setup helper, so an
# administrator can type "ecce-remote-setup <host>" without knowing
# where the installation lives.
# Same for the diagnostic collector, which is only ever run by
# somebody who has already hit a problem and should not also have to
# find out where ECCE was installed.
set(_diag_wrapper ${CMAKE_BINARY_DIR}/wrappers/ecce-diagnose)
file(WRITE ${_diag_wrapper}
"#!/bin/bash
${ECCE_HOME_SH}
exec \"$ECCE_HOME/bin/ecce-diagnose\" \"$@\"
")
install(PROGRAMS ${_diag_wrapper} DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT client)

set(_remote_wrapper ${CMAKE_BINARY_DIR}/wrappers/ecce-remote-setup)
file(WRITE ${_remote_wrapper}
"#!/bin/bash
${ECCE_HOME_SH}
exec \"$ECCE_HOME/bin/ecce-remote-setup\" \"$@\"
")
install(PROGRAMS ${_remote_wrapper} DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT client)

# SSH remote submissions invoke this fixed server-side entry point.  Keep
# the implementation under ECCE_HOME/bin with the other ECCE programs, while
# making a stable absolute command available to non-interactive SSH shells.
set(_jobcontrol_wrapper ${CMAKE_BINARY_DIR}/wrappers/eccejobcontrol)
file(WRITE ${_jobcontrol_wrapper}
"#!/bin/bash
${ECCE_HOME_SH}
export PATH=\"\$ECCE_HOME/scripts:\$ECCE_HOME/scripts/parsers:\$PATH\"
exec \"$ECCE_HOME/bin/eccejobcontrol\" \"$@\"
")
install(PROGRAMS ${_jobcontrol_wrapper}
        DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT client)

# ------------------------------------------------------------------------
# Install rules. Everything installs under /opt/ecce (see
# CPACK_PACKAGING_INSTALL_PREFIX below) - the compiled apps still expect
# an ECCE_HOME pointing at a directory with bin/ and data/ as siblings
# (see src/util/genutil/Ecce.C, SFile.C's $ECCE_HOME expansion), which a
# split FHS layout (bin in /usr/bin, data in /usr/share/...) doesn't give
# them without a lot of path-handling surgery this session hasn't done.
# ------------------------------------------------------------------------
set(ECCE_GUI_APPS
  calced gateway launcher machbrowser machregister
  mddynamics mdenergy mdoptimize mdprepare gmxprepare msgdialog metadyn organizer
  passdialog hostkeydialog pertable solvate builder vizthumbnail)
set(ECCE_CLI_APPS
  load_tgbs ecmd ecce-localdata ecce-launch ecce-rerun ecce-terminate ecce-annotate ecce-move ecce-rename ecce-copy ecce-mkdir ecce-workflow ecce-series ecce-batch-smiles ecce-site-screen ecce-reconnect ecce-reparse ecce-fetch ecce-remote ecce-machine-put ecce-machine-run ecce-exclude-nodes ecce-site-admin mocomp ecce-thermo ecce-force-compare ecce-density-field ecce-pdbqt ecce-docksplit ecce-contacts ecce-dock-compare ecce-surface ecce-periodic
  autosym autosym_cpp getfrag getfrag_cpp genmol genmol_cpp genmollat genmollat_cpp
  cleansym cleansym_cpp symops symops_cpp mdanalysis ecce-numerics)
if(LIBSSH_FOUND)
  list(APPEND ECCE_CLI_APPS eccesshmaster)
endif()
if(NOT WIN32)
  list(APPEND ECCE_CLI_APPS ecce-flock)
endif()

if(WIN32)
  # GUI subsystem: no console window opens behind the apps. The command-line
  # programs (ECCE_CLI_APPS, the parsers) keep theirs.
  # The icon Explorer, the Start menu shortcut and the MSI show.
  enable_language(RC)
  set_property(SOURCE ${CMAKE_SOURCE_DIR}/packaging/windows/ecce.rc APPEND PROPERTY
               COMPILE_OPTIONS "-I${CMAKE_SOURCE_DIR}/packaging/windows")
  foreach(_dir ${wxWidgets_INCLUDE_DIRS})
    set_property(SOURCE ${CMAKE_SOURCE_DIR}/packaging/windows/ecce.rc APPEND
                 PROPERTY COMPILE_OPTIONS "-I${_dir}")
  endforeach()
  foreach(_app ${ECCE_GUI_APPS})
    if(TARGET ${_app})
      set_target_properties(${_app} PROPERTIES WIN32_EXECUTABLE ON)
      target_sources(${_app} PRIVATE ${CMAKE_SOURCE_DIR}/packaging/windows/ecce.rc)
    endif()
  endforeach()
endif()

install(TARGETS ${ECCE_GUI_APPS} ${ECCE_CLI_APPS} RUNTIME DESTINATION bin
        COMPONENT client)
install(TARGETS eccejobcontrol eccejobmaster eccejobstore
        RUNTIME DESTINATION bin COMPONENT client)
# data/ splits cleanly along its own top-level directories: data/client
# is exactly what the GUI apps/scripts above read locally via
# ecceDataPath() (edml manifests, templates, pixmaps, the local
# StructureLibrary browsed by New Structure -- see StructLib.C), so it
# is client content; data/admin is exclusively read by
# ecce-dataserver-start (basis-set seed, the data-server seed tar, the
# vendored help tarball/CGI source) to build the server's own document
# root, and nothing else ever opens it, so it is server content.
#
# The examples' stored/ folders, 9,500 small files, go in as one archive per
# set (#569): a virus scanner makes every file of an installation cost time.
if(EXISTS ${CMAKE_SOURCE_DIR}/data/client)
  set(_stored_exclude)
  if(PYTHON3_EXECUTABLE)
    set(_stored_exclude REGEX "/data/client/examples/.*/stored$" EXCLUDE)
    add_custom_target(example_archives ALL
                      COMMAND ${PYTHON3_EXECUTABLE}
                              ${CMAKE_SOURCE_DIR}/tools/examples/pack_stored.py
                              ${CMAKE_SOURCE_DIR}/data/client/examples
                              ${CMAKE_BINARY_DIR}/example-archives
                      COMMENT "Example sets: stored calculations in one archive per set"
                      VERBATIM)
    install(DIRECTORY ${CMAKE_BINARY_DIR}/example-archives/
            DESTINATION data/client/examples COMPONENT client)
  endif()
  install(DIRECTORY ${CMAKE_SOURCE_DIR}/data/client DESTINATION data
          COMPONENT client ${ECCE_PACK_EXCLUDE_client} ${_stored_exclude})
endif()
# The commit an install was built from, beside Version: tests/apps refuses an
# install of another commit instead of reporting its faults as this tree's
# (#1317).  Rewritten at every build, since a commit needs no reconfigure.
add_custom_target(ecce_build_id ALL
                  COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR}
                          -DOUT=${CMAKE_BINARY_DIR}/BuildId
                          -P ${CMAKE_SOURCE_DIR}/packaging/write-build-id.cmake
                  BYPRODUCTS ${CMAKE_BINARY_DIR}/BuildId
                  VERBATIM)
install(FILES ${CMAKE_BINARY_DIR}/BuildId DESTINATION data/client/config
        COMPONENT client)
if(EXISTS ${CMAKE_SOURCE_DIR}/data/admin)
  # The basis-set library is the exception: local mode (#216) reads it
  # from the install tree, so it ships with the client, at the same path
  # ecce-dataserver-start reads (ecce-server depends on ecce-client).
  install(DIRECTORY ${CMAKE_SOURCE_DIR}/data/admin DESTINATION data
          COMPONENT server
          PATTERN "basissets" EXCLUDE)
  install(DIRECTORY ${CMAKE_SOURCE_DIR}/data/admin/basissets
          DESTINATION data/admin COMPONENT client)
endif()

# scripts/parsers: per-code basis-set translation and I/O-format scripts
# (e.g. NWChem.edml's <BasisTranslationScript>std2NWChem</BasisTranslationScript>,
# looked up via JCode::getScript() -> TGBSConfig.C, which shells out to
# whichever one the active code needs). Genuinely modern, working Perl
# already (use strict, Getopt::Std, confirmed syntax-clean on this
# system's Perl 5.40) -- this was a pure packaging gap, not a porting
# job, unlike scripts/gbs* (real Python 2, still unported -- separate,
# not currently reachable via any wired-up UI path, left alone for now).
# Distinct from the scripts/ecce/ebuilder/eviewer-class launcher scripts
# deliberately not ported (see the wrapper comment below) -- this is
# actual calculation-setup logic, not a launcher.
if(EXISTS ${CMAKE_SOURCE_DIR}/scripts/parsers)
  install(DIRECTORY ${CMAKE_SOURCE_DIR}/scripts/parsers
          DESTINATION scripts
          USE_SOURCE_PERMISSIONS
          COMPONENT client ${ECCE_PACK_EXCLUDE_parsers})
endif()

# scripts/processmachine: Machine Registration's save handler
# (WxMachineRegister shells out to $ECCE_HOME/scripts/processmachine,
# CGI-POST-style via stdin/CONTENT_LENGTH). A Python 3 script; it writes
# to $ECCE_HOME/siteconfig or $ECCE_REALUSERHOME/.ECCE by the "siteconfig"
# form field.
if(EXISTS ${CMAKE_SOURCE_DIR}/scripts/processmachine)
  install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/processmachine
          DESTINATION scripts
          COMPONENT client)
endif()

# Code packs (#475): the CLI and the Python lookup it shares with gensub; shipped
# only with the option, so a flag-OFF package is unchanged.
if(ECCE_CODE_PACKS)
  install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce-pack
          DESTINATION bin
          COMPONENT client)
  # On PATH like every other installed command (packaging_command_wrappers).
  set(_pack_wrapper ${CMAKE_BINARY_DIR}/wrappers/ecce-pack)
  file(WRITE ${_pack_wrapper}
"#!/bin/bash
${ECCE_HOME_SH}
exec \"$ECCE_HOME/bin/ecce-pack\" \"$@\"
")
  install(PROGRAMS ${_pack_wrapper} DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT client)
  install(FILES ${CMAKE_SOURCE_DIR}/scripts/ecce_codefiles.py
          DESTINATION scripts
          COMPONENT client)
  # Every pack's zip (+ .sha256) in build/packs, a build artifact and never in
  # the package; in build/packs/downloads those of the packs that do not come
  # with ECCE and their packs-index.json, the release assets ecce-pack fetches;
  # the packs that come with ECCE (packs/preinstalled.txt), which
  # the lookup takes from data/client/packs of the install; and the read-side .edml stand-ins that let an old calculation
  # open read-only while its pack is absent (JCode looks there).
  if(PYTHON3_EXECUTABLE)
    set(_packcmds)
    set(_without)
    if(ECCE_PACK_WITHOUT)
      set(_without --without ${ECCE_PACK_WITHOUT})
    endif()
    foreach(_spec ${ECCE_PACK_SPECS})
      list(APPEND _packcmds
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/packs/build_pack.py
                   ${_spec} ${CMAKE_BINARY_DIR}/packs
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/packs/build_pack.py
                   ${_spec} --stub ${CMAKE_BINARY_DIR}/packs/missing-packs)
    endforeach()
    list(APPEND _packcmds
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/packs/build_pack.py
                 ${CMAKE_BINARY_DIR}/packs --index
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/packs/build_pack.py
                 ${CMAKE_BINARY_DIR}/packs/downloads --downloads ${CMAKE_BINARY_DIR}/packs
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/packs/build_pack.py
                 ${CMAKE_BINARY_DIR}/packs/preinstalled --preinstalled ${_without}
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/packs/build_pack.py
                 ${CMAKE_BINARY_DIR}/packs/descriptors --descriptors ${ECCE_PACK_SPECS})
    add_custom_target(code_packs ALL ${_packcmds}
                      COMMENT "Code packs (#475): zips and read-side stand-ins in packs/"
                      VERBATIM)
    install(DIRECTORY ${CMAKE_BINARY_DIR}/packs/preinstalled/
            DESTINATION data/client/packs
            COMPONENT client
            USE_SOURCE_PERMISSIONS)
    install(DIRECTORY ${CMAKE_BINARY_DIR}/packs/missing-packs/
            DESTINATION data/client/config/missing-packs
            COMPONENT client)
    install(FILES ${CMAKE_BINARY_DIR}/packs/descriptors/ResourceDescriptor.xml
                  ${CMAKE_BINARY_DIR}/packs/descriptors/ResourceDescriptorRxn.xml
            DESTINATION data/client/config
            COMPONENT client)
  endif()
endif()

# ecce-check-props (#719): lists stored properties whose value count differs
# from their rows x columns.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce-check-props
        DESTINATION bin
        COMPONENT client)
if(PYTHON3_EXECUTABLE)
  add_test(NAME tools_check_props
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/check_props_test.py)
endif()
# Seeds (#953): the id check and the seed tables (tools/seed.py).
if(PYTHON3_EXECUTABLE)
  add_test(NAME tools_seed_ids
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/seed_ids_test.py)
endif()

# #1336: the macOS CI steps' setup commands say which of them failed.
if(PYTHON3_EXECUTABLE AND NOT WIN32)
  add_test(NAME tools_macos_dmg
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/macos/dmg_test.py)
endif()

# #1321: a Build run without one of its packages fails and names it.
if(PYTHON3_EXECUTABLE)
  add_test(NAME tools_expected_artifacts
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/expected_artifacts_test.py)
endif()

# #1393: preparse.py must refuse an example set whose stored copy is a run.
if(PYTHON3_EXECUTABLE)
  add_test(NAME tools_preparse_run_arm
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/preparse_run_arm_test.py)
endif()
# #1323: preparse.py stores only calculations made by this tree's build.
if(PYTHON3_EXECUTABLE)
  add_test(NAME tools_preparse_version
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/preparse_version_test.py)
endif()

# #1409: the shipped decks name their ligand, and the residue-blind rules the
# Poses panel used to fall back on do not agree with them.
if(PYTHON3_EXECUTABLE)
  add_test(NAME tools_poses_ligand_deck
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/poses_ligand_deck_test.py)
  set_tests_properties(tools_poses_ligand_deck PROPERTIES SKIP_RETURN_CODE 77)
endif()

# #1301: the offload ctest modes must fail a -R that matches no test.
if(PYTHON3_EXECUTABLE)
  add_test(NAME tools_offload_ctest_empty
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/offload_ctest_empty_test.py)
endif()

# #1309: a test that ran none of its checks fails, skipped parts are told.
if(PYTHON3_EXECUTABLE)
  add_test(NAME tools_check_guard COMMAND ${PYTHON3_EXECUTABLE}
           ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/check_guard_test.py)
  add_test(NAME tools_check_count_guard COMMAND ${PYTHON3_EXECUTABLE}
           ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/check_count_guard_test.py)
  set_tests_properties(tools_check_count_guard PROPERTIES TIMEOUT 120
                       SKIP_RETURN_CODE 77)
  add_test(NAME tools_tests_check_something COMMAND ${PYTHON3_EXECUTABLE}
           ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/tests_check_something_test.py)
  add_test(NAME tools_summary COMMAND ${PYTHON3_EXECUTABLE}
           ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/summary_test.py)
endif()

# #1302: a stopped or disconnected offload wrapper kills its remote job.
if(PYTHON3_EXECUTABLE)
  add_test(NAME tools_offload_orphans
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/offload_orphans_test.py)
  set_tests_properties(tools_offload_orphans PROPERTIES SKIP_RETURN_CODE 77)
endif()

# gbsDAVConverter against its captured Perl run (#868).  The script is only
# in the source tree, and the test's default path is relative to the build
# directory ctest runs it from, so it has to be named here.
if(PYTHON3_EXECUTABLE)
  add_test(NAME tools_gbsdav_converter
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/gbsdav_converter_test.py
                   --script ${CMAKE_CURRENT_SOURCE_DIR}/scripts/gbsDAVConverter)
endif()

# The contact rules as a module for ecce-ensemble and ecce-si-export (#693,
# #708); the command ecce-contacts is a C++ program.
install(FILES ${CMAKE_SOURCE_DIR}/scripts/ecce_contacts.py
        DESTINATION bin
        COMPONENT client)

# ecce-displacement (#701): per-element displacement and aligned (Kabsch) RMSD
# between stored calculations.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce_displacement.py
        DESTINATION bin RENAME ecce-displacement
        COMPONENT client)

# ecce-ensemble (#836): ensemble picks, lowest-G minimum, benchmark tables.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce_ensemble.py
        DESTINATION bin RENAME ecce-ensemble
        COMPONENT client)

# ecce-rate (#872): TST rate constants with Wigner/Eckart tunnelling; ecce_rates.py
# is its formula library (a module in scripts/, not a command).
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce_rate.py
        DESTINATION bin RENAME ecce-rate
        COMPONENT client)
install(FILES ${CMAKE_SOURCE_DIR}/scripts/ecce_rates.py
        DESTINATION scripts
        COMPONENT client)

# ecce-qsar (#961): descriptor table, PCA and PLS; ecce_qsar_chem.py and
# ecce_qsar_crippen.py are its libraries (modules in scripts/, not commands).
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce_qsar.py
        DESTINATION bin RENAME ecce-qsar
        COMPONENT client)
install(FILES ${CMAKE_SOURCE_DIR}/scripts/ecce_qsar_chem.py
              ${CMAKE_SOURCE_DIR}/scripts/ecce_qsar_crippen.py
              ${CMAKE_SOURCE_DIR}/scripts/ecce_qsar_chemo.py
        DESTINATION scripts
        COMPONENT client)

# ecce-fetch-structure (#959): structures from the PDB and the COD; the Builder's
# File > Add Structure > From a Database runs it too.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce_fetch_structure.py
        DESTINATION bin RENAME ecce-fetch-structure
        COMPONENT client)

# ecce-xrd (#971): calculated diffraction patterns; fibre now, powder (#587) and
# layer (#972) later.  numpy only.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce_xrd.py
        DESTINATION bin RENAME ecce-xrd
        COMPONENT client)

# ecce-morse (#858): Morse fit of a bond scan; the Relaxed Scan panel runs it.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce_morse.py
        DESTINATION bin RENAME ecce-morse
        COMPONENT client)

# ecce-isotopes (#1225): isotope pattern (mass spectrum) of a formula; the
# Builder's Isotope Pattern panel runs it.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce_isotopes.py
        DESTINATION bin RENAME ecce-isotopes
        COMPONENT client)

# ecce-gmxanalysis (#877): gmx rdf/energy/rms/rmsf/gyrate/density/hbond on a stored
# GROMACS calculation; the Builder's MD Analysis panel runs it.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce_gmxanalysis.py
        DESTINATION bin RENAME ecce-gmxanalysis
        COMPONENT client)

# ecce-umbrella (#762): windows from a pull run, WHAM; the Pull Force panel runs it.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce_umbrella.py
        DESTINATION bin RENAME ecce-umbrella
        COMPONENT client)

# ecce-bandshift (#707): matched bands and their shifts between two calculations.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce_bandshift.py
        DESTINATION bin RENAME ecce-bandshift
        COMPONENT client)

# ecce-spectrum (#707): difference and experimental curves; the panel's
# experimental import goes through it.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce_spectrum.py
        DESTINATION bin RENAME ecce-spectrum
        COMPONENT client)
# Its JCAMP-DX reader (#986), imported from the same folder.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/jcampdx.py
        DESTINATION bin
        COMPONENT client)

# ecce-displace (#618): the structure displaced along a normal mode.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce_displace.py
        DESTINATION bin RENAME ecce-displace
        COMPONENT client)

# ecce-si-export (#625): xyz + table of stored calculations for a
# Supporting Information file.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce_si_export.py
        DESTINATION bin RENAME ecce-si-export
        COMPONENT client)

# scripts/ecce-mlp (#728): gensub copies it into the run directory of an ML
# Potential job, so it only has to exist on the client.  ecce-mlp-driver
# (src/mlp) runs its optimisers and dynamics, with ECCE-ML (src/ml) inside; its
# one-file source, without ECCE-ML, goes to scripts/ for ecce-mlp-setup to
# compile on a machine without ECCE.
add_subdirectory(src/mlp)
install(TARGETS ecce-mlp-driver ecce-sites RUNTIME DESTINATION bin COMPONENT client)
install(FILES ${CMAKE_BINARY_DIR}/src/mlp/ecce-mlp-driver.cpp
        DESTINATION scripts COMPONENT client)
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce-mlp
                 ${CMAKE_SOURCE_DIR}/scripts/ecce-mlp-setup
        DESTINATION scripts
        COMPONENT client)

# scripts/ecce-confsearch: gensub copies it into the run directory of an xTB
# "Conformer search (simple)" job.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce-confsearch
        DESTINATION scripts
        COMPONENT client)

# scripts/minff_topology.py: the GROMACS Prepare editor's "Mineral (MINFF)"
# Build button runs it as $ECCE_HOME/scripts/minff_topology.py on the client.
if(EXISTS ${CMAKE_SOURCE_DIR}/scripts/minff_topology.py)
  install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/minff_topology.py
                   ${CMAKE_SOURCE_DIR}/scripts/ecce_minerals.py
          DESTINATION scripts
          COMPONENT client)
endif()

# min.ff (third_party/, see its README): minff_topology.py looks for it at
# $ECCE_HOME/data/minff/min.ff.  third_party/python/atomipy is for tests only
# and needs numpy: not installed (#1167).
if(EXISTS ${CMAKE_SOURCE_DIR}/third_party/minff)
  install(DIRECTORY ${CMAKE_SOURCE_DIR}/third_party/minff/
          DESTINATION data/minff
          COMPONENT client)
endif()

# third_party/clayff/clayff.ff: ClayFF for GROMACS, transcribed from Cygan et
# al. 2004; minff_topology.py --forcefield clayff finds it at data/clayff.
if(EXISTS ${CMAKE_SOURCE_DIR}/third_party/clayff/clayff.ff)
  install(DIRECTORY ${CMAKE_SOURCE_DIR}/third_party/clayff/
          DESTINATION data/clayff
          COMPONENT client)
endif()

# third_party/gromacs-top: GROMACS's force-field folders, unchanged (LGPL-2.1+),
# so md_forcefield.shipped_library() can read a topology without GROMACS (#1550).
install(DIRECTORY ${CMAKE_SOURCE_DIR}/third_party/gromacs-top/
        DESTINATION data/gromacs-top
        COMPONENT client)

# scripts/gensub: job-submission-script generator, invoked as a bare
# command (Launch.C:2372, `p_localconn->execout("gensub -v  -p subParams",
# ...)`, relying entirely on $PATH -- unlike processmachine/std2NWChem
# above, this one has no full-path fallback at all, so it needs
# $ECCE_HOME/scripts (not just scripts/parsers) on PATH; see the wrapper
# template below. Same diligence as the other scripts/ fixes: perl -c
# clean, no hardcoded EMSL paths, reads only already-installed,
# already-readable package content ($ECCE_HOME/siteconfig,
# $ECCE_HOME/data/client/config/Version) -- a pure packaging gap, not a
# porting job.
if(EXISTS ${CMAKE_SOURCE_DIR}/scripts/gensub)
  install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/gensub
          DESTINATION scripts
          COMPONENT client)
endif()


# scripts/eccejobmonitor: found via an audit of every "$ECCE_HOME/scripts/"
# reference in src/ after the gensub fix, prompted by hitting three of
# these packaging gaps in a row live (std2NWChem, processmachine,
# gensub) -- rather than wait to hit the next one, grepped for
# `"/scripts/` across the whole tree and checked every hit. This is the
# one other real gap: Launch.C's moveJobMonitoringFiles()/similar SCPs
# $ECCE_HOME/scripts/eccejobmonitor to the remote machine as part of job
# submission (a full-path reference, not $PATH-dependent, so no wrapper
# change needed) then runs `python3 eccejobmonitor -configFile ...` there (or,
# on a host without python3 3.6+, `perl eccejobmonitor.pl`) to
# report job progress/completion back to ECCE -- would have failed the
# same way gensub did, just one step later in the launch sequence.
# Uses only the Python 3.6 standard library so it runs on older clusters.
#
# The rest of that audit came back clean: everything else under scripts/
# (ecce, ebuilder, eviewer, epmf, eprp, ecce_checks, ecce_env,
# runtime_setup*, sysdir, gbsDAVConverter, gbsNWChemConverter,
# gbsDescriber) has zero references from any
# compiled C++ code -- they're either top-level launcher scripts this
# build's own ecce-<app> wrappers already supersede (documented rationale
# above), or manual/admin-only tooling invoked by a human, not by ECCE
# itself. scripts/codereg was wrongly written off in an earlier pass of
# this same audit as "a real Python 2/wxPython port, not a packaging
# gap" -- corrected below, it's actually the same packaging-gap shape as
# everything else here, just with one extra piece (a real apt
# dependency).
# eccejobmonitor.pl is the Perl twin, copied to a compute host that has no
# python3 3.6+ but has Perl (never run on the client). The parity test
# parsers_eccejobmonitor_parity keeps the two in step.
if(EXISTS ${CMAKE_SOURCE_DIR}/scripts/eccejobmonitor)
  install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/eccejobmonitor
                   ${CMAKE_SOURCE_DIR}/scripts/eccejobmonitor.pl
          DESTINATION scripts
          COMPONENT client)
endif()
# scripts/ecce-rundir-sweep: RunMgmt::terminate sends it to the job's machine
# to end what a cancel left running in the run directory (#855).
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce-rundir-sweep
        DESTINATION scripts
        COMPONENT client)

# scripts/ecce-askpass: ssh's SSH_ASKPASS program, which RCommand hands to the
# OpenSSH backend so that opening a shared connection asks in ECCE's dialogs.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce-askpass
        DESTINATION scripts
        COMPONENT client)

# scripts/ecce-macos-terminal: the default terminal on macOS (UserEditor),
# which runs xterm's "-e command" in Terminal.app.
if(APPLE)
  install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce-macos-terminal
          DESTINATION scripts
          COMPONENT client)
endif()

# scripts/ecce-csh2sh (Python) and its rules module ecce_cshtosh.py: converts the
# csh snippets in submit.site / CONFIG.* to the sh gensub writes.  The launcher
# runs ecce-csh2sh once per user and version, the package scripts run it
# (--check only) over the site files, and scripts/gensub imports ecce_cshtosh.py.
install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/ecce-csh2sh
        DESTINATION scripts
        COMPONENT client)
install(FILES ${CMAKE_SOURCE_DIR}/scripts/ecce_cshtosh.py
        DESTINATION scripts
        COMPONENT client)
if(EXISTS ${CMAKE_SOURCE_DIR}/scripts/CshToSh.pm)
  install(FILES ${CMAKE_SOURCE_DIR}/scripts/CshToSh.pm
          DESTINATION scripts
          COMPONENT client)
endif()
set(_c2s_wrapper ${CMAKE_BINARY_DIR}/wrappers/ecce-csh2sh)
file(WRITE ${_c2s_wrapper}
"#!/bin/bash
${ECCE_HOME_SH}
exec \"$ECCE_HOME/scripts/ecce-csh2sh\" \"$@\"
")
install(PROGRAMS ${_c2s_wrapper} DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT client)

# Read at runtime by Help > About ECCE (ewxApp::OnAbout).
install(FILES ${CMAKE_SOURCE_DIR}/LICENSE
        DESTINATION .
        COMPONENT client)
install(FILES ${CMAKE_SOURCE_DIR}/third_party/basis-set-exchange/LICENSE
        DESTINATION doc/licenses RENAME basis-set-exchange-LICENSE.TXT
        COMPONENT client)
# The FFT of ecce-md and ecce-pw.
install(FILES ${CMAKE_SOURCE_DIR}/third_party/pocketfft/LICENSE.md
        DESTINATION doc/licenses RENAME pocketfft-LICENSE.TXT
        COMPONENT client)

# The help (#219): help/src/*.md rendered to HTML at build time by
# help/render.py (Python 3 standard library only), opened by the Help
# window (WxHelpViewer) from <prefix>/doc/help.
find_program(PYTHON3_EXECUTABLE NAMES python3)
file(GLOB _help_sources CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/help/src/*.md
     ${CMAKE_SOURCE_DIR}/help/src/img/*)
add_custom_command(
  OUTPUT ${CMAKE_BINARY_DIR}/help-html/toc.txt
  COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/help/render.py
          ${CMAKE_SOURCE_DIR}/help/src ${CMAKE_BINARY_DIR}/help-html
  DEPENDS ${_help_sources} ${CMAKE_SOURCE_DIR}/help/render.py
  COMMENT "Rendering the help pages")
add_custom_target(ecce_help_pages ALL
  DEPENDS ${CMAKE_BINARY_DIR}/help-html/toc.txt)
install(DIRECTORY ${CMAKE_BINARY_DIR}/help-html/
        DESTINATION doc/help
        COMPONENT client)

# Named by `ecce --help`, so it has to be on the machine.
install(FILES ${CMAKE_SOURCE_DIR}/docs/ENVIRONMENT.md
        DESTINATION doc
        COMPONENT client)

# AGENTS.md (#759): how scripts and AI assistants work with ECCE, and the
# same as a Claude Code skill pointing at it.
install(FILES ${CMAKE_SOURCE_DIR}/docs/AGENTS.md
        DESTINATION doc
        COMPONENT client)
install(FILES ${CMAKE_SOURCE_DIR}/docs/ai/skills/ecce/SKILL.md
        DESTINATION share/ecce/ai/skills/ecce
        COMPONENT client)

# scripts/codereg: Theory/Runtype "Details" dialogs (JCode::
# getTheoryRunTypeEditorNames(), src/dsm/xml/JCode.C). Wrongly assessed in
# an earlier pass of the audit above as unported Python 2/wxPython
# Classic and left alone -- actually already Python-3-ported by an
# earlier session (commit 32d2806: all 21 scripts/*.py files, including
# these, confirmed compiling clean under python3, `import wx` not the
# Classic `from wxPython.wx import *`). The two real gaps: (1) this
# directory was never installed (same shape as every other scripts/
# fix above), and (2) JCode.C hardcoded `python` (not `python3` -- fixed
# alongside this) plus a legacy `LD_LIBRARY_PATH=../3rdparty/...` prefix
# left over from the old vendored-3rdparty multi-platform layout, neither
# of which resolves to anything in this build's flat layout (also
# removed -- the distro's own python3-wxgtk4.0 package, added as a real
# apt dependency below, resolves its own shared-library deps normally).
# NOT verified against the actual wxPython Phoenix API surface inside
# these scripts -- python3-wxgtk4.0 isn't installed in this sandbox and
# can't be without sudo, so whether the dialog *logic* itself (not just
# imports) is Classic/Phoenix-compatible is still an open question the
# 32d2806 commit message already flagged and this pass couldn't close.
# PATTERN EXCLUDE __pycache__: install(DIRECTORY) takes whatever is in the
# source tree, so any developer who has run these scripts (or merely
# python3 -m py_compile on them, as a syntax check) leaves a __pycache__
# directory behind and its .pyc files get packaged into the .deb. They are
# interpreter-version-stamped (cpython-313 etc.) and serve no purpose in
# the package; exclude them so the package contents can't depend on
# whether the build host happened to byte-compile anything first.
if(EXISTS ${CMAKE_SOURCE_DIR}/scripts/codereg)
  install(DIRECTORY ${CMAKE_SOURCE_DIR}/scripts/codereg
          DESTINATION scripts
          USE_SOURCE_PERMISSIONS
          COMPONENT client
          PATTERN "__pycache__" EXCLUDE ${ECCE_PACK_EXCLUDE_codereg})
endif()

# Thin /usr/bin wrapper scripts for the 19 GUI apps, so they land on PATH
# and get ECCE_HOME set without the user having to source anything. These
# are NEW scripts written for this build's flat single-platform bin/
# layout - not a port of the old scripts/ecce, ebuilder, eviewer etc,
# which assume a vendored 3rdparty Python interpreter, multi-platform
# ECCE_SYSDIR subdirectories, and (for the top-level "ecce" launcher) the
# messaging gateway. Those, plus the Perl/Python helper
# scripts in scripts/ (gbs*, eccejobmonitor,
# processmachine), are deliberately left out of this package for now - they're
# exactly the peripheral Perl/Python pieces Andy's own forks have already
# diverged on, so packaging this repo's copies would ship the wrong
# version. Named "ecce-<app>" (not the bare old names like "builder") to
# avoid colliding with unrelated commands already on a typical system's
# PATH.
# ECCE_REALUSER/ECCE_REALUSERHOME are required (fatal EE_RT_ASSERT if unset
# - see src/util/genutil/Ecce.C realUser()/realUserHome()) by every app, not
# just the messaging-using ones; the previous wrapper never set them, so
# every app would have aborted on first touching preferences/cache paths.
# HOST must also be exported: the broker file and the session topics are
# keyed by HOST and ECCE_SESSION_ID (ecce-session-lib.sh, Ecce::sessionKey,
# #233), and every program of the session must derive the same host.
# DISPLAY is defaulted only so that X programs start under cron or ssh; it
# is not part of the session (drop the default with #166).
set(ECCE_MESSAGING_APPS ${ECCE_GUI_APPS} eccejobmaster eccejobstore eccejobcontrol)

foreach(_app ${ECCE_GUI_APPS} ${ECCE_CLI_APPS})
  # Tools already named ecce-* keep their name (#960: ecce-ecce-launch etc.).
  if(_app MATCHES "^ecce-")
    set(_wrapper ${CMAKE_BINARY_DIR}/wrappers/${_app})
  else()
    set(_wrapper ${CMAKE_BINARY_DIR}/wrappers/ecce-${_app})
  endif()
  list(FIND ECCE_MESSAGING_APPS ${_app} _msg_idx)
  if(_msg_idx GREATER -1)
    # Started under -remote too: every app needs this session's relay, and
    # ecce-gateway-start itself skips the local broker in that mode (#167).
    # It fails only when there is no relay for this session, and every one
    # of these apps would then abort on the missing port file
    # (JMSMessage.C), so stop here with its message instead.
    # The session id (#233): inherited from `ecce` or the gateway that
    # started this app, else this app is a session of its own.
    set(_gateway_start ". \"$ECCE_HOME/bin/ecce-session-lib.sh\" || exit 1
ecce_session_ensure
if [ -z \"$ECCE_NO_MESSAGING\" ]; then
  \"$ECCE_HOME/bin/ecce-gateway-start\" || { _rc=$?; echo \"${_app}: not started -- no messaging relay for this session (see above)\" >&2; exit $_rc; }
fi
ecce_ssh_timing \"ecce-${_app}: broker start done\"")
    # Same app set as messaging: apps that need the JMS gateway also need
    # data-server (EDSI/WebDAV) access, per EDSIServerCentral::
    # checkServerSetup() -- see ecce-dataserver-start.
    # Split packaging (ECCE_SPLIT_PACKAGES): ecce-dataserver-start only
    # exists at all when the ecce-server package is installed alongside
    # this ecce-client one. A client-only install (talking to someone
    # else's central server, or none yet configured) must not try to
    # spawn it -- and must say clearly why not, rather than a bare
    # "No such file or directory" swallowed by the trailing `|| true`.
    # The user's own server choice (#240) makes this a -remote session.
    set(_usermode ". \"$ECCE_HOME/bin/ecce-session-lib.sh\" || exit 1
ecce_ssh_timing \"ecce-${_app}: starts\"
ecce_portal_env
ecce_user_server_mode")
    set(_datamode "# Data mode for the whole session (#216): ECCE_LOCAL_DATA when set (empty
# means a data server), else the LocalData preference. Exported, so every
# app of a session uses one store and a preference change waits for the
# next start.
if [ -z \"\${ECCE_LOCAL_DATA+x}\" ] && [ -z \"$ECCE_REMOTE_SERVER\" ] && [ -x \"$ECCE_HOME/bin/ecce-localdata\" ]; then
  ECCE_LOCAL_DATA=$(\"$ECCE_HOME/bin/ecce-localdata\" 2>/dev/null) || ECCE_LOCAL_DATA=
  export ECCE_LOCAL_DATA
  if [ -n \"$ECCE_LOCAL_DATA\" ]; then export ECCE_LOCAL_DATA_FROM_PREF=1; fi
fi")
    # ECCE_LOCAL_DATA selects local mode (#216): data lives in that
    # folder and no data server is wanted.
    set(_dataserver_start "if [ -z \"$ECCE_NO_DATASERVER\" ] && [ -z \"$ECCE_REMOTE_SERVER\" ] && [ -z \"$ECCE_LOCAL_DATA\" ]; then
  if [ -x \"$ECCE_HOME/bin/ecce-dataserver-start\" ]; then
    \"$ECCE_HOME/bin/ecce-dataserver-start\" || true
  else
    echo \"${_app}: no local data server installed ($ECCE_HOME/bin/ecce-dataserver-start missing -- ecce-server not installed) and ECCE_REMOTE_SERVER is not set.\" >&2
    echo \"${_app}: install ecce-server for a local data server, or point this client at a central one (ecce-remote-setup, then 'ecce -remote').\" >&2
  fi
fi
ecce_ssh_timing \"ecce-${_app}: data server start done; runs the program\"")
    # Issue #102: the app is run, not exec'd, so this wrapper shell
    # outlives it and its EXIT trap runs however the app terminated --
    # including the SIGABRT that stranded the broker
    # for ten days on beryllium. ecce-gateway-reap --if-idle does nothing
    # while any other ECCE app is still up on this display, so only the
    # last one out stops the display's session files, and the user's last session
    # stops a per-user broker (never a server's or the site's shared one).
    # The data server stays up until an explicit Quit and Stop Server.
    # bash's own "Terminated" report for a SIGTERM (Quit and Stop Server
    # ends the apps that way) is noise, so the shell's stderr is muted
    # around the app; any other signal is still reported, by name.
    set(_app_exec "trap 'ECCE_REAP_QUIET=1 \"$ECCE_HOME/bin/ecce-gateway-reap\" --if-idle >/dev/null 2>&1 || true' EXIT
exec 3>&2
{ \"$ECCE_HOME/bin/${_app}\" \"$@\" 2>&3 3>&-; } 2>/dev/null
_status=$?
_sig=
if [ $_status -gt 128 ] && [ $_status -ne 143 ]; then _sig=$(kill -l $((_status - 128)) 2>/dev/null); fi
if [ -n \"$_sig\" ]; then
  echo \"${_app}: ended by SIG$_sig\" >&2
fi
exit $_status")
  else()
    set(_usermode "")
    set(_datamode "")
    set(_gateway_start "")
    set(_dataserver_start "")
    set(_app_exec "exec \"$ECCE_HOME/bin/${_app}\" \"$@\"")
  endif()
  file(WRITE ${_wrapper}
"#!/bin/bash
${ECCE_HOME_SH}
export ECCE_REALUSER=\${ECCE_REALUSER:-$(id -un)}
export ECCE_REALUSERHOME=\${ECCE_REALUSERHOME:-$HOME}
export HOST=\${HOST:-$(hostname)}
export DISPLAY=\${DISPLAY:-:0}
# Where NWChem's force-field data lives is a per-distribution decision,
# so it is resolved when the app starts rather than written into the
# package at configure time -- siteconfig/DataServers refers to it as
# $ECCE_NWCHEM_DATA and SFile expands any $VAR. Unset (no NWChem, or an
# unrecognised layout) leaves DataServers' paths visibly broken rather
# than pointing somewhere wrong, and `ecce-nwchem-datadir --verbose`
# says where it looked.
export ECCE_NWCHEM_DATA=\${ECCE_NWCHEM_DATA:-$(\"$ECCE_HOME/bin/ecce-nwchem-datadir\" 2>/dev/null)}
# wxWidgets 3.2's GTK3 backend was ported/tested against X11 window-
# sizing semantics (synchronous configure, geometry hints honored on
# first show); under a native GNOME Wayland session, GTK3's Wayland
# backend negotiates initial window size with the compositor
# asynchronously instead, and several of this app's frames (confirmed
# live: the Gateway launcher toolbar, the Authentication dialog) come
# up with a collapsed/garbled size as a result -- forcing XWayland
# (the same rootless X11 compat layer already used for DISPLAY=:0
# above) sidesteps it, same fix commonly used for other legacy GTK
# apps under Wayland. Only takes effect on an actual Wayland session;
# harmless no-op under a plain X11 session, and left overridable.
# GTK3 hides scroll bars until the pointer reaches a pane's edge; long
# panes (Verify, output, tables) should show that they scroll.
export GTK_OVERLAY_SCROLLING=\${GTK_OVERLAY_SCROLLING:-0}
if [ \"\$XDG_SESSION_TYPE\" = \"wayland\" ]; then
  export GDK_BACKEND=\${GDK_BACKEND:-x11}
  # Under XWayland, IBus holds typed text unshown until Enter in GTK3
  # entries; GTK's own input method draws it.  A user's choice stands.
  export GTK_IM_MODULE=\${GTK_IM_MODULE:-gtk-im-context-simple}
  # XMODIFIERS=@im=ibus still kept typed text undrawn with it (GNOME on
  # Wayland, Debian 13); the simple method needs no X input method.
  if [ \"\$GTK_IM_MODULE\" = gtk-im-context-simple ]; then
    unset XMODIFIERS
  fi
fi
export PATH=\"$ECCE_HOME/scripts:$ECCE_HOME/scripts/parsers:$PATH\"
# THE CENTRAL-SERVER MODEL.  ECCE was originally deployed with one
# server for a whole group -- a shared data server and broker that many
# clients and many users connect to -- and the old csh launcher selected
# it with \"-remote\", which set ECCE_REMOTE_SERVER and made the client
# read siteconfig/RemoteServer/{DataServers,site_runtime} instead of the
# local ones. The C++ side still honours that variable in full
# (Ecce::ecceAutoAccounts, ecceStoreTrajectories, EDSIServerCentral); it
# was only these wrappers that did not know about it, and they would
# start a per-user broker and Apache underneath a client that wanted
# neither: under -remote only the session relay starts, pointed at the
# central broker (#167). Recognised here so \"ecce -remote\" means what
# it always did.
for _arg in \"$@\"; do
  if [ \"$_arg\" = \"-remote\" ]; then export ECCE_REMOTE_SERVER=1; fi
done
${_usermode}
${_datamode}
${_gateway_start}
${_dataserver_start}
${_app_exec}
")
  install(PROGRAMS ${_wrapper} DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT client)
endforeach()

# Plain "ecce" is what people actually expect to type -- gateway is the
# top-level launcher every other app is meant to be reached through (see
# CLAUDE.md's "the two background services" section), but until now only
# "ecce-gateway" existed, named that way to dodge the PATH-collision risk
# every ecce-<app> wrapper above already guards against. This just execs
# that same wrapper, so it inherits its env setup rather than duplicating
# it.
set(_ecce_wrapper ${CMAKE_BINARY_DIR}/wrappers/ecce)
configure_file(${CMAKE_SOURCE_DIR}/packaging/ecce.in ${_ecce_wrapper} @ONLY)
install(PROGRAMS ${_ecce_wrapper} DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT client)

# Desktop entry and icon (#211): a menu and search entry for ECCE.  They go
# beside the wrapper's bin directory, so a ~/.local install gets
# ~/.local/share/applications rather than a system path it cannot write.
get_filename_component(_ecce_share ${ECCE_WRAPPER_DESTINATION} DIRECTORY)
set(_ecce_share ${_ecce_share}/share)
configure_file(${CMAKE_SOURCE_DIR}/packaging/desktop/ecce.desktop.in
               ${CMAKE_BINARY_DIR}/wrappers/ecce.desktop @ONLY)
install(FILES ${CMAKE_BINARY_DIR}/wrappers/ecce.desktop
        DESTINATION ${_ecce_share}/applications COMPONENT client)
# .mvm is ECCE's own structure format; the other types (xyz, pdb, cif) belong
# to other programs too and are only offered in "Open with" (#1069).
install(FILES ${CMAKE_SOURCE_DIR}/packaging/desktop/ecce-mvm.xml
        DESTINATION ${_ecce_share}/mime/packages COMPONENT client)
# packaging/desktop/make-icon.py generates the icon files.
foreach(_size 48 64 128 256)
  install(FILES ${CMAKE_SOURCE_DIR}/packaging/desktop/ecce-${_size}.png
          DESTINATION ${_ecce_share}/icons/hicolor/${_size}x${_size}/apps
          RENAME ecce.png COMPONENT client)
endforeach()
install(FILES ${CMAKE_SOURCE_DIR}/packaging/desktop/ecce.svg
        DESTINATION ${_ecce_share}/icons/hicolor/scalable/apps
        COMPONENT client)

# "Viewer" isn't a separate build target -- the legacy scripts/viewer
# csh wrapper (not packaged, along with the rest of scripts/ -- see the
# ECCE_GUI_APPS wrapper comment above) just re-execs builder with two
# extra env vars that put it into a read-only/view-only mode. Gateway's
# "Viewer" toolbar button invokes this by name via ResourceDescriptor.xml's
# <InvokeArg>, which now points at ecce-viewer (not the legacy bare
# "viewer" -- avoids exactly the PATH-collision risk the ecce-<app>
# naming convention above already guards against; see ResourceDescriptor*
# .xml's InvokeArg edits alongside this).
set(_viewer_wrapper ${CMAKE_BINARY_DIR}/wrappers/ecce-viewer)
file(WRITE ${_viewer_wrapper}
"#!/bin/bash
${ECCE_HOME_SH}
export ECCE_REALUSER=\${ECCE_REALUSER:-$(id -un)}
export ECCE_REALUSERHOME=\${ECCE_REALUSERHOME:-$HOME}
export HOST=\${HOST:-$(hostname)}
export DISPLAY=\${DISPLAY:-:0}
# See the ecce-<app> wrappers above: resolved at runtime because the
# location is a per-distribution decision.
export ECCE_NWCHEM_DATA=\${ECCE_NWCHEM_DATA:-$(\"$ECCE_HOME/bin/ecce-nwchem-datadir\" 2>/dev/null)}
export PATH=\"$ECCE_HOME/scripts:$ECCE_HOME/scripts/parsers:$PATH\"
export ECCE_INVOKE_VIEWER=1
export ECCE_INVOKE_FROMECCE=1
# Data mode for the whole session (#216): ECCE_LOCAL_DATA when set (empty
# means a data server), else the LocalData preference. Exported, so every
# app of a session uses one store and a preference change waits for the
# next start.
if [ -z \"\${ECCE_LOCAL_DATA+x}\" ] && [ -z \"$ECCE_REMOTE_SERVER\" ] && [ -x \"$ECCE_HOME/bin/ecce-localdata\" ]; then
  ECCE_LOCAL_DATA=$(\"$ECCE_HOME/bin/ecce-localdata\" 2>/dev/null) || ECCE_LOCAL_DATA=
  export ECCE_LOCAL_DATA
  if [ -n \"$ECCE_LOCAL_DATA\" ]; then export ECCE_LOCAL_DATA_FROM_PREF=1; fi
fi
. \"$ECCE_HOME/bin/ecce-session-lib.sh\" || exit 1
ecce_portal_env
ecce_session_ensure
if [ -z \"$ECCE_STARTED_BY_GATEWAY\" ]; then
  if [ -z \"$ECCE_NO_MESSAGING\" ]; then
    \"$ECCE_HOME/bin/ecce-gateway-start\" || { _rc=$?; echo \"ecce-viewer: not started -- no messaging relay for this session (see above)\" >&2; exit $_rc; }
  fi
  if [ -z \"$ECCE_NO_DATASERVER\" ] && [ -z \"$ECCE_REMOTE_SERVER\" ] && [ -z \"$ECCE_LOCAL_DATA\" ]; then
    if [ -x \"$ECCE_HOME/bin/ecce-dataserver-start\" ]; then
      \"$ECCE_HOME/bin/ecce-dataserver-start\" || true
    else
      echo \"ecce-viewer: no local data server installed (ecce-server not installed) and ECCE_REMOTE_SERVER is not set.\" >&2
    fi
  fi
fi
trap 'ECCE_REAP_QUIET=1 \"$ECCE_HOME/bin/ecce-gateway-reap\" --if-idle >/dev/null 2>&1 || true' EXIT
exec 3>&2
{ \"$ECCE_HOME/bin/builder\" \"$@\" 2>&3 3>&-; } 2>/dev/null
_status=$?
_sig=
if [ $_status -gt 128 ] && [ $_status -ne 143 ]; then _sig=$(kill -l $((_status - 128)) 2>/dev/null); fi
if [ -n \"$_sig\" ]; then
  echo \"ecce-viewer: ended by SIG$_sig\" >&2
fi
exit $_status
")
install(PROGRAMS ${_viewer_wrapper} DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT client)

# ------------------------------------------------------------------------
# CPack: build a .deb instead of the old install_ecce self-extracting
# installer. Run `cpack` (or `cpack -G DEB`) after building to produce it.
# Runtime library deps are auto-detected from the actual linked .so's via
# dpkg-shlibdeps (CPACK_DEBIAN_PACKAGE_SHLIBDEPS) rather than hand-listed,
# so this stays correct as the wx/Xerces/Mesa package versions change.
# ------------------------------------------------------------------------
string(REGEX REPLACE "^v" "" _ecce_deb_version "${ECCE_VERSION_RAW}")
string(REPLACE "-" "~" _ecce_deb_version "${_ecce_deb_version}")
if(_ecce_deb_version STREQUAL "")
  set(_ecce_deb_version "0.0.0")
endif()

set(CPACK_PACKAGE_NAME "ecce")
set(CPACK_PACKAGE_VERSION "${_ecce_deb_version}")
set(CPACK_PACKAGE_VENDOR "FriendsofECCE")
set(CPACK_PACKAGE_CONTACT "Andy <caohlin.umu@gmail.com>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY
  "Extensible Computational Chemistry Environment - modeling/workflow GUI tools")
set(CPACK_PACKAGING_INSTALL_PREFIX "/opt/ecce")
set(CPACK_GENERATOR "DEB")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "${CPACK_PACKAGE_CONTACT}")
set(CPACK_DEBIAN_PACKAGE_SECTION "science")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
# dpkg-shlibdeps only catches linked .so's, not a spawned subprocess --
# apache2 (the data server, see ecce-dataserver-start above) is invoked
# as an external binary, not linked, so it has to be listed explicitly.
# python3-wxgtk4.0 is only suggested: ECCE's own Details dialogs are .dlg
# files (#1157); a code pack made by others may still bring a Python one.
# ECCE needs no Perl (#868).
# openssl: ecce-remote-setup --tls makes and checks certificates with the
# command line tool (#236); the libraries come from shlibdeps. Apache's
# mod_ssl is in the apache2 package on Debian but its own package on RPM.
# xterm: editing an input file with the default editor (vi) opens it in
# an xterm (UserEditor.C).
set(CPACK_DEBIAN_PACKAGE_DEPENDS "apache2, apache2-utils, python3-gemmi, python3, mosquitto, libaprutil1, xterm, openssl")
# NWChem is a real Debian package (confirmed working: /usr/bin/nwchem,
# symlinked to nwchem.openmpi by the package itself) and the auto-register-
# this-machine flow (RunMgmt::registerLocalMachine()) defaults new machine
# registrations to it -- Recommends (not Depends) so `apt-get install
# ecce`/`apt-get install -f` pulls it in by default, matching that
# auto-registration default, without unconditionally forcing NWChem +
# its MPI/Fortran runtime dependencies onto anyone who explicitly opts
# out via --no-install-recommends.
# openssh-client: RCommand drives ssh/scp/sftp for remote machines;
# a purely local install never uses it.
# www-browser: the Help menu (BrowserHelp.C).
# povray: renders the Builder's .pov files (PovrayProgram.C).
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "nwchem, openssh-client, povray, autodock-vina, openbabel, python3-textual")
set(CPACK_DEBIAN_PACKAGE_SUGGESTS "www-browser, python3-wxgtk4.0")
# RelWithDebInfo keeps -g everywhere (useful while porting - see the
# CMAKE_BUILD_TYPE default above), which makes for a needlessly huge .deb;
# strip debug symbols out of the packaged copies only, not the build tree.
set(CPACK_STRIP_FILES ON)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)

# ---------------------------------------------------------------------------
#  RPM, for Fedora/RHEL/Rocky.  Built only when rpmbuild is present, so a
#  Debian box without it still packages exactly as before rather than
#  failing at the end of a long build.  Install it with `apt install rpm`.
#
#  The dependency list is NOT the Debian one with different spellings.
#  Real differences:
#
#    * apache2/apache2-utils are httpd/httpd-tools.
#    * python3-wxgtk4.0 is python3-wxpython4.
#    * mosquitto (broker and libmosquitto) is in Fedora and in EPEL for
#      RHEL/Rocky; one package covers both here.
#    * openssh-client is openssh-clients.
#
#  xterm is a Requires here for the reason given beside the Debian
#  CPACK_DEBIAN_PACKAGE_DEPENDS above (UserEditor.C's "vi" default running
#  inside xterm). ECCE needs no Perl.
#  Both package names are identical on Fedora/RHEL/Rocky.
#
#  nwchem is in Fedora but not in RHEL/Rocky without EPEL, so it stays a
#  weak dependency there too, matching the Debian Recommends.
#  firefox matches the Debian Suggests (BrowserHelp.C's Help-menu
#  fallback).
# The Coin viewer needs EPEL 9 / Fedora Coin4 at runtime (rpmbuild would also
# find it from the ELF, spelled out so the intent is visible).
set(_coin_rpm "")
if(ECCE_USE_COIN)
  set(_coin_rpm ", Coin4")
endif()
find_program(RPMBUILD_EXECUTABLE rpmbuild)
if(RPMBUILD_EXECUTABLE)
  list(APPEND CPACK_GENERATOR "RPM")
  set(CPACK_RPM_PACKAGE_LICENSE "ECL-2.0")
  set(CPACK_RPM_PACKAGE_GROUP "Applications/Engineering")
  set(CPACK_RPM_PACKAGE_URL "https://github.com/FriendsofECCE/ECCE")
  set(CPACK_RPM_PACKAGE_REQUIRES "httpd, httpd-tools, mod_ssl, openssl, python3, xterm, mosquitto, apr-util${_coin_rpm}")
  set(CPACK_RPM_PACKAGE_SUGGESTS "nwchem, openssh-clients, firefox, python3-wxpython4")
  set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
  #  /opt/ecce is ours, but /opt itself is owned by filesystem(5).  Without
  #  this the package claims /opt and conflicts with it.
  set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION "/opt")
  #  Built on Debian, so let rpmbuild work out library requirements from
  #  the binaries rather than trusting a hand-written list that would be
  #  wrong on both distributions.
  set(CPACK_RPM_PACKAGE_AUTOREQ ON)
  set(CPACK_RPM_PACKAGE_AUTOPROV OFF)
  #  rpmbuild rewrites "#!/usr/bin/env python3"; in a code pack that breaks the
  #  checksums of its manifest, and ecce-pack calls every pack changed (#475).
  set(CPACK_RPM_SPEC_MORE_DEFINE
      "%global __brp_mangle_shebangs_exclude_from data/client/packs/")
  #  With AutoProv off, nothing provides what the package requires of
  #  itself: config(ecce) for the %config files. dnf then refuses the
  #  install (#199). rpm adds the config() requirement itself, so provide it.
  set(CPACK_RPM_PACKAGE_PROVIDES "config(ecce) = %{version}-%{release}")
  message(STATUS "rpmbuild found: cpack will also produce an .rpm")
else()
  message(STATUS "rpmbuild not found: cpack will produce a .deb only "
                 "(apt install rpm to enable RPM packaging)")
endif()

# The site configuration an admin edits (sudo ecce -admin, ecce-remote-
# setup's copy of a server's machine list, #188) must survive upgrades,
# so it is a Debian conffile / RPM %config(noreplace). 
set(_ecce_siteconfig_conffiles
  Machines Queues QueueManagers DataServers site_runtime
  submit.site AppColors StartupMessage NewUserMessage
  CONFIG.dummy dummy.Q example-slurm.Q
  CONFIG-Examples/CONFIG.loadleveler CONFIG-Examples/CONFIG.lsf
  CONFIG-Examples/CONFIG.mpp2 CONFIG-Examples/CONFIG.pbs
  CONFIG-Examples/CONFIG.sge CONFIG-Examples/CONFIG.workstation)
set(_ecce_conffiles_debian ${CMAKE_BINARY_DIR}/conffiles/conffiles)
set(_ecce_conffiles_content "")
set(_ecce_rpm_filelist "")
foreach(_f ${_ecce_siteconfig_conffiles})
  string(APPEND _ecce_conffiles_content
         "${CPACK_PACKAGING_INSTALL_PREFIX}/siteconfig/${_f}\n")
  list(APPEND _ecce_rpm_filelist
       "%config(noreplace) ${CPACK_PACKAGING_INSTALL_PREFIX}/siteconfig/${_f}")
endforeach()
file(WRITE ${_ecce_conffiles_debian} "${_ecce_conffiles_content}")
# The maintainer scripts only REPORT csh in the site job-script files (never
# touch a conffile): the admin converts with `sudo ecce-csh2sh --convert --siteconfig`.
configure_file(${CMAKE_SOURCE_DIR}/packaging/postinst.in
               ${CMAKE_BINARY_DIR}/conffiles/postinst @ONLY)
configure_file(${CMAKE_SOURCE_DIR}/packaging/prerm.in
               ${CMAKE_BINARY_DIR}/conffiles/prerm @ONLY)
configure_file(${CMAKE_SOURCE_DIR}/packaging/rpm-post.sh.in
               ${CMAKE_BINARY_DIR}/conffiles/rpm-post.sh @ONLY)
set(CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION TRUE)
set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
    "${_ecce_conffiles_debian};${CMAKE_BINARY_DIR}/conffiles/postinst;${CMAKE_BINARY_DIR}/conffiles/prerm")
set(CPACK_RPM_POST_INSTALL_SCRIPT_FILE ${CMAKE_BINARY_DIR}/conffiles/rpm-post.sh)
set(CPACK_RPM_USER_FILELIST "${_ecce_rpm_filelist}")
# siteconfig/ is all client-side, so under the split it goes with ecce-client.
set(CPACK_DEBIAN_CLIENT_PACKAGE_CONTROL_EXTRA
    "${_ecce_conffiles_debian};${CMAKE_BINARY_DIR}/conffiles/postinst;${CMAKE_BINARY_DIR}/conffiles/prerm")
set(CPACK_RPM_CLIENT_POST_INSTALL_SCRIPT_FILE ${CMAKE_BINARY_DIR}/conffiles/rpm-post.sh)
set(CPACK_RPM_CLIENT_USER_FILELIST "${_ecce_rpm_filelist}")
# ---------------------------------------------------------------------------
# Split packaging (ECCE_SPLIT_PACKAGES). Every install() rule above already
# carries COMPONENT client/server; this block only decides whether CPack
# acts on those tags at all, and what each resulting package's own
# metadata is. No ecce-common component: auditing every install() rule
# above by which side reads it, nothing was needed by both -- siteconfig/
# and scripts/ are entirely client-read, data/admin and the Apache/broker
# config are entirely server-read. A common package would have shipped
# empty, so there isn't one.
# ---------------------------------------------------------------------------
if(ECCE_SPLIT_PACKAGES)
  # The version boundary below which a plain "ecce" install is the OLD
  # monolithic package -- ecce-client/ecce-server each Break+Replace it
  # so dpkg can upgrade one straight into the split pair instead of
  # refusing with a file-already-owned-by-another-package conflict. Kept
  # as its own variable (rather than reusing _ecce_deb_version directly
  # in the Breaks string) because the branch is still versioned 8.17.0 --
  # whichever release first ships split packages is the real boundary,
  # and that is a decision for whoever cuts that release, not something
  # to hardcode here now.
  # Not a cache variable: a cached default froze at the version of the
  # build directory's first configure (8.17.0), so an 8.17.x install was
  # not replaced and the upgrade stopped on file conflicts.
  if(NOT ECCE_MONOLITHIC_BREAK_VERSION_OVERRIDE)
    set(ECCE_MONOLITHIC_BREAK_VERSION "${_ecce_deb_version}")
  else()
    set(ECCE_MONOLITHIC_BREAK_VERSION "${ECCE_MONOLITHIC_BREAK_VERSION_OVERRIDE}")
  endif()

  # CPack falls back to the monolithic-build globals below (Depends,
  # Recommends, Suggests) for any component that doesn't set its own --
  # confirmed live: without this, ecce-server
  # picked up "Recommends: nwchem" from CPACK_DEBIAN_PACKAGE_RECOMMENDS
  # above, which is wrong for a headless server box.
  # CPACK_DEBIAN_PACKAGE_SUGGESTS ("www-browser" --
  # client-only, the Help menu) leaks
  # the same way if left unset: it showed up as a Suggests on ecce-server, found the same way as the Recommends
  # case above. Clear all three globals here so every component's
  # metadata is exactly what this block sets and nothing leaks in from
  # the monolithic settings above.
  unset(CPACK_DEBIAN_PACKAGE_DEPENDS)
  unset(CPACK_DEBIAN_PACKAGE_RECOMMENDS)
  unset(CPACK_DEBIAN_PACKAGE_SUGGESTS)

  set(CPACK_DEB_COMPONENT_INSTALL ON)
  set(CPACK_COMPONENTS_ALL client server)
  # Each component becomes its own independently installable package
  # rather than CPack's default of one combined "unspecified"-grouped
  # archive; auto-shlibdeps and auto-provides/requires run separately per
  # component package (so e.g. only ecce-client ends up depending on
  # wxWidgets/Xerces, since only its ELF binaries link them).
  set(CPACK_DEB_COMPONENT_INSTALL ON)
  set(CPACK_COMPONENTS_GROUPING IGNORE)
  set(CPACK_DEBIAN_ENABLE_COMPONENT_DEPENDS ON)
  set(CPACK_RPM_COMPONENT_INSTALL ON)

  set(CPACK_DEBIAN_CLIENT_PACKAGE_NAME "ecce-client")
  set(CPACK_DEBIAN_CLIENT_FILE_NAME DEB-DEFAULT)
  set(CPACK_DEBIAN_CLIENT_PACKAGE_DESCRIPTION
    "Extensible Computational Chemistry Environment - client (GUI apps, input generators/parsers, job-launch tooling)")
  # apache2/apache2-utils move to ecce-server; everything else is needed
  # here (xterm for the reason
  # given beside the monolithic set above).
  #
  # libmosquitto1 is what every messaging process links. A local session
  # runs ECCE's own broker (#1007), so the client needs no mosquitto
  # program; ecce-server, which a central server's account needs, depends
  # on it.
  set(CPACK_DEBIAN_CLIENT_PACKAGE_DEPENDS
      "python3-gemmi, xterm, libmosquitto1, curl, openssl")
  # A client on the SAME machine as a server benefits from it (the
  # default "everything on one box" case this project still ships), but
  # a client of an already-central server (#167/#138 -- the teaching
  # deployment) has no use for a local data server or broker at all, and
  # local mode needs neither, so ecce-server and nwchem are only Suggests:
  # apt installs Recommends by default, and those two pulled in Apache and
  # MPI for every client.
  # autodock-vina: Debian's Vina 1.2.x, /usr/bin/vina, which the first-start
  # registration finds on PATH; docking is optional, so Suggests (#455).
  # openbabel: without /usr/bin/obabel the Builder and the docking set-up read
  # only the formats ECCE reads itself, and a V3000 molfile fails outright
  # (#1343); the client works without it, so Suggests.
  # povray: renders the .pov files the Builder writes (Display in the
  # POV-Ray options); without it the .pov is still saved.
  set(CPACK_DEBIAN_CLIENT_PACKAGE_RECOMMENDS "openssh-client, povray")
  set(CPACK_DEBIAN_CLIENT_PACKAGE_SUGGESTS "ecce-server, nwchem, gromacs, mopac, xtb, cp2k, autodock-vina, openbabel, www-browser, python3-wxgtk4.0")
  # Lets dpkg upgrade a monolithic 8.x "ecce" straight into ecce-client:
  # without this, installing ecce-client while the old ecce package still
  # owns e.g. /opt/ecce/bin/organizer is a file-already-owned conflict,
  # not an upgrade.
  set(CPACK_DEBIAN_CLIENT_PACKAGE_BREAKS "ecce (<< ${ECCE_MONOLITHIC_BREAK_VERSION})")
  set(CPACK_DEBIAN_CLIENT_PACKAGE_REPLACES "ecce (<< ${ECCE_MONOLITHIC_BREAK_VERSION})")

  set(CPACK_DEBIAN_SERVER_PACKAGE_NAME "ecce-server")
  set(CPACK_DEBIAN_SERVER_FILE_NAME DEB-DEFAULT)
  set(CPACK_DEBIAN_SERVER_PACKAGE_DESCRIPTION
    "Extensible Computational Chemistry Environment - server (WebDAV data server, message broker)")
  # The gateway scripts, ecce-remote-setup and the GUI-free job agent
  # (launchjob, eccejobmaster, eccejobstore) ship in ecce-client, and a server
  # needs them, so the server brings the client -- GUI libraries included,
  # unused on a headless box. A separate worker package is not warranted.
  set(CPACK_DEBIAN_SERVER_PACKAGE_DEPENDS "apache2, apache2-utils, mosquitto, libaprutil1, openssl, python3, ecce-client (= ${_ecce_deb_version})")
  # The full-screen server TUI; without it ecce-server-tui falls back to menus.
  set(CPACK_DEBIAN_SERVER_PACKAGE_RECOMMENDS "python3-textual")
  # ecce-server-tui (9.6.x and older) is part of ecce-server now; Replaces +
  # Breaks make apt remove the old package when ecce-server is upgraded.
  set(CPACK_DEBIAN_SERVER_PACKAGE_BREAKS "ecce (<< ${ECCE_MONOLITHIC_BREAK_VERSION}), ecce-server-tui (<< ${_ecce_deb_version})")
  set(CPACK_DEBIAN_SERVER_PACKAGE_REPLACES "ecce (<< ${ECCE_MONOLITHIC_BREAK_VERSION}), ecce-server-tui (<< ${_ecce_deb_version})")
  set(CPACK_DEBIAN_SERVER_PACKAGE_PROVIDES "ecce-server-tui (= ${_ecce_deb_version})")

  # No "ecce" metapackage (Andy, 2026-09-30): ECCE ships as loose files, not
  # from an apt/dnf repository, so it would never pull the halves in on an
  # upgrade, and its unpack removed the monolithic files first.

  if(RPMBUILD_EXECUTABLE)
    set(CPACK_RPM_CLIENT_PACKAGE_NAME "ecce-client")
    set(CPACK_RPM_CLIENT_FILE_NAME RPM-DEFAULT)
    # mosquitto provides both the library and the broker on RPM distros;
    # the client needs only the library (a local session runs ECCE's own
    # broker, #1007), but there is no package with the library alone.
    set(CPACK_RPM_CLIENT_PACKAGE_REQUIRES
        "xterm, mosquitto, curl, openssl${_coin_rpm}")
    set(CPACK_RPM_CLIENT_PACKAGE_SUGGESTS
        "ecce-server, nwchem, gromacs, mopac, openssh-clients, povray, firefox, python3-wxpython4")
    # RPM has no direct Breaks/Replaces pair; Obsoletes+Provides is the
    # idiomatic equivalent for "this package supersedes an older one
    # that owned the same paths", and Conflicts blocks the two from
    # being installed side by side (the old monolithic package is
    # exactly what ecce-client+ecce-server now provide between them, so
    # letting both stay installed would leave stale duplicate files).
    set(CPACK_RPM_CLIENT_PACKAGE_OBSOLETES "ecce < ${ECCE_MONOLITHIC_BREAK_VERSION}")
    set(CPACK_RPM_CLIENT_PACKAGE_CONFLICTS "ecce < ${ECCE_MONOLITHIC_BREAK_VERSION}")
    set(CPACK_RPM_SERVER_PACKAGE_NAME "ecce-server")
    set(CPACK_RPM_SERVER_FILE_NAME RPM-DEFAULT)
    set(CPACK_RPM_SERVER_PACKAGE_REQUIRES "httpd, httpd-tools, mod_ssl, openssl, mosquitto, apr-util, python3, ecce-client = ${_ecce_deb_version}")
    set(CPACK_RPM_SERVER_PACKAGE_RECOMMENDS "python3-textual")
    set(CPACK_RPM_SERVER_PACKAGE_OBSOLETES "ecce < ${ECCE_MONOLITHIC_BREAK_VERSION}, ecce-server-tui < ${_ecce_deb_version}")
    set(CPACK_RPM_SERVER_PACKAGE_PROVIDES "ecce-server-tui = ${_ecce_deb_version}")
    set(CPACK_RPM_SERVER_PACKAGE_CONFLICTS "ecce < ${ECCE_MONOLITHIC_BREAK_VERSION}")
    set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION "/opt")
    set(CPACK_RPM_CLIENT_PACKAGE_AUTOREQ ON)
    set(CPACK_RPM_CLIENT_PACKAGE_PROVIDES "config(ecce-client) = %{version}-%{release}")
    # The Textual interface is optional and is not available in all RPM
    # repositories. Keep the server package's runtime dependencies explicit
    # above instead of auto-generating a hard python3dist(textual) requirement.
    set(CPACK_RPM_SERVER_PACKAGE_AUTOREQ OFF)
    set(CPACK_RPM_PACKAGE_AUTOPROV OFF)
  endif()
endif()

# A .deb/.rpm puts the files under /opt/ecce and the wrappers in /usr/bin,
# but the wrappers, the systemd unit and the scripts carry ECCE_HOME_DIR as
# configured. A tree configured for a private install would package without
# error into a package whose `ecce` is not on PATH and whose
# ecce-broker.service never starts, so cpack refuses it.
file(WRITE ${CMAKE_BINARY_DIR}/CPackProjectConfig.cmake "
if(CPACK_GENERATOR MATCHES \"^(DEB|RPM)$\" AND
   NOT (\"${ECCE_HOME_DIR}\" STREQUAL \"${CPACK_PACKAGING_INSTALL_PREFIX}\" AND
        \"${ECCE_WRAPPER_DESTINATION}\" STREQUAL \"/usr/bin\"))
  message(FATAL_ERROR \"This tree is configured for a private install \"
    \"(ECCE_HOME_DIR=${ECCE_HOME_DIR}, ECCE_WRAPPER_DESTINATION=\"
    \"${ECCE_WRAPPER_DESTINATION}); a package needs \"
    \"${CPACK_PACKAGING_INSTALL_PREFIX} and /usr/bin. \"
    \"Package from a tree configured with the defaults.\")
endif()
")
set(CPACK_PROJECT_CONFIG_FILE ${CMAKE_BINARY_DIR}/CPackProjectConfig.cmake)

include(CPack)

# ---------------------------------------------------------------------------
# Tests
#
# tests/parsers is a standalone, script-level regression suite for the
# parser / property pipeline: it replays checked-in chemistry-code output
# through the real .desc Begin/Skip/Lines/End/Frequency algorithm and the
# real scripts/parsers/* scripts and diffs the extracted properties against
# checked-in expected output.  It needs only python3 and perl -- no build,
# no GUI, no ECCE services, no chemistry codes -- so it is registered here
# purely so `ctest` picks it up; nothing else in the build depends on it,
# and the fixtures are deliberately NOT installed into the package.
#
#     cd build-cmake && ctest -R parsers --output-on-failure
# ---------------------------------------------------------------------------
enable_testing()

# #759: the commands AGENTS.md names exist in the build.
add_test(NAME agents_md
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/ai/agents_md_test.py
                 ${CMAKE_SOURCE_DIR} ${CMAKE_BINARY_DIR})
find_program(PYTHON3_EXECUTABLE NAMES python3)

# HTTP/WebDAV dates must parse English month names independently of LC_TIME.
add_executable(datetime_test tests/datetime/datetime_test.C)
target_link_libraries(datetime_test PRIVATE ecceutil)
add_test(NAME datetime COMMAND datetime_test)

# tests/exceptions -- which exceptions print a "Throw Log" when thrown.
add_executable(throwlog_test tests/exceptions/throwlog_test.C)
target_link_libraries(throwlog_test PRIVATE ecceutil)
add_test(NAME throwlog COMMAND throwlog_test)
add_test(NAME throwlog-all COMMAND throwlog_test all)

# Validate the bounded machine-profile request representation.
add_executable(machine_profile_test tests/tdat/machine_profile_test.C)
target_link_libraries(machine_profile_test PRIVATE eccetdat ecceutil)
add_test(NAME machine_profile COMMAND machine_profile_test)
set_tests_properties(machine_profile PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR}")

# tests/releasecheck -- version order and release-line choice of the update
# check (#273), on canned GitHub JSON.
add_executable(releasecheck_test tests/releasecheck/releasecheck_test.C)
target_link_libraries(releasecheck_test PRIVATE ecceutil)
add_test(NAME releasecheck COMMAND releasecheck_test)

# tests/systemfolder -- the Organizer's Local data node is a system folder (#288).
# Which paths are inside the data folder, for the command-line tools (#1285).
add_executable(pathurl_test tests/localdata/pathurl_test.C)
target_link_libraries(pathurl_test PRIVATE ecceutil)
add_test(NAME localdata_pathurl COMMAND pathurl_test)
# A Windows drive in a file URL keeps its colon; both spellings are one node (#1289).
add_executable(ecceurl_drive_test tests/localdata/ecceurl_drive_test.C)
target_link_libraries(ecceurl_drive_test PRIVATE ecceutil)
add_test(NAME ecceurl_drive COMMAND ecceurl_drive_test)
add_test(NAME localdata_one_check
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_CURRENT_SOURCE_DIR}/tests/localdata/one_data_folder_check_test.py
                 ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(systemfolder_test tests/systemfolder/systemfolder_test.C)
target_link_libraries(systemfolder_test PRIVATE ecceutil)
add_test(NAME systemfolder COMMAND systemfolder_test)

# A trace step with no frame goes to the nearest frame (GROMACS traces are
# thinned to 100 frames, the energy plot is not).
add_executable(proptsvec_nearest_test tests/tdat/proptsvec_nearest_test.C)
target_link_libraries(proptsvec_nearest_test PRIVATE eccetdat ecceutil)
add_test(NAME proptsvec_nearest COMMAND proptsvec_nearest_test)

# A dihedral scan through 180 degrees is shown from -180 to 180.
add_executable(dihedral_order_test tests/util/dihedral_order_test.C)
add_test(NAME dihedral_order COMMAND dihedral_order_test)

# POV-Ray: ECCE_POVRAY, the preference, PATH; without it, what to install.
if(NOT WIN32)
  add_executable(povray_program_test tests/util/povray_program_test.C)
  target_link_libraries(povray_program_test PRIVATE ecceutil)
  add_test(NAME povray_program COMMAND povray_program_test)
  set_tests_properties(povray_program PROPERTIES TIMEOUT 60
    ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/povray-home")
endif()

# Energy Calculator: no energy for a reaction that is not balanced.
add_executable(energysums_test tests/tdat/energysums_test.C)
target_link_libraries(energysums_test PRIVATE eccetdat ecceutil)
add_test(NAME energysums COMMAND energysums_test)

add_executable(distance_selection_test tests/tdat/distance_selection_test.C)
target_link_libraries(distance_selection_test PRIVATE eccetdat ecceutil)
add_test(NAME distance_selection COMMAND distance_selection_test)
set_tests_properties(distance_selection PROPERTIES ENVIRONMENT
  "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}")

# BondDistort: bond changes around one atom, Jahn-Teller preset (#619).
add_executable(bonddistort_test tests/tdat/bonddistort_test.C)
target_link_libraries(bonddistort_test PRIVATE eccetdat ecceutil)
add_test(NAME bonddistort COMMAND bonddistort_test)
set_tests_properties(bonddistort PROPERTIES ENVIRONMENT
  "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}")

# What each code does with the Builder's constraints, from its .edml (#1483).
add_executable(constraint_use_test tests/geomconstraint/constraint_use_test.C)
add_test(NAME constraint_use COMMAND ${PYTHON3_EXECUTABLE}
  ${CMAKE_SOURCE_DIR}/tests/geomconstraint/constraint_use_test.py $<TARGET_FILE:constraint_use_test>)

# CoordCombine: take some atoms' coordinates from another structure (#620).
add_executable(coordcombine_test tests/tdat/coordcombine_test.C)
target_link_libraries(coordcombine_test PRIVATE eccetdat ecceutil)
add_test(NAME coordcombine COMMAND coordcombine_test)

# Convex hulls of coordination shells for the viewer's polyhedra (#1432).
add_executable(convexhull_test tests/util/convexhull_test.C)
target_link_libraries(convexhull_test PRIVATE ecceutil)
add_test(NAME convexhull COMMAND convexhull_test)
add_executable(latticeplane_test tests/util/latticeplane_test.C)
target_link_libraries(latticeplane_test PRIVATE ecceutil)
add_test(NAME latticeplane COMMAND latticeplane_test)
add_test(NAME latticeplane_numpy
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/util/latticeplane_numpy_test.py
                 $<TARGET_FILE:latticeplane_test>)
set_tests_properties(latticeplane_numpy PROPERTIES SKIP_RETURN_CODE 77)

# No new literal /tmp or /bin/rm|cp|ls|mv in the C++ sources (#413).
add_test(NAME literal_paths COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/literal_paths/run_tests.py)

# The ECCE_HIDE_MO_DIAGRAM site setting (#280).
add_executable(sitehide_test tests/systemfolder/sitehide_test.C)
target_link_libraries(sitehide_test PRIVATE ecceutil)
add_test(NAME sitehide COMMAND sitehide_test)

# tests/cpucores (#436): physical/logical core counts.
add_executable(cpucores_test tests/cpucores/cpucores_test.C)
target_link_libraries(cpucores_test PRIVATE ecceutil)
add_test(NAME cpucores COMMAND cpucores_test)

# Preferences > Advanced switches reach started programs' environment (#307).
add_executable(envswitches_test tests/envswitches/envswitches_test.C)
target_link_libraries(envswitches_test PRIVATE ecceutil)
add_test(NAME envswitches COMMAND envswitches_test)
# Help > Report a Problem...: the archive and its masking, and the diagnostic
# script as on macOS (#1100).
add_executable(reportproblem_test tests/reportproblem/reportproblem_test.C
  src/wxgui/ewxClasses/ewxReportProblem.C)
target_compile_definitions(reportproblem_test PRIVATE ${wxWidgets_DEFINITIONS}
  MASKING_TABLE="${CMAKE_SOURCE_DIR}/tests/reportproblem/masking.txt")
target_include_directories(reportproblem_test PRIVATE ${wxWidgets_INCLUDE_DIRS})
target_link_libraries(reportproblem_test PRIVATE ecceutil ${wxWidgets_LIBRARIES})
add_test(NAME reportproblem COMMAND reportproblem_test)
# User, computer and calculation names in the same reports (#143).
add_test(NAME reportproblem_names COMMAND ${PYTHON3_EXECUTABLE}
  ${CMAKE_SOURCE_DIR}/tests/reportproblem/names_test.py)
if(NOT WIN32)
  add_test(NAME reportproblem_diagnose COMMAND ${PYTHON3_EXECUTABLE}
    ${CMAKE_SOURCE_DIR}/tests/reportproblem/diagnose_test.py
    ${CMAKE_SOURCE_DIR}/packaging/ecce-diagnose)
endif()

# The viewer's software/hardware OpenGL path choice (#566).
add_executable(glpath_test tests/glpath/glpath_test.C)
target_link_libraries(glpath_test PRIVATE ecceutil)
add_test(NAME glpath COMMAND glpath_test)

# tests/formula -- the Hill-order formula shown in the Organizer.
# tests/builder (#222): the element chooser's layout and search, no display.
add_executable(elementlayout_test tests/builder/elementlayout_test.C)
target_include_directories(elementlayout_test PRIVATE src/apps/builder)
target_link_libraries(elementlayout_test PRIVATE eccetdat ecceutil)
# The MO Diagram's one-atom (aufbau) view: arrows per orbital (#813).
add_executable(aufbau_model_test tests/builder/aufbau_model_test.C)
target_include_directories(aufbau_model_test PRIVATE src/apps/builder)
add_test(NAME aufbau_model COMMAND aufbau_model_test)
# MD Summary's averages leave out the stages before production (#1483).
add_executable(mdaverage_test tests/builder/mdaverage_test.C)
target_include_directories(mdaverage_test PRIVATE src/apps/builder)
add_test(NAME mdaverage COMMAND mdaverage_test)
# The principal quantum number in orbital labels (#827).
add_executable(shelllabel_test tests/builder/shelllabel_test.C)
target_link_libraries(shelllabel_test PRIVATE eccetdat ecceutil)
add_test(NAME shelllabel COMMAND shelllabel_test)
# The chooser alone, for screenshots on a display with no ECCE services.
add_executable(chooser_shot tests/builder/chooser_shot.C src/apps/builder/ElementChooser.C)
target_include_directories(chooser_shot PRIVATE src/apps/builder ${wxWidgets_INCLUDE_DIRS})
target_compile_definitions(chooser_shot PRIVATE ${wxWidgets_DEFINITIONS})
target_link_libraries(chooser_shot PRIVATE eccewxgui eccewxthings eccetdat ecceutil ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES})
# The Calculation Summary's long-value wrap alone (#490).
# It calls GTK directly, so only where wx is built on GTK.
if(GTK3_FOUND)
  add_executable(summary_wrap_shot tests/builder/summary_wrap_shot.C)
  target_include_directories(summary_wrap_shot PRIVATE ${wxWidgets_INCLUDE_DIRS} ${GTK3_INCLUDE_DIRS})
  target_compile_definitions(summary_wrap_shot PRIVATE ${wxWidgets_DEFINITIONS})
  target_link_libraries(summary_wrap_shot PRIVATE eccewxgui eccewxthings eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES})
endif()
add_test(NAME elementlayout COMMAND elementlayout_test)
# The element data file behind the Periodic Table's data area (#988).
add_executable(elementdata_test tests/builder/elementdata_test.C)
target_link_libraries(elementdata_test PRIVATE eccetdat ecceutil)
add_test(NAME elementdata COMMAND elementdata_test ${CMAKE_SOURCE_DIR}/data/client/config/ElementData)
# The examples' archives read the same as the folders they are made from (#569).
if(TARGET example_archives)
  add_executable(stored_files_test tests/dsm/stored_files_test.C)
  target_link_libraries(stored_files_test PRIVATE eccedsi ZLIB::ZLIB)
  add_test(NAME stored_files COMMAND stored_files_test
           ${CMAKE_SOURCE_DIR}/data/client/examples
           ${CMAKE_BINARY_DIR}/example-archives
           ${CMAKE_BINARY_DIR}/stored-files-test)
endif()
# The Density Map's picture of a calculation folder without the Builder (#215).
add_executable(densitymap_shot tests/builder/densitymap_shot.C src/apps/builder/DensityMapDraw.C)
target_include_directories(densitymap_shot PRIVATE src/apps/builder ${wxWidgets_INCLUDE_DIRS} ${XercesC_INCLUDE_DIRS})
target_compile_definitions(densitymap_shot PRIVATE ${wxWidgets_DEFINITIONS})
target_link_libraries(densitymap_shot PRIVATE eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES})

set_tests_properties(elementlayout PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=elementlayout;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/elementlayout-home")

# A long molecule's map fills its panel and its labels do not touch (#1433).
add_test(NAME densitymap_long
  COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/builder/densitymap_long_test.py
          $<TARGET_FILE:densitymap_shot>)
set_tests_properties(densitymap_long PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=densitymaplong;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/densitymaplong-home")

# tests/tdat/densityplane_test (#215): plane model, offset, degenerate sum.
add_executable(densityplane_test tests/tdat/densityplane_test.C)
target_include_directories(densityplane_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(densityplane_test PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES})
add_test(NAME densityplane
  COMMAND densityplane_test ${CMAKE_SOURCE_DIR}/tests/builder/densitymap-fixtures)
set_tests_properties(densityplane PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=densityplane;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/densityplane-home")

# #799/#800: analytic AO derivatives against finite differences, and the CLI
# against numbers from Multiwfn (see tests/tdat/densityfields_oracle.py).
add_executable(densityfields_test tests/tdat/densityfields_test.C)
target_include_directories(densityfields_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(densityfields_test PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES})
add_test(NAME densityfields
  COMMAND densityfields_test ${CMAKE_SOURCE_DIR}/tests/tdat/densityfields-fixtures)
set_tests_properties(densityfields PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=densityfields;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/densityfields-home")
add_test(NAME densityfields_cli
  COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/tdat/densityfields_cli_test.py
          $<TARGET_FILE:ecce-density-field> ${CMAKE_SOURCE_DIR}/tests/tdat/densityfields-fixtures)
set_tests_properties(densityfields_cli PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=densityfields;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/densityfields-home")

# #802: Fukui functions of formaldehyde from three ECCE-QM runs.
add_executable(fukui_test tests/tdat/fukui_test.C)
target_include_directories(fukui_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(fukui_test PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES})
add_test(NAME fukui
  COMMAND fukui_test ${CMAKE_SOURCE_DIR}/tests/tdat/fukui-fixtures
          ${CMAKE_SOURCE_DIR}/tests/tdat/densityfields-fixtures/n2)
set_tests_properties(fukui PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fukui;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fukui-home")

# tests/tdat/planeintegral_test (#749): lineprofile's plane integral against an
# analytic oracle read from the molden file of the same wavefunction.
add_test(NAME planeintegral
  COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/tdat/planeintegral_test.py
          $<TARGET_FILE:lineprofile> ${CMAKE_SOURCE_DIR}/tests/tdat/planeintegral-fixtures)
set_tests_properties(planeintegral PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=planeintegral;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/planeintegral-home")

# tests/tdat/densitydifference_test (#726): complex minus fragments.
add_executable(densitydifference_test tests/tdat/densitydifference_test.C)
target_include_directories(densitydifference_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(densitydifference_test PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES})
add_test(NAME densitydifference
  COMMAND densitydifference_test ${CMAKE_SOURCE_DIR}/tests/builder/difference-fixtures)
set_tests_properties(densitydifference PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=densitydifference;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/densitydifference-home")

# tests/tdat/deformation_test (#801): molecule minus spherical free atoms.
add_executable(deformation_test tests/tdat/deformation_test.C)
target_include_directories(deformation_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(deformation_test PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES})
add_test(NAME deformation
  COMMAND deformation_test ${CMAKE_SOURCE_DIR}/tests)
set_tests_properties(deformation PROPERTIES TIMEOUT 300
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=deformation;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/deformation-home")

# tests/tdat/radialdist_test: quadrature on analytic functions, and the
# stored H, Ne, Ar, H2, N2 calculations: spherical averages and line profiles.
add_executable(radialdist_test tests/tdat/radialdist_test.C)
target_include_directories(radialdist_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(radialdist_test PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES})
add_test(NAME radialdist
  COMMAND radialdist_test ${CMAKE_SOURCE_DIR}/tests/builder/radialdist-fixtures)
set_tests_properties(radialdist PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=radialdist;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/radialdist-home")

# tests/tdat/spintables_test: composition text, ordering and share in the
# MOs panel's spin density tables.
add_executable(periodic_parts_test tests/util/periodic_parts_test.C)
target_link_libraries(periodic_parts_test PRIVATE ecceutil)
add_test(NAME periodic_parts COMMAND periodic_parts_test)

add_executable(spintables_test tests/tdat/spintables_test.C)
target_link_libraries(spintables_test PRIVATE eccetdat ecceutil)
add_test(NAME spintables COMMAND spintables_test)

# tests/tdat/spindensity_test: the spin density integrates to Nalpha - Nbeta.
add_executable(spindensity_test tests/tdat/spindensity_test.C)
target_include_directories(spindensity_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(spindensity_test PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES})
add_test(NAME spindensity
  COMMAND spindensity_test ${CMAKE_SOURCE_DIR}/tests/builder/radialdist-fixtures
          ${CMAKE_SOURCE_DIR}/tests/ecceqm/fixtures)
set_tests_properties(spindensity PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=spindensity;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/spindensity-home")

add_executable(formula_test tests/formula/formula_test.C)
target_link_libraries(formula_test PRIVATE eccetdat ecceutil)
add_test(NAME formula COMMAND formula_test)

# tests/multipole (#428): angular surfaces of the quadrupole to hexadecapole.
add_executable(multipole_test tests/multipole/multipole_test.C)
target_link_libraries(multipole_test PRIVATE ecceutil)
target_compile_definitions(multipole_test PRIVATE ECCE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME multipole COMMAND multipole_test)

# tests/geomconstraint (#393): the scan setting survives the constraint XML.
add_executable(scan_xml_test tests/geomconstraint/scan_xml_test.C)
if(APPLE)   # ld64 resolves the cycles itself and has no RESCAN group
  target_link_libraries(scan_xml_test PRIVATE eccexml eccetdat ecceutil ${XercesC_LIBRARIES})
else()
  target_link_libraries(scan_xml_test PRIVATE
    "$<LINK_GROUP:RESCAN,eccexml;eccetdat;ecceutil>" ${XercesC_LIBRARIES})
endif()
add_test(NAME scan_xml COMMAND scan_xml_test)
set_tests_properties(scan_xml PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")
add_test(NAME gaussian_scan_decks
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/gaussian_scan/run_tests.py)
# tests/held_values (#1514): each installed program is asked whether it holds what ECCE writes.
add_test(NAME held_values
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/held_values/run_tests.py)
set_tests_properties(held_values PROPERTIES TIMEOUT 1500)
add_test(NAME opt_hessian_decks
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/opt_hessian/run_tests.py)
# Reference test for the symmetry helpers (#422): runs the Fortran binaries of
# this build over tests/symmetry/reference/corpus and compares with the goldens.
add_test(NAME symmetry_reference
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/symmetry/reference/run_tests.py
          --impl ${CMAKE_BINARY_DIR} --quiet)
# The C++ ports against the same goldens (#1458).
add_test(NAME symmetry_reference_cxx
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/symmetry/reference/run_tests.py
          --impl ${CMAKE_BINARY_DIR} --quiet)
set_tests_properties(symmetry_reference_cxx PROPERTIES
  ENVIRONMENT "ECCE_CXX_SYMMETRY=1")
# The atoms the Fortran getfrag kept, stored: needs no Fortran (#1458).
add_test(NAME symmetry_getfrag_cxx
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/symmetry/reference/getfrag_test.py
          --impl ${CMAKE_BINARY_DIR})
# Both versions on random fragments and molecules in every group: getfrag,
# genmol, symops, autosym, and Find, Clean and Generate one after the other.
add_test(NAME symmetry_random_cxx
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/symmetry/reference/compare_random.py
          --fortran ${CMAKE_BINARY_DIR} --cpp ${CMAKE_BINARY_DIR} --cases 20)
# Molecules for which the Fortran takes wrong axes, and Clean's limit (#1475).
add_test(NAME symmetry_wrong_axes
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/symmetry/reference/wrong_axes_test.py
          --impl ${CMAKE_BINARY_DIR})
# Cubic molecules the Fortran calls C1 in some orientations (#1475).
add_test(NAME symmetry_cubic_molecules
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/symmetry/reference/cubic_molecules_test.py
          --impl ${CMAKE_BINARY_DIR})
# The full group in every orientation and atom order (#1478).
add_test(NAME symmetry_point_groups
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/symmetry/reference/point_groups_test.py
          --impl ${CMAKE_BINARY_DIR})
add_test(NAME symmetry_reference_determinism
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/symmetry/reference/generate_goldens.py
          --impl ${CMAKE_BINARY_DIR} --check-determinism)
# ORCA relaxed scan (#393): deck and a real ORCA 6 run, skipped without ORCA
add_test(NAME orca_scan COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/orca_scan/run_tests.py)
set_tests_properties(orca_scan PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
# TD-DFT options reach the ORCA and Gaussian 16 decks (#383).
add_test(NAME tddft_setup COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/tddft/run_tests.py)
set_tests_properties(tddft_setup PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
# ORCA dispersion setting and legacy functional names (#593).
add_test(NAME orca_dispersion COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/orca_dispersion/run_tests.py)
# ORCA integration grid setting (DefGrid1/2/3) and grid keywords in legacy functional names (#644).
add_test(NAME orca_grid COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/orca_grid/run_tests.py)
add_test(NAME orca_epr COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/orca_epr/run_tests.py)
# Custom solvent (dielectric constant + refractive index) for ORCA and Gaussian 16 (#642).
add_test(NAME custom_solvent COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/custom_solvent/run_tests.py)
# Effective core potentials of the basis set library: channel order, LANL numbers.
add_test(NAME ecplibrary COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/ecplibrary/run_tests.py)
# The Input Checker on a potential stored before that correction (#1487).
add_test(NAME ecpstored COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/ecplibrary/old_potential_test.py)
# A set for the whole system: potential or set of one element or atom changed.
add_test(NAME basis_one_element COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/basisload/run_tests.py --groups)
set_tests_properties(basis_one_element PROPERTIES
                     ENVIRONMENT "ECCE_TEST_BUILD=${CMAKE_BINARY_DIR}")
# BasisFlatten and the ORCA MO table against real ORCA output, incl. HF/cc-pVQZ
# with a g shell: every MO c^T S c = 1, trace(PS) = N (#861).
add_test(NAME basisflatten COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/basisflatten/run_tests.py)
# std2Gaussian-98 in Python against cases captured from its Perl (#868).
add_test(NAME basislegacy COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/basislegacy/run_tests.py)
# std2molcas in Python against cases captured from its Perl (#868).
add_test(NAME basis_molcas_port COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/basis/molpro_molcas_port_test.py)
# std2GAMESS-UK in Python against cases captured from its Perl (#868).
add_test(NAME basis_gamessuk_port COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/basis/gamess_python_port_test.py)
# std2NWChem, std2ORCA, std2ECCEQM and rdStandardGBS in Python against Perl (#868).
add_test(NAME basis_core_port COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/basis/python_port_test.py)
set_tests_properties(basisflatten PROPERTIES ENVIRONMENT ECCE_TEST_BUILD=${CMAKE_BINARY_DIR})
# ORCA Geometry/GeoVib on one atom: no Opt, Freq kept; runs ORCA when installed (#623).
add_test(NAME orca_one_atom COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/orca_one_atom/run_tests.py)
add_test(NAME orca_copt COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/orca_copt/run_tests.py)
# Opt=QST2/QST3 decks for HCN<->HNC, run with Gaussian 16 when installed (#419)
add_test(NAME gaussian_qst
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/gaussian_qst/run_tests.py ${CMAKE_SOURCE_DIR} ${CMAKE_BINARY_DIR})
set_tests_properties(gaussian_qst PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)

# QM lab exercise 1 (Diels-Alder) set up for Gaussian 16 and ORCA (#564); decks only.
add_test(NAME lab_qm_ex1 COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/lab_qm_ex1/run_tests.py)
# Every input of the lab, compared with the one that ran (#564, #762).
add_test(NAME lab_inputs COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/lab_inputs/run_tests.py)

# Gaussian 16 IRC route keywords (#688).
add_test(NAME gaussian_irc COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/gaussian_irc/run_tests.py)

# tests/dummy_atoms (#298): dummy atom X is not an element for basis/formula.
# Which structures get GROMACS' periodic molecules by default (#564).
add_executable(endless_molecule_test tests/fragment_summary/endless_molecule_test.C)
target_link_libraries(endless_molecule_test PRIVATE eccetdat ecceutil)
add_test(NAME endless_molecule COMMAND endless_molecule_test)
set_tests_properties(endless_molecule PROPERTIES ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR}")
add_executable(dummy_fragment_test tests/dummy_atoms/dummy_fragment_test.C)
target_link_libraries(dummy_fragment_test PRIVATE eccetdat ecceutil)
add_test(NAME dummy_fragment COMMAND dummy_fragment_test)
set_tests_properties(dummy_fragment PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")
# #1193: the cluster cut between a GROMACS step and the next step.
add_executable(gromacs_cluster_test tests/workflow/gromacs_cluster_test.C)
target_link_libraries(gromacs_cluster_test PRIVATE eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil ${XercesC_LIBRARIES})
add_test(NAME gromacs_cluster COMMAND gromacs_cluster_test)
set_tests_properties(gromacs_cluster PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")
# #1193: the same cut after a LAMMPS step, box from the stored LATTICEVEC.
add_executable(lammps_cluster_test tests/workflow/lammps_cluster_test.C)
target_link_libraries(lammps_cluster_test PRIVATE eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil ${XercesC_LIBRARIES})
add_test(NAME lammps_cluster COMMAND lammps_cluster_test)
set_tests_properties(lammps_cluster PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")
# #699: the cell of the last step of a cell optimisation reaches the structure.
add_executable(step_cell_test tests/workflow/step_cell_test.C)
target_link_libraries(step_cell_test PRIVATE eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil ${XercesC_LIBRARIES})
add_test(NAME step_cell COMMAND step_cell_test ${CMAKE_SOURCE_DIR})
set_tests_properties(step_cell PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")
# tests/beads (#1202): beads in the data model and chemsys.mvm; the stored
# examples are written without a word about beads.
add_executable(beads_data_test tests/beads/beads_data_test.C)
target_link_libraries(beads_data_test PRIVATE eccetdat ecceutil)
file(GLOB_RECURSE _stored_mvm ${CMAKE_SOURCE_DIR}/data/client/examples/*/chemsys.mvm)
add_test(NAME beads_data COMMAND beads_data_test ${_stored_mvm})
set_tests_properties(beads_data PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=beads;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/beads-home")
add_executable(counterpoise_test tests/tdat/counterpoise_test.C)
target_link_libraries(counterpoise_test PRIVATE eccetdat ecceutil)
add_test(NAME counterpoise COMMAND counterpoise_test)
add_executable(mvm_precision_test tests/tdat/mvm_precision_test.C)
target_link_libraries(mvm_precision_test PRIVATE eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil ${XercesC_LIBRARIES})
add_dependencies(mvm_precision_test cleansym genmol genmollat cleansym_cpp genmol_cpp genmollat_cpp)
add_test(NAME mvm_precision COMMAND mvm_precision_test)
# SymmetryOps finds its helpers as $ECCE_HOME/bin/<name> (resolved at static
# initialisation), so the test gets an ECCE_HOME of its own: bin/ links to
# this build's helpers, data/ to the source tree's. Windows keeps the source
# tree: ecceBinCommand falls back to the .exe beside the test there, and
# symlinks need privileges.
if(WIN32)
  set(_mvmp_home ${CMAKE_SOURCE_DIR})
else()
  set(_mvmp_home ${CMAKE_BINARY_DIR}/mvmprecision-ecce)
  file(MAKE_DIRECTORY ${_mvmp_home}/bin)
  file(CREATE_LINK ${CMAKE_SOURCE_DIR}/data ${_mvmp_home}/data SYMBOLIC)
  foreach(_h cleansym genmol genmollat cleansym_cpp genmol_cpp genmollat_cpp)
    file(CREATE_LINK ${CMAKE_BINARY_DIR}/${_h} ${_mvmp_home}/bin/${_h} SYMBOLIC)
  endforeach()
endif()
set_tests_properties(mvm_precision PROPERTIES
  ENVIRONMENT "ECCE_HOME=${_mvmp_home};ECCE_REALUSER=mvmprecision;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/mvmprecision-home")
# tests/pointgroup (#1541): only the symmetry-unique part of a molecule is
# expanded; a whole one gets no atoms wherever it lies.
add_executable(expansion_test tests/pointgroup/expansion_test.C)
target_link_libraries(expansion_test PRIVATE eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil ${XercesC_LIBRARIES})
add_dependencies(expansion_test autosym autosym_cpp getfrag getfrag_cpp genmol genmol_cpp)
if(WIN32)
  set(_expansion_home ${CMAKE_SOURCE_DIR})
else()
  set(_expansion_home ${CMAKE_BINARY_DIR}/expansion-ecce)
  file(MAKE_DIRECTORY ${_expansion_home}/bin)
  file(CREATE_LINK ${CMAKE_SOURCE_DIR}/data ${_expansion_home}/data SYMBOLIC)
  foreach(_h autosym autosym_cpp getfrag getfrag_cpp genmol genmol_cpp)
    file(CREATE_LINK ${CMAKE_BINARY_DIR}/${_h} ${_expansion_home}/bin/${_h} SYMBOLIC)
  endforeach()
endif()
add_test(NAME pointgroup_expansion COMMAND expansion_test)
set_tests_properties(pointgroup_expansion PROPERTIES TIMEOUT 60
  ENVIRONMENT "ECCE_HOME=${_expansion_home};ECCE_REALUSER=expansion;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/expansion-home")
# The same through the Fortran helpers, still selectable (#1458).
add_test(NAME mvm_precision_fortran COMMAND mvm_precision_test)
set_tests_properties(mvm_precision_fortran PROPERTIES
  ENVIRONMENT "ECCE_CXX_SYMMETRY=0;ECCE_HOME=${_mvmp_home};ECCE_REALUSER=mvmprecision;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/mvmprecision-fortran-home")
add_test(NAME counterpoise_orca
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/tdat/counterpoise_orca_test.py
          $<TARGET_FILE:counterpoise_test>)
set_tests_properties(counterpoise counterpoise_orca PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=counterpoise;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/counterpoise-home")
set_tests_properties(counterpoise_orca PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 2000)
add_test(NAME dummy_atoms_decks
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/dummy_atoms/run_tests.py)

# tests/layerstack (#357): layer builder geometry, wx-free.
add_executable(layer_stack_test tests/layerstack/layer_stack_test.C)
target_link_libraries(layer_stack_test PRIVATE eccetdat ecceutil)
add_test(NAME layer_stack COMMAND layer_stack_test)

# tests/siteops (#699): sites by label and distance, spreading, voids; and
# the site labels of a crystal through a saved structure.
add_executable(site_ops_test tests/siteops/site_ops_test.C)
target_link_libraries(site_ops_test PRIVATE eccetdat ecceutil)
add_test(NAME site_ops COMMAND site_ops_test)
add_executable(crystal_system_test tests/crystalsystem/crystal_system_test.C)
target_link_libraries(crystal_system_test PRIVATE eccetdat ecceutil)
add_test(NAME crystal_system COMMAND crystal_system_test)
# tests/primitivecell (#1523): the smallest cell of a crystal; and that the
# band paths of the plane-wave codes know the cells it makes.
add_executable(primitive_cell_test tests/primitivecell/primitive_cell_test.C)
target_link_libraries(primitive_cell_test PRIVATE eccetdat ecceutil)
add_test(NAME primitive_cell COMMAND primitive_cell_test)
add_test(NAME primitive_cell_bandpath COMMAND ${PYTHON3_EXECUTABLE}
  ${CMAKE_SOURCE_DIR}/tests/primitivecell/bandpath_test.py $<TARGET_FILE:primitive_cell_test>)
add_executable(site_label_test tests/siteops/site_label_test.C)
target_include_directories(site_label_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(site_label_test PRIVATE eccetdat ecceutil)
add_test(NAME site_labels COMMAND site_label_test)
set_tests_properties(site_labels PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=sitelabels;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/sitelabels-home")

# tests/polymer (#694): polymer crystals from a repeat unit, wx-free.  A
# space-group name goes through genmollat, found on PATH.
add_executable(polymer_crystal_test tests/polymer/polymer_crystal_test.C)
target_link_libraries(polymer_crystal_test PRIVATE eccetdat ecceutil)
add_dependencies(polymer_crystal_test genmollat genmollat_cpp)
add_test(NAME polymer_crystal
  COMMAND polymer_crystal_test ${CMAKE_SOURCE_DIR}/data/client/polymers)
set_tests_properties(polymer_crystal PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=polymer;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/polymer-home"
  ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}")

# The same from backbone torsions: closing the chain, and packing it.
add_executable(polymer_chain_test tests/polymer/polymer_chain_test.C)
target_link_libraries(polymer_chain_test PRIVATE eccetdat ecceutil)
add_test(NAME polymer_chain COMMAND polymer_chain_test)
set_tests_properties(polymer_chain PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=polymer;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/polymer-home")

# Rotamers of small end groups (#643), wx-free.
add_executable(rotamers_test tests/rotamers/rotamers_test.C)
target_link_libraries(rotamers_test PRIVATE eccetdat ecceutil)
add_test(NAME rotamers COMMAND rotamers_test)
add_executable(watershell_test tests/rotamers/watershell_test.C)
target_link_libraries(watershell_test PRIVATE eccetdat ecceutil)
add_test(NAME watershell COMMAND watershell_test)
add_executable(ionstarts_test tests/rotamers/ionstarts_test.C)
target_link_libraries(ionstarts_test PRIVATE eccetdat ecceutil)
add_test(NAME ionstarts COMMAND ionstarts_test)
# tests/solvate (#1118): solvent placement for the Builder's Solvate, wx-free.
add_executable(solvate_test tests/solvate/solvate_test.C)
target_link_libraries(solvate_test PRIVATE eccetdat ecceutil)
add_executable(solvate_cli tests/solvate/solvate_cli.C)
target_link_libraries(solvate_cli PRIVATE eccetdat ecceutil)
add_test(NAME solvate COMMAND solvate_test ${CMAKE_SOURCE_DIR})
set_tests_properties(solvate PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=solvate;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/solvate-home")

# tests/dock (#1335): receptor/ligand split against the golden corpus, wx-free.
add_executable(dock_split_test tests/dock/dock_split_test.C)
target_link_libraries(dock_split_test PRIVATE eccedock ecceutil)
add_test(NAME dock_split COMMAND dock_split_test ${CMAKE_SOURCE_DIR})
set_tests_properties(dock_split PROPERTIES SKIP_RETURN_CODE 77
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=docksplit;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/docksplit-home")
# The Poses panel splits poses with the stored input's residues, as the job did (#1337).
add_executable(dock_pose_split_test tests/dock/dock_pose_split_test.C)
target_link_libraries(dock_pose_split_test PRIVATE eccedock ecceutil)
add_test(NAME dock_pose_split COMMAND dock_pose_split_test ${CMAKE_SOURCE_DIR})
add_executable(dock_contacts_addh_test tests/dock/dock_contacts_addh_test.C)
target_link_libraries(dock_contacts_addh_test PRIVATE eccedock eccetdat ecceutil)
add_test(NAME dock_contacts_addh COMMAND dock_contacts_addh_test ${CMAKE_SOURCE_DIR})
# The contact code reaches into ecceutil, which aborts without ECCE_HOME; the
# scratch home keeps the run out of the real one.  No SKIP_RETURN_CODE: the
# fixture is in the repository, so a run that cannot start is a failure.
set_tests_properties(dock_contacts_addh PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=dockaddh;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/dock-addh-home")
add_executable(dock_setup_test tests/dock/dock_setup_test.C)
target_link_libraries(dock_setup_test PRIVATE eccedock eccetdat ecceutil)
add_test(NAME dock_setup COMMAND dock_setup_test ${CMAKE_SOURCE_DIR})
set_tests_properties(dock_setup PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=docksetup;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/dock-setup-home")
# The per-pose steps of opening a docking run's poses, at protein size (#1293).
add_executable(dock_pose_open_test tests/dock/dock_pose_open_test.C)
target_link_libraries(dock_pose_open_test PRIVATE eccedock eccetdat ecceutil)
add_test(NAME dock_pose_open COMMAND dock_pose_open_test ${CMAKE_SOURCE_DIR})
set_tests_properties(dock_pose_open PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=dockopen;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/dock-open-home")
add_executable(dock_saltbridge_test tests/dock/dock_saltbridge_test.C)
target_link_libraries(dock_saltbridge_test PRIVATE eccedock eccetdat ecceutil)
add_test(NAME dock_saltbridge COMMAND dock_saltbridge_test ${CMAKE_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(dock_saltbridge PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=docksalt;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/docksalt-home")
add_executable(dock_saltbridge_valence_test tests/dock/dock_saltbridge_valence_test.C)
target_link_libraries(dock_saltbridge_valence_test PRIVATE eccedock eccetdat ecceutil)
add_test(NAME dock_saltbridge_valence COMMAND dock_saltbridge_valence_test)
set_tests_properties(dock_saltbridge_valence PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=dockvalence;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/dockvalence-home")

# Ring interactions and halogen bonds (#1369).
add_executable(dock_pistack_test tests/dock/dock_pistack_test.C)
target_link_libraries(dock_pistack_test PRIVATE eccedock eccetdat ecceutil)
add_test(NAME dock_pistack COMMAND dock_pistack_test)
set_tests_properties(dock_pistack PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=dockpistack;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/dockpistack-home")

# Structure-file readers and the Open Babel bridge (#1343).  The oracle and
# bridge tests skip (77) where obabel is absent; the native one never does.
add_executable(dockread_dump tests/dock/dockread_dump.C)
target_link_libraries(dockread_dump PRIVATE eccedock ecceutil)
foreach(_m native oracle bridge geometry orders)
  add_test(NAME structure_formats_${_m} COMMAND ${PYTHON3_EXECUTABLE}
    ${CMAKE_SOURCE_DIR}/tests/dock/structure_formats.py ${_m}
    $<TARGET_FILE:dockread_dump> ${CMAKE_SOURCE_DIR}/tests/dock/formats)
endforeach()
# An MVM model read into a fragment that already holds atoms keeps every
# atom's own residue, name and mass (#1320 review).
add_executable(mvm_append_test tests/tdat/mvm_append_test.C)
target_link_libraries(mvm_append_test PRIVATE eccetdat ecceutil)
add_test(NAME mvm_append COMMAND mvm_append_test)
set_tests_properties(mvm_append PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR}")
add_executable(structure_fragment_test tests/dock/structure_fragment_test.C)
target_link_libraries(structure_fragment_test PRIVATE eccetdat ecceutil)
add_test(NAME structure_fragment COMMAND structure_fragment_test
  ${CMAKE_SOURCE_DIR}/tests/dock/formats)
set_tests_properties(structure_fragment PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR}")
add_test(NAME structure_formats_fragment COMMAND ${PYTHON3_EXECUTABLE}
  ${CMAKE_SOURCE_DIR}/tests/dock/structure_formats.py fragment
  $<TARGET_FILE:structure_fragment_test> ${CMAKE_SOURCE_DIR}/tests/dock/formats)
set_tests_properties(structure_formats_fragment PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR}")
set_tests_properties(structure_formats_oracle structure_formats_bridge
  structure_formats_fragment PROPERTIES SKIP_RETURN_CODE 77)

# tests/metal_bonds (#325): Metal bonds need no nubs.
add_executable(metal_bond_test tests/metal_bonds/metal_bond_test.C)
target_link_libraries(metal_bond_test PRIVATE eccetdat ecceutil)
add_test(NAME metal_bonds COMMAND metal_bond_test)
add_executable(metal_clean_test tests/metal_bonds/metal_clean_test.C)
target_link_libraries(metal_clean_test PRIVATE eccetdat ecceutil)
add_test(NAME metal_clean COMMAND metal_clean_test)
# #305: crowded complexes; an argument sets the number of starts per complex.
add_executable(crowded_clean_test tests/metal_bonds/crowded_clean_test.C)
target_link_libraries(crowded_clean_test PRIVATE eccetdat ecceutil)
add_test(NAME crowded_clean COMMAND crowded_clean_test)
# #1616: Clean on complexes read from an MVM file without bond records.
add_executable(clean_metal_table_test tests/metal_bonds/clean_metal_table_test.C)
target_link_libraries(clean_metal_table_test PRIVATE eccetdat ecceutil)
add_test(NAME clean_metal_table COMMAND clean_metal_table_test)
set_tests_properties(metal_clean crowded_clean clean_metal_table PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")
set_tests_properties(metal_bonds PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")

# #297: which NWChem module each MP2/CC theory is written for (decks only;
# add --run to compare real nwchem energies).
add_test(NAME nwchem_cc_decks
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/nwchem_cc/run_tests.py)

# #329: Quantum ESPRESSO molecular dynamics, DFT+U and dispersion: decks
# always, real pw.x runs when pw.x and the SSSP library are installed.
add_test(NAME qe_features
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/qe_features/run_tests.py)
set_tests_properties(qe_features PROPERTIES SKIP_RETURN_CODE 77)

# #329: CP2K decks (generator, input checker, cp2k --check) and, with
# cp2k.psmp installed, a silicon energy and a NiO+U optimisation run for real.
add_test(NAME cp2k_features
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/cp2k_features/run_tests.py)
set_tests_properties(cp2k_features PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 1800)

# tests/spectrum -- the wx-free IR/Raman spectrum model (#214): ticks, axis
# reversal and zoom, broadening, sticks.
add_executable(vibspectrum_test tests/spectrum/vibspectrum_test.C)
target_link_libraries(vibspectrum_test PRIVATE eccetdat ecceutil)
add_test(NAME vibspectrum COMMAND vibspectrum_test)
# Writes the JCAMP-DX export of a model spectrum for tests/spectrum/jcamp_tests.py (#986).
add_executable(jcamp_export_test tests/spectrum/jcamp_export_test.C)
target_link_libraries(jcamp_export_test PRIVATE eccetdat ecceutil)
# The same model as an excited-state (UV-vis) spectrum (#383).
add_executable(uvvis_test tests/spectrum/uvvis_test.C)
target_link_libraries(uvvis_test PRIVATE eccetdat ecceutil)
add_test(NAME uvvis COMMAND uvvis_test)

add_executable(nmr_spectrum_test tests/spectrum/nmr_spectrum_test.C)
target_link_libraries(nmr_spectrum_test PRIVATE eccetdat ecceutil)
add_test(NAME nmr_spectrum COMMAND nmr_spectrum_test)


# tests/atommap -- atom mapping and alignment of reactant/product/guess (#419)
add_executable(atommap_cli tests/atommap/atommap_cli.C)
target_link_libraries(atommap_cli PRIVATE eccetdat ecceutil)
# Band structure plot (#1188): zero of energy, gap in words, path labels.
add_executable(bandplot_test tests/bands/bandplot_test.C)
target_link_libraries(bandplot_test PRIVATE ecceutil ${XercesC_LIBRARIES})
add_test(NAME bandplot COMMAND bandplot_test
         ${CMAKE_SOURCE_DIR}/tests/pw/ecce_golden/si-bands.epwout)
# NWChem's own .prp and .pmf files (#869). The .prp is from a run, the .pmf
# files are made from the columns the old plot script read.
add_executable(nwchem_md_files_test tests/mdanalysis/nwchem_md_files_test.C)
target_link_libraries(nwchem_md_files_test PRIVATE ecceutil ${XercesC_LIBRARIES})
add_test(NAME nwchem_md_files COMMAND nwchem_md_files_test
  ${CMAKE_SOURCE_DIR}/tests/parsers/fixtures/nwchem ${CMAKE_BINARY_DIR})
add_executable(mdanalysis_test tests/mdanalysis/mdanalysis_test.C)

target_link_libraries(mdanalysis_test PRIVATE ecceutil ${XercesC_LIBRARIES})
add_test(NAME mdanalysis COMMAND mdanalysis_test ${CMAKE_BINARY_DIR}
  ${CMAKE_SOURCE_DIR}/tests/apps/fixtures/umbrella-nacl/pull/traj.xtc)
# #1146: the energy file of a run against gmx energy's stored numbers, and gmx where installed.
add_test(NAME mdanalysis_energy
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/mdanalysis/energy_test.py $<TARGET_FILE:mdanalysis>)
set_tests_properties(mdanalysis_energy PROPERTIES TIMEOUT 300)
add_test(NAME mdanalysis_gmx_oracle
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/mdanalysis/gmx_oracle.py $<TARGET_FILE:mdanalysis>)
set_tests_properties(mdanalysis_gmx_oracle PROPERTIES SKIP_RETURN_CODE 77)
# #822: ecce-gmxanalysis rmsf against gmx rmsf on frames of the decane example.
add_test(NAME gmxanalysis_rmsf_oracle
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/mdanalysis/rmsf_oracle.py $<TARGET_FILE:mdanalysis>)
set_tests_properties(gmxanalysis_rmsf_oracle PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
# #822: ecce-gmxanalysis hbond against gmx hbond on frames of the water example.
add_test(NAME gmxanalysis_hbond_oracle
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/mdanalysis/hbond_oracle.py $<TARGET_FILE:mdanalysis>)
set_tests_properties(gmxanalysis_hbond_oracle PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
# #1484: ecce-gmxanalysis rdf and density, by mdanalysis, against gmx rdf and gmx density.
add_test(NAME gmxanalysis_rdf_density_oracle
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/mdanalysis/rdf_density_oracle.py $<TARGET_FILE:mdanalysis>)
set_tests_properties(gmxanalysis_rdf_density_oracle PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
# #483: residence time in the first shell against a numpy script, on the stored NaCl run.
add_test(NAME gmxanalysis_residence_oracle
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/mdanalysis/residence_oracle.py $<TARGET_FILE:mdanalysis>)
set_tests_properties(gmxanalysis_residence_oracle PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
# #484: ionic conductivity against a numpy script, on the stored NaCl run and a synthetic one.
add_test(NAME gmxanalysis_conductivity_oracle
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/mdanalysis/conductivity_oracle.py $<TARGET_FILE:mdanalysis>)
set_tests_properties(gmxanalysis_conductivity_oracle PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
# #1484: viscosity against numpy and an exact integral, and from a LAMMPS table.
add_test(NAME gmxanalysis_viscosity_oracle
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/mdanalysis/viscosity_oracle.py $<TARGET_FILE:mdanalysis>)
set_tests_properties(gmxanalysis_viscosity_oracle PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
add_test(NAME gmxanalysis_conductivity_charges
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/mdanalysis/conductivity_charges_test.py)
set_tests_properties(gmxanalysis_conductivity_charges PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
add_test(NAME gmxanalysis_rmsd_oracle
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/mdanalysis/rmsd_oracle.py $<TARGET_FILE:mdanalysis>)
set_tests_properties(gmxanalysis_rmsd_oracle PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
# #1146: a protein of several chains, followed through the box, without gmx on the PATH.
add_test(NAME gmxanalysis_whole_oracle
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/mdanalysis/whole_oracle.py $<TARGET_FILE:mdanalysis>)
set_tests_properties(gmxanalysis_whole_oracle PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
# #1208: Rg and end-to-end distance of chains, for GROMACS, ECCE-MD and LAMMPS runs.
add_test(NAME gmxanalysis_chains
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/mdanalysis/chains_test.py $<TARGET_FILE:mdanalysis>)
set_tests_properties(gmxanalysis_chains PROPERTIES TIMEOUT 300)
add_executable(pull_analysis_test tests/pull/pull_analysis_test.C src/apps/builder/PullAnalysis.C)
target_include_directories(pull_analysis_test PRIVATE ${CMAKE_SOURCE_DIR}/src/apps/builder)
add_test(NAME pull_analysis COMMAND pull_analysis_test)
add_executable(reaction_energies_test tests/rxnenergies/reaction_energies_test.C)
target_link_libraries(reaction_energies_test PRIVATE eccetdat ecceutil)
add_test(NAME reaction_energies COMMAND reaction_energies_test)
add_executable(energy_unit_choice_test tests/units/energy_unit_choice_test.C)
add_test(NAME energy_unit_choice COMMAND energy_unit_choice_test)

add_executable(atommap_test tests/atommap/atommap_test.C)
target_link_libraries(atommap_test PRIVATE eccetdat ecceutil)
add_test(NAME atommap COMMAND atommap_test ${CMAKE_SOURCE_DIR})
# Fragment links TChartOfNuclides, whose file-static TPerTab reads $ECCE_HOME before main
set_tests_properties(atommap PROPERTIES ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR}")
# Numbers on the bonds (#576)
add_executable(bondnumbers_test tests/bondnumbers/bondnumbers_test.C)
target_include_directories(bondnumbers_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME bondnumbers COMMAND bondnumbers_test)
set_tests_properties(bondnumbers PROPERTIES TIMEOUT 30)

# Construction labels of the model MO diagram (#458)
add_executable(modellabels_test tests/modellabels/modellabels_test.C)
target_include_directories(modellabels_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(modellabels_test PRIVATE eccetdat ecceutil ${XercesC_LIBRARIES})
add_test(NAME modellabels COMMAND modellabels_test ${CMAKE_SOURCE_DIR})
set_tests_properties(modellabels PROPERTIES ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR}")
# Tools > Compare Energies (#573): the wx-free analysis
add_executable(compare_energies_test tests/compareenergies/compare_energies_test.C
  src/apps/organizer/CompareEnergies.C)
target_include_directories(compare_energies_test PRIVATE ${CMAKE_SOURCE_DIR}/src/apps/organizer ${XercesC_INCLUDE_DIRS})
target_link_libraries(compare_energies_test PRIVATE eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil ${XercesC_LIBRARIES})
add_test(NAME compare_energies COMMAND compare_energies_test)
# Duplicate with Final Geometry after a search from two ends (header only)
add_executable(runtype_after_ts_test tests/apps/runtype_after_ts_test.C)
add_test(NAME runtype_after_ts COMMAND runtype_after_ts_test)
add_executable(compare_forces_test tests/compareenergies/compare_forces_test.C)
target_link_libraries(compare_forces_test PRIVATE eccetdat ecceutil)
add_test(NAME compare_forces COMMAND compare_forces_test)

# Thermochemistry recomputed from stored frequencies (#692): ORCA and hand oracles.
add_executable(thermo_test tests/thermo/thermo_test.C
  src/tdat/thermo/ThermoChem.C)
target_link_libraries(thermo_test PRIVATE ecceutil)
add_test(NAME thermo COMMAND thermo_test)
add_test(NAME thermo_ecceqm_sigma COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/thermo/ecceqm_sigma_test.py)
# gatherThermoInput reads real stored calculations through FileEDSI (#692):
# the mass, rotational constants, linear flag and symmetry number come from
# the stored geometry and point group, never from the test.
add_executable(thermo_gather_test tests/thermo/thermo_gather_test.C
  src/apps/thermo/ThermoGather.C src/tdat/thermo/ThermoChem.C)
target_include_directories(thermo_gather_test PRIVATE
  ${CMAKE_SOURCE_DIR}/src/apps/thermo ${XercesC_INCLUDE_DIRS})
target_link_libraries(thermo_gather_test PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil ${XercesC_LIBRARIES})
add_test(NAME thermo_gather COMMAND thermo_gather_test ${CMAKE_SOURCE_DIR})
set_tests_properties(thermo_gather PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=thermo;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/thermo-gather-home")
# Recipes (#710): parser, rules and the key-data numbers (no wx)
add_executable(recipe_test tests/recipes/recipe_test.C
  src/apps/organizer/Recipe.C src/apps/organizer/KeyData.C
  src/apps/organizer/CompareEnergies.C src/apps/organizer/CompareEnergiesGather.C)
target_include_directories(recipe_test PRIVATE ${CMAKE_SOURCE_DIR}/src/apps/organizer ${XercesC_INCLUDE_DIRS})
target_link_libraries(recipe_test PRIVATE eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil ${XercesC_LIBRARIES})
add_test(NAME recipes COMMAND recipe_test ${CMAKE_SOURCE_DIR})
set_tests_properties(recipes PROPERTIES ENVIRONMENT
  "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSERHOME=${CMAKE_BINARY_DIR};HOME=${CMAKE_BINARY_DIR}")

# tests/tspath -- straight-path check for TS searches (#468)
add_executable(tspath_test tests/tspath/tspath_test.C)
target_link_libraries(tspath_test PRIVATE eccetdat ecceutil)
add_test(NAME tspath COMMAND tspath_test)

# ECCE-QM solvent / run type warning text (CalcEd notes and pre-launch)
add_executable(qmsolvent_test tests/tspath/qmsolvent_test.C)
target_include_directories(qmsolvent_test PRIVATE include)
add_test(NAME qmsolvent COMMAND qmsolvent_test)

# tests/bondorder -- Clean's bond-order bookkeeping rule (#439)
add_executable(bondorder_test tests/bondorder/bondorder_test.C)
target_link_libraries(bondorder_test PRIVATE eccetdat ecceutil)
add_test(NAME bondorder COMMAND bondorder_test)

# tests/bonddipoles -- bond dipoles from atomic charges (#849)
add_executable(bonddipoles_test tests/bonddipoles/bonddipoles_test.C)
target_link_libraries(bonddipoles_test PRIVATE eccetdat ecceutil)
add_test(NAME bonddipoles COMMAND bonddipoles_test)

# tests/covalentradii -- Fragment::covalentRadii() (#1333)
add_executable(covalentradii_test tests/covalentradii/covalentradii_test.C)
target_link_libraries(covalentradii_test PRIVATE eccetdat ecceutil)
add_test(NAME covalentradii COMMAND covalentradii_test)
set_tests_properties(covalentradii PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR}")

# tests/openbonds -- Fragment::openBondsText names the open bonds (#1443)
add_executable(openbonds_test tests/openbonds/openbonds_test.C)
target_link_libraries(openbonds_test PRIVATE eccetdat ecceutil)
add_test(NAME openbonds COMMAND openbonds_test)
set_tests_properties(openbonds PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR}")

# tests/vibanalysis -- mode symmetry and description (#367): real code output
# through the real parsers, against textbook assignments.
add_executable(vibanalysis_cli tests/vibanalysis/vibanalysis_cli.C)
target_link_libraries(vibanalysis_cli PRIVATE eccetdat ecceutil)
add_test(NAME vibanalysis
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/vibanalysis/run_tests.py
          --cli $<TARGET_FILE:vibanalysis_cli> --build ${CMAKE_BINARY_DIR})
set_tests_properties(vibanalysis PROPERTIES SKIP_RETURN_CODE 77)
# tests/modecomp -- mode composition of N-methylacetamide vs the amide
# assignments (#486).
add_test(NAME modecomp
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/modecomp/run_tests.py
          --cli $<TARGET_FILE:vibanalysis_cli>)
set_tests_properties(modecomp PROPERTIES SKIP_RETURN_CODE 77)
#  The potential energy distribution from the Hessian (#486).
add_test(NAME modecomp_ped
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/modecomp/ped_test.py
          --cli $<TARGET_FILE:vibanalysis_cli>)
# The canvas painted onto a bitmap (tools/spectrum/render) from the numbers
# the codes printed; needs wx, g++ and xvfb-run, SKIPs without them.
find_program(PYTHON3_FOR_SPECTRUM NAMES python3)
if(PYTHON3_FOR_SPECTRUM)
  add_test(NAME spectrum_canvas
           COMMAND ${PYTHON3_FOR_SPECTRUM}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/spectrum/run_tests.py
                   $<TARGET_FILE:spectrum-render>)
  set_tests_properties(spectrum_canvas PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
endif()

# tests/gridview -- Ctrl/Shift+click selection in WxGridView (#290); needs a
# display, so ctest runs it under xvfb-run.
add_executable(gridview_select_test
               tests/gridview/gridview_select_test.C)
target_compile_definitions(gridview_select_test PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(gridview_select_test PRIVATE
                           ${wxWidgets_INCLUDE_DIRS} ${XercesC_INCLUDE_DIRS})
target_link_libraries(gridview_select_test PRIVATE eccewxgui
  ${wxWidgets_LIBRARIES} eccedsi eccedav eccecipc eccefaces eccexml eccetdat
  ecceutil ${XercesC_LIBRARIES})
find_program(XVFB_RUN_FOR_GRIDVIEW NAMES xvfb-run)
if(XVFB_RUN_FOR_GRIDVIEW)
  add_test(NAME gridview-select
           COMMAND ${XVFB_RUN_FOR_GRIDVIEW} -a -s "-screen 0 1280x1024x24 -noreset"
                   $<TARGET_FILE:gridview_select_test>)
  set_tests_properties(gridview-select PROPERTIES ENVIRONMENT
    "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}")
endif()

# tests/windowplace -- a frame that grows when it is mapped stays on the
# display (#1324); its own 1024x768 screen, without a window manager.
add_executable(window_place_test tests/windowplace/window_place_test.C)
target_compile_definitions(window_place_test PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(window_place_test PRIVATE
                           ${wxWidgets_INCLUDE_DIRS} ${XercesC_INCLUDE_DIRS})
target_link_libraries(window_place_test PRIVATE eccewxgui
  ${wxWidgets_LIBRARIES} eccedsi eccedav eccecipc eccefaces eccexml eccetdat
  ecceutil ${XercesC_LIBRARIES})
if(GTK3_FOUND)
  target_include_directories(window_place_test PRIVATE ${GTK3_INCLUDE_DIRS})
  target_link_libraries(window_place_test PRIVATE ${GTK3_LIBRARIES})
endif()
if(XVFB_RUN_FOR_GRIDVIEW)
  add_test(NAME window-place
           COMMAND ${XVFB_RUN_FOR_GRIDVIEW} -a -s "-screen 0 1024x768x24 -noreset"
                   $<TARGET_FILE:window_place_test>)
  # GDK_BACKEND: under a Wayland session GTK would open on the real desktop.
  set_tests_properties(window-place PROPERTIES TIMEOUT 120 ENVIRONMENT
    "GDK_BACKEND=x11;GDK_SCALE=1;ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}")
endif()

# tests/plots -- XYPlotCanvas never zooms outside its data range (#495);
# needs a display, so ctest runs it under xvfb-run.
add_executable(xyplot_clamp_test tests/plots/xyplot_clamp_test.C)
target_compile_definitions(xyplot_clamp_test PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(xyplot_clamp_test PRIVATE
  ${wxWidgets_INCLUDE_DIRS} ${CMAKE_SOURCE_DIR}/src/apps/builder)
target_link_libraries(xyplot_clamp_test PRIVATE eccewxgui ${wxWidgets_LIBRARIES}
  eccetdat ecceutil)
if(XVFB_RUN_FOR_GRIDVIEW)
  add_test(NAME xyplot-clamp
           COMMAND ${XVFB_RUN_FOR_GRIDVIEW} -a -s "-screen 0 1280x1024x24 -noreset"
                   $<TARGET_FILE:xyplot_clamp_test>)
endif()

# tests/units -- the Thermodynamics panel stores its limits in kJ/mol
# whatever unit family the field shows; needs a display.
add_executable(thermo_panel_units_test tests/units/thermo_panel_units_test.C)
target_compile_definitions(thermo_panel_units_test PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(thermo_panel_units_test PRIVATE ${wxWidgets_INCLUDE_DIRS})
target_link_libraries(thermo_panel_units_test PRIVATE ${ECCE_MDED_LINK}
  ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES})
if(XVFB_RUN_FOR_GRIDVIEW)
  add_test(NAME thermo_panel_units
           COMMAND ${XVFB_RUN_FOR_GRIDVIEW} -a -s "-screen 0 1280x1024x24 -noreset"
                   $<TARGET_FILE:thermo_panel_units_test>)
  set_tests_properties(thermo_panel_units PROPERTIES ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR}")
endif()

# tests/units -- a value from another unit family (MD Prepare's box defaults
# in Angstrom) lands in the family the field shows; needs a display.
add_executable(text_unit_default_test tests/units/text_unit_default_test.C)
target_compile_definitions(text_unit_default_test PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(text_unit_default_test PRIVATE ${wxWidgets_INCLUDE_DIRS})
target_link_libraries(text_unit_default_test PRIVATE eccewxgui ${wxWidgets_LIBRARIES}
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES})
if(XVFB_RUN_FOR_GRIDVIEW)
  add_test(NAME text_unit_default
           COMMAND ${XVFB_RUN_FOR_GRIDVIEW} -a -s "-screen 0 1280x1024x24 -noreset"
                   $<TARGET_FILE:text_unit_default_test>)
  set_tests_properties(text_unit_default PROPERTIES ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR}")
endif()

# tests/queues -- the window that asks for user name, project and run
# directory after Load Configuration... (#1286).
add_executable(personal_settings_dialog_test tests/queues/personal_settings_dialog_test.C)
target_compile_definitions(personal_settings_dialog_test PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(personal_settings_dialog_test PRIVATE ${wxWidgets_INCLUDE_DIRS})
target_link_libraries(personal_settings_dialog_test PRIVATE eccewxgui ${wxWidgets_LIBRARIES}
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES})
if(XVFB_RUN_FOR_GRIDVIEW)
  add_test(NAME personal-settings-dialog
           COMMAND ${XVFB_RUN_FOR_GRIDVIEW} -a -s "-screen 0 1366x768x24 -noreset"
                   $<TARGET_FILE:personal_settings_dialog_test>)
  set_tests_properties(personal-settings-dialog PROPERTIES TIMEOUT 120 ENVIRONMENT
    "GDK_BACKEND=x11;GDK_SCALE=1;ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}")
endif()

# The window before Load Configuration... writes anything (#1286).
add_executable(configuration_review_dialog_test tests/queues/configuration_review_dialog_test.C)
target_compile_definitions(configuration_review_dialog_test PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(configuration_review_dialog_test PRIVATE ${wxWidgets_INCLUDE_DIRS})
target_link_libraries(configuration_review_dialog_test PRIVATE eccewxgui ${wxWidgets_LIBRARIES}
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
  ${XercesC_LIBRARIES})
if(XVFB_RUN_FOR_GRIDVIEW)
  add_test(NAME configuration-review-dialog
           COMMAND ${XVFB_RUN_FOR_GRIDVIEW} -a -s "-screen 0 1366x768x24 -noreset"
                   $<TARGET_FILE:configuration_review_dialog_test>)
  set_tests_properties(configuration-review-dialog PROPERTIES TIMEOUT 120 ENVIRONMENT
    "GDK_BACKEND=x11;GDK_SCALE=1;ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}")
endif()

# tests/apps -- the Organizer's start feedback when the tool's up notice comes
# while the status line is drawn, and for repeated requests (#528).
add_executable(tool_startup_unit tests/apps/tool_startup_unit.C
  src/apps/organizer/ToolStartup.C)
target_compile_definitions(tool_startup_unit PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(tool_startup_unit PRIVATE ${wxWidgets_INCLUDE_DIRS}
  ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src/apps/organizer)
target_link_libraries(tool_startup_unit PRIVATE ${wxWidgets_LIBRARIES})
if(XVFB_RUN_FOR_GRIDVIEW)
  add_test(NAME tool-startup
           COMMAND ${XVFB_RUN_FOR_GRIDVIEW} -a -s "-screen 0 1280x1024x24 -noreset"
                   $<TARGET_FILE:tool_startup_unit>)
  set_tests_properties(tool-startup PROPERTIES TIMEOUT 180 SKIP_RETURN_CODE 77
    ENVIRONMENT "GDK_BACKEND=x11")
endif()

# tests/apps -- messages wait while a context menu is open, and a closed
# tool's waiting messages go with it (#1239, #1122).
add_test(NAME popup_calls COMMAND ${PYTHON3_EXECUTABLE}
  ${CMAKE_SOURCE_DIR}/tests/apps/popup_calls_test.py)
if(GTK3_FOUND)
add_executable(popup_messages_test tests/apps/popup_messages_test.C)
target_compile_definitions(popup_messages_test PRIVATE ${wxWidgets_DEFINITIONS})
target_include_directories(popup_messages_test PRIVATE
  ${wxWidgets_INCLUDE_DIRS} ${GTK3_INCLUDE_DIRS} ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(popup_messages_test PRIVATE eccewxgui
  ${wxWidgets_LIBRARIES} eccedsi eccedav eccecipc eccefaces eccexml eccetdat
  ecceutil ${XercesC_LIBRARIES} ${GTK3_LIBRARIES})
if(XVFB_RUN_FOR_GRIDVIEW)
  add_test(NAME popup-messages
           COMMAND ${XVFB_RUN_FOR_GRIDVIEW} -a -s "-screen 0 1280x1024x24 -noreset"
                   $<TARGET_FILE:popup_messages_test>)
  set_tests_properties(popup-messages PROPERTIES TIMEOUT 180
    ENVIRONMENT "GDK_BACKEND=x11;ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}")
endif()
endif()

# The wheel over a field of a scrolling panel scrolls the panel.
if(GTK3_FOUND AND XVFB_RUN_FOR_GRIDVIEW)
  add_executable(wheel_fields_test tests/apps/wheel_fields_test.C
    src/wxgui/ewxClasses/WheelScrolls.C)
  target_compile_definitions(wheel_fields_test PRIVATE ${wxWidgets_DEFINITIONS})
  target_include_directories(wheel_fields_test PRIVATE
    ${wxWidgets_INCLUDE_DIRS} ${GTK3_INCLUDE_DIRS} ${CMAKE_SOURCE_DIR}/include)
  target_link_libraries(wheel_fields_test PRIVATE ${wxWidgets_LIBRARIES} ${GTK3_LIBRARIES})
  add_test(NAME wheel-fields
           COMMAND ${XVFB_RUN_FOR_GRIDVIEW} -a -s "-screen 0 1280x1024x24 -noreset"
                   $<TARGET_FILE:wheel_fields_test>)
  set_tests_properties(wheel-fields PROPERTIES TIMEOUT 60 ENVIRONMENT "GDK_BACKEND=x11")
endif()

# A selected row of a table is readable without the focus.
if(XVFB_RUN_FOR_GRIDVIEW)
  add_executable(grid_selection_test tests/apps/grid_selection_test.C
    src/wxgui/ewxClasses/GridSelection.C)
  target_compile_definitions(grid_selection_test PRIVATE ${wxWidgets_DEFINITIONS})
  target_include_directories(grid_selection_test PRIVATE
    ${wxWidgets_INCLUDE_DIRS} ${CMAKE_SOURCE_DIR}/include)
  target_link_libraries(grid_selection_test PRIVATE ${wxWidgets_LIBRARIES})
  add_test(NAME grid-selection
           COMMAND ${XVFB_RUN_FOR_GRIDVIEW} -a -s "-screen 0 1280x1024x24 -noreset"
                   $<TARGET_FILE:grid_selection_test>)
  set_tests_properties(grid-selection PROPERTIES TIMEOUT 60 ENVIRONMENT "GDK_BACKEND=x11")
endif()

# The Organizer's waits: work that throws, a window that goes (#780).
if(XVFB_RUN_FOR_GRIDVIEW)
  add_executable(wait_window_test tests/apps/wait_window_test.C
    src/apps/organizer/ReconnectSelected.C)
  target_compile_definitions(wait_window_test PRIVATE ${wxWidgets_DEFINITIONS})
  target_include_directories(wait_window_test PRIVATE
    ${wxWidgets_INCLUDE_DIRS} ${XercesC_INCLUDE_DIRS} ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src/apps/organizer)
  target_link_libraries(wait_window_test PRIVATE eccewxgui eccecommxt eccecomm
    eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
    ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES})
  add_test(NAME wait-window
           COMMAND ${XVFB_RUN_FOR_GRIDVIEW} -a -s "-screen 0 1280x1024x24 -noreset"
                   $<TARGET_FILE:wait_window_test>)
  set_tests_properties(wait-window PROPERTIES TIMEOUT 60
    ENVIRONMENT "GDK_BACKEND=x11;ECCE_NO_MESSAGING=1;ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}")
endif()

# Add Server: the folder created is the one that was tested (no network).
if(XVFB_RUN_FOR_GRIDVIEW)
  add_executable(add_server_ssh_test tests/dialogs/add_server_ssh_test.C)
  target_compile_definitions(add_server_ssh_test PRIVATE ${wxWidgets_DEFINITIONS})
  target_include_directories(add_server_ssh_test PRIVATE
    ${wxWidgets_INCLUDE_DIRS} ${CMAKE_SOURCE_DIR}/include)
  target_link_libraries(add_server_ssh_test PRIVATE eccewxgui eccewxplotctrl eccewxthings
    ${wxWidgets_LIBRARIES} eccedsi eccedav eccecipc eccefaces eccexml eccetdat
    ecceutil ${XercesC_LIBRARIES})
  add_test(NAME add_server_ssh
           COMMAND ${XVFB_RUN_FOR_GRIDVIEW} -a -s "-screen 0 1280x1024x24 -noreset"
                   $<TARGET_FILE:add_server_ssh_test>)
  set_tests_properties(add_server_ssh PROPERTIES TIMEOUT 120
    ENVIRONMENT "GDK_BACKEND=x11;ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}")
endif()

# tests/plots -- the MD plots' moving average (#518), without wx.
add_executable(moving_average_test tests/plots/moving_average_test.C)
target_include_directories(moving_average_test PRIVATE
  ${CMAKE_SOURCE_DIR}/src/apps/builder)
add_test(NAME moving-average COMMAND moving_average_test)

# tests/plots -- playback speed and loop order of the scan and IRC panels,
# without wx.
add_executable(playback_loop_test tests/plots/playback_loop_test.C)
target_include_directories(playback_loop_test PRIVATE
  ${CMAKE_SOURCE_DIR}/src/apps/builder)
add_test(NAME playback-loop COMMAND playback_loop_test)

# The joining of IRC steps into one path (#1147), without wx.
add_executable(irc_join_test tests/plots/irc_join_test.C)
target_include_directories(irc_join_test PRIVATE
  ${CMAKE_SOURCE_DIR}/src/apps/builder)
add_test(NAME irc-join COMMAND irc_join_test)

# tests/plots -- the curves of a plotted table (#1177), without wx.
add_executable(table_plot_series_test tests/plots/table_plot_series_test.C)
target_include_directories(table_plot_series_test PRIVATE
  ${CMAKE_SOURCE_DIR}/src/apps/builder)
add_test(NAME table-plot-series COMMAND table_plot_series_test)

# tests/progress -- the job progress snapshot and the Progress box's lines
# (#284), without wx; the monitor's [PROGRESS] handling over a real output.
add_executable(progress_test tests/progress/progress_test.C)
target_link_libraries(progress_test PRIVATE ecceutil)
add_test(NAME progress COMMAND progress_test)
# Reconnect Selected (#601): the eligibility rules, without wx.
add_executable(reconnect_rules_test tests/progress/reconnect_rules_test.C)
target_link_libraries(reconnect_rules_test PRIVATE ecceutil)
add_test(NAME progress_reconnect_rules COMMAND reconnect_rules_test
         ${CMAKE_CURRENT_SOURCE_DIR}/data/client/config/ResourceDescriptor.xml)
if(PYTHON3_FOR_SPECTRUM)
  add_test(NAME progress-monitor
           COMMAND ${PYTHON3_FOR_SPECTRUM}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/progress/monitor_test.py)
  set_tests_properties(progress-monitor PROPERTIES SKIP_RETURN_CODE 77)
  # each code's [PROGRESS] entries over real output of that code
  add_test(NAME progress-codes
           COMMAND ${PYTHON3_FOR_SPECTRUM}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/progress/codes_test.py)
  set_tests_properties(progress-codes PROPERTIES SKIP_RETURN_CODE 77)
  # an import or re-parse store ends instead of parking (#1094)
  add_test(NAME progress-local-parse-ends
           COMMAND ${PYTHON3_FOR_SPECTRUM}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/progress/local_parse_ends_test.py)
  # every registered code that runs jobs has [PROGRESS] entries (#970)
  add_test(NAME progress-registry
           COMMAND ${PYTHON3_FOR_SPECTRUM}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/progress/registry_test.py)
endif()

# tests/session -- the session id and key (#233): shell and C++ derivations
# agree, and both generators make well-formed, distinct ids.
add_executable(session_key_test tests/session/session_key_test.C)
target_link_libraries(session_key_test PRIVATE ecceutil)
add_test(NAME session-key COMMAND session_key_test
         ${CMAKE_SOURCE_DIR}/packaging/gateway/ecce-session-lib.sh)
if(NOT WIN32)   # POSIX-only test programs
add_executable(session_lease_test tests/session/session_lease_test.C)
target_link_libraries(session_lease_test PRIVATE ecceutil)
add_test(NAME session-lease COMMAND session_lease_test
         ${CMAKE_SOURCE_DIR}/packaging/gateway/ecce-session-lib.sh)
endif()
add_test(NAME session-display-gate COMMAND bash
         ${CMAKE_SOURCE_DIR}/tests/session/display_gate.sh ${CMAKE_SOURCE_DIR})
set_tests_properties(session-display-gate PROPERTIES SKIP_RETURN_CODE 77)
if(NOT WIN32 AND NOT APPLE)
  add_test(NAME session-portal-env COMMAND bash
           ${CMAKE_SOURCE_DIR}/tests/session/portal_env.sh ${CMAKE_SOURCE_DIR})
  add_test(NAME session-lock-holder COMMAND bash
           ${CMAKE_SOURCE_DIR}/tests/session/gateway_lock_holder.sh ${CMAKE_SOURCE_DIR})
  add_test(NAME session-control-dir-claim COMMAND bash
           ${CMAKE_SOURCE_DIR}/tests/session/control_dir_claim.sh ${CMAKE_SOURCE_DIR})
  set_tests_properties(session-control-dir-claim PROPERTIES SKIP_RETURN_CODE 77)
  add_test(NAME session-stale-broker-socket COMMAND bash
           ${CMAKE_SOURCE_DIR}/tests/session/stale_broker_socket.sh ${CMAKE_SOURCE_DIR}
           $<TARGET_FILE:eccebroker>)
  add_test(NAME session-broker-state-reap COMMAND bash
           ${CMAKE_SOURCE_DIR}/tests/session/broker_state_reap.sh ${CMAKE_SOURCE_DIR})
endif()

# tests/gromacs_md -- GROMACS MD study tasks.  gromacs_structure checks the
# .gro reader of the Inputs page against gmx editconf; gromacs_md runs the
# study's scripts (md.gmxtask, gromacs.launchpp, gensub, the monitor and
# parsers) on real gmx, task after task.  Both SKIP without gmx.
# See docs/GROMACS.md.
add_executable(gromacs_groconv tests/gromacs_md/groconv.C
               src/dsm/chemistry/GromacsStructure.C
               src/tdat/chemistry/CompactCell.C)
add_test(NAME gromacs_structure
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/groconv_test.py
                 $<TARGET_FILE:gromacs_groconv>)
set_tests_properties(gromacs_structure PROPERTIES SKIP_RETURN_CODE 77)
# #476: wrapCompact puts a solvated dodecahedron's waters into the compact cell.
add_executable(gromacs_wrap_test tests/gromacs_md/wraptest.C
               src/dsm/chemistry/GromacsStructure.C
               src/tdat/chemistry/CompactCell.C)
add_test(NAME gromacs_wrap_compact
         COMMAND gromacs_wrap_test
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/fixtures/dodeca_water.gro)
# #512: the same wrap on a Fragment, as an existing calculation's stored
# structure is restored.
add_executable(gromacs_fragwrap_test tests/gromacs_md/fragwrap.C
               src/dsm/chemistry/GromacsStructure.C)
target_link_libraries(gromacs_fragwrap_test PRIVATE eccetdat ecceutil)
add_test(NAME gromacs_fragment_wrap
         COMMAND ${CMAKE_COMMAND} -E env ECCE_HOME=${CMAKE_SOURCE_DIR} ECCE_REALUSERHOME=${CMAKE_BINARY_DIR} $<TARGET_FILE:gromacs_fragwrap_test>
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/fixtures/dodeca_water.gro)
# #477: the plots of a real minimisation and NPT run, through the real monitor.
add_test(NAME progress-gromacs
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/progress/gromacs_test.py)
set_tests_properties(progress-gromacs PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
# #478: NVE/NVT/NPT through md.gmxtask, checked on tcoupl/pcoupl.
add_test(NAME gromacs_ensemble
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/ensemble_test.py)
# #1483: the run-control dialog's view of a model (fs, bar) gives the same .mdp.
add_test(NAME gromacs_runcontrol_identity
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/runcontrol_identity_test.py)
set_tests_properties(gromacs_runcontrol_identity PROPERTIES TIMEOUT 600)
add_executable(gromacs_includes tests/gromacs_md/includes.C
               src/dsm/chemistry/GromacsIncludes.C)
add_test(NAME gromacs_md
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/run_tests.py
                 --includes-bin $<TARGET_FILE:gromacs_includes>)
set_tests_properties(gromacs_md PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
add_test(NAME gromacs_includes_nogmx
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/includes_nogmx_test.py
                 $<TARGET_FILE:gromacs_includes>)
add_test(NAME gromacs_run_settings
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/run_settings_test.py
                 --groconv $<TARGET_FILE:gromacs_groconv>)
set_tests_properties(gromacs_run_settings PROPERTIES TIMEOUT 600)
add_test(NAME gromacs_pull_clock
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/pull_clock_test.py)
set_tests_properties(gromacs_pull_clock PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77
  ENVIRONMENT "ECCE_MDANALYSIS=$<TARGET_FILE:mdanalysis>")
add_test(NAME gromacs_wham_begin
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/wham_begin_test.py)
set_tests_properties(gromacs_wham_begin PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
# #1146: ECCE's own WHAM against a known potential, and against gmx wham.
add_test(NAME gromacs_own_wham
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/own_wham_test.py)
set_tests_properties(gromacs_own_wham PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
# #1167: the same with numpy hidden, against stored numbers.
add_test(NAME gromacs_wham_no_numpy
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/wham_no_numpy_test.py)
# #1146: windows, their start structures and WHAM with no gmx on the PATH.
add_test(NAME gromacs_no_gmx_chain
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/no_gmx_chain_test.py $<TARGET_FILE:mdanalysis>)
set_tests_properties(gromacs_no_gmx_chain PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
# How the two long umbrella tests below cut their windows, on a stored pull.
add_test(NAME gromacs_umbrella_cut
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/umbrella_cut_test.py)
set_tests_properties(gromacs_umbrella_cut PROPERTIES TIMEOUT 60)
# #1506: all umbrella windows in one job, against one task per window.
add_test(NAME gromacs_umbrella_windows_job
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/windows_job_test.py)
set_tests_properties(gromacs_umbrella_windows_job PROPERTIES
                     TIMEOUT 3600 PROCESSORS 4 SKIP_RETURN_CODE 77)
# The same job run again, with a stand-in for gmx.
add_test(NAME gromacs_umbrella_windows_again
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/windows_again_test.py)
set_tests_properties(gromacs_umbrella_windows_again PROPERTIES TIMEOUT 300)
# And with GROMACS, killed in the middle of a window.
add_test(NAME gromacs_umbrella_windows_restart
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/windows_restart_test.py)
set_tests_properties(gromacs_umbrella_windows_restart PROPERTIES
                     TIMEOUT 1200 PROCESSORS 4 SKIP_RETURN_CODE 77)
add_test(NAME gromacs_chain_clock
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/chain_clock_test.py)
set_tests_properties(gromacs_chain_clock PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
add_test(NAME gromacs_launchpp_python
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/launchpp_python_test.py)
set_tests_properties(gromacs_launchpp_python PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
# #371: grompp on the compute machine before the submission.
add_test(NAME gromacs_input_check
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/input_check_test.py)
set_tests_properties(gromacs_input_check PROPERTIES TIMEOUT 300)
add_test(NAME gromacs_run_lines
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/run_lines_test.py)
set_tests_properties(gromacs_run_lines PROPERTIES TIMEOUT 300)
# #1507: from a real Prepare to the run input of the next tasks.
add_test(NAME gromacs_force_field_settings
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/force_field_test.py)
set_tests_properties(gromacs_force_field_settings PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
# #1497: the rigid waters of the bundled force fields.
add_test(NAME minff_water_geometry
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/minff/water_geometry_test.py)
add_test(NAME gromacs_remote_check
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/remote_check_test.py)
set_tests_properties(gromacs_remote_check PROPERTIES TIMEOUT 120)
# The same check from Verify, on a stand-in machine with a stand-in gmx.
add_executable(remote_input_check_test tests/gromacs_md/remote_input_check_test.C
  src/wxgui/mdtools/RemoteInputCheck.C)
target_include_directories(remote_input_check_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(remote_input_check_test PRIVATE ecceutil ${XercesC_LIBRARIES})
if(NOT WIN32)
  add_test(NAME gromacs_verify_remote
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/gromacs_md/verify_remote_test.py
                   $<TARGET_FILE:remote_input_check_test>)
  set_tests_properties(gromacs_verify_remote PROPERTIES TIMEOUT 120)
endif()
# #543: ice, a crystal in water and a vacuum, measured on the coordinates (3 s).
add_test(NAME gromacs_crystals
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/crystal_test.py)
set_tests_properties(gromacs_crystals PROPERTIES TIMEOUT 60)
# #543: boxes of atoms, water, ions and small molecules, packed and run.
add_test(NAME gromacs_box_of_molecules
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/box_test.py)
set_tests_properties(gromacs_box_of_molecules PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
# #1548: the box packed at launch: counts, edge, distances, seed, refusal (3 s);
# then gmx grompp on the packed systems and a Prepare job without insert-molecules.
add_test(NAME gromacs_box_pack
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/gromacs_md/pack_test.py)
set_tests_properties(gromacs_box_pack PROPERTIES TIMEOUT 120)
add_test(NAME gromacs_box_pack_grompp
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/gromacs_md/pack_test.py --gmx)
set_tests_properties(gromacs_box_pack_grompp PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
add_test(NAME gromacs_grompp_warnings
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/grompp_warn_test.py)
set_tests_properties(gromacs_grompp_warnings PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
add_test(NAME gromacs_lone_ion_names
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/gmx_ions_test.py)
set_tests_properties(gromacs_lone_ion_names PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
add_test(NAME gromacs_capped_ends
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/gmx_caps_test.py)
set_tests_properties(gromacs_capped_ends PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
# without gmx it tests the renaming alone
add_test(NAME gromacs_free_ends
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/gmx_ends_test.py)
set_tests_properties(gromacs_free_ends PROPERTIES TIMEOUT 600)
# without gmx it tests the changes to the file alone
add_test(NAME gromacs_protein_file
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/gmx_protein_test.py)
set_tests_properties(gromacs_protein_file PROPERTIES TIMEOUT 900)
# without gmx it tests the rule alone
add_test(NAME gromacs_crystal_water
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/crystal_water_test.py)
set_tests_properties(gromacs_crystal_water PROPERTIES TIMEOUT 600)
add_test(NAME gromacs_prepare_options
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/prepare_options_test.py
                 --solvate-cli $<TARGET_FILE:solvate_cli>)
set_tests_properties(gromacs_prepare_options PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
# Every tool a resource type enables has a summary view for its content type.
add_test(NAME resource_tool_views
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/gromacs_md/tool_views_test.py)

# tests/contacts -- scripts/ecce_contacts.py on hand-made geometries and a
# CREST ensemble (SKIPs the CREST part without crest).
add_test(NAME contacts
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/contacts/run_tests.py)
set_tests_properties(contacts PROPERTIES TIMEOUT 600)
# The command against the module, byte for byte.
add_test(NAME contacts_parity
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/contacts/parity_test.py
                 --cli $<TARGET_FILE:ecce-contacts>)
set_tests_properties(contacts_parity PROPERTIES TIMEOUT 300)
# The rows and the text of the Contacts panel.
add_executable(contacts_table_test tests/contacts/table_test.C)
target_link_libraries(contacts_table_test PRIVATE ecceutil)
add_test(NAME contacts_table COMMAND contacts_table_test)

# tests/displacement -- scripts/ecce_displacement.py: Kabsch fit, per-element
# displacement and the CLI on stored calculations (#701).
add_test(NAME displacement
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/displacement/run_tests.py)

# tests/ensemble -- scripts/ecce_ensemble.py (#836); the ecce-thermo parts need
# a DESTDIR install (ECCE_TEST_HOME, ECCE_TEST_WRAPPERS) and SKIP without.
add_test(NAME ensemble
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/ensemble/run_tests.py)
set_tests_properties(ensemble PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)

# tests/rates -- scripts/ecce_rates.py formulas (Eckart against a Schroedinger
# solution, fits) and ecce-rate on the stored SN2 workflow (#872); the CLI part needs
# a DESTDIR install (ECCE_TEST_HOME, ECCE_TEST_WRAPPERS) and SKIPs without.
add_test(NAME rates_formulas
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/rates/unit_tests.py)
add_test(NAME rates
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/rates/cli_tests.py)
set_tests_properties(rates PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)

# tests/morse -- scripts/ecce_morse.py: exact recovery of synthetic Morse
# curves, omega_e against the curvature, the CLI on a stored scan (#858).
add_test(NAME morse
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/morse/unit_tests.py)

# tests/isotopes -- scripts/ecce_isotopes.py against brute force, binomial and
# nominal-mass calculations and the program's isotope table (#1225).
add_test(NAME isotopes
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/isotopes/unit_tests.py)

# tests/bandshift -- scripts/ecce_bandshift.py on stored frequency calculations (#707).
add_test(NAME bandshift
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/bandshift/run_tests.py)

# tests/spectrum/cli_tests.py -- scripts/ecce_spectrum.py (#707).
add_test(NAME spectrum_cli
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/spectrum/cli_tests.py)

# tests/spectrum/jcamp_tests.py -- scripts/jcampdx.py and the JCAMP-DX export (#986).
add_test(NAME spectrum_jcamp
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/spectrum/jcamp_tests.py
                 $<TARGET_FILE:jcamp_export_test>)

# tests/siexport -- scripts/ecce_si_export.py on stored ORCA, G16, ECCE-QM (#625).
add_test(NAME siexport
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/siexport/run_tests.py)
# tests/siexport/checks_test.py -- the Checks table CLI (#615).
add_test(NAME checks_table
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/siexport/checks_test.py)

# tests/qsar -- scripts/ecce_qsar*.py (#961): descriptors against RDKit's published
# values, Open Babel (skips that part without obabel) and the stored water calculation.
# tests/fetch -- scripts/ecce_fetch_structure.py (#959) against a local server
# with stored answers. "--live" asks the real services; run it by hand.
add_test(NAME fetch_structure
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/fetch/fetch_test.py)
set_tests_properties(fetch_structure PROPERTIES TIMEOUT 300)

# tests/xrd -- scripts/ecce_xrd.py (#971): the cylindrical average two ways, an
# ideal helix against its Bessel-function intensities, form factors, B-DNA and
# alpha-helix patterns.
add_test(NAME xrd_fibre
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/xrd/fibre_test.py)
set_tests_properties(xrd_fibre PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
add_test(NAME xrd_powder
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/xrd/powder_test.py)
set_tests_properties(xrd_powder PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
add_test(NAME xrd_shape
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/xrd/shape_test.py)
set_tests_properties(xrd_shape PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
add_test(NAME xrd_reflection
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/xrd/reflection_test.py)
set_tests_properties(xrd_reflection PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
add_test(NAME xrd_ions
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/xrd/ions_test.py)
set_tests_properties(xrd_ions PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
add_test(NAME xrd_factors
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/xrd/factors_test.py)
set_tests_properties(xrd_factors PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
add_test(NAME xrd_debye
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/xrd/debye_test.py)
set_tests_properties(xrd_debye PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
add_test(NAME xrd_layer
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/xrd/layer_test.py)
set_tests_properties(xrd_layer PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)

add_test(NAME xrd_frame
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/xrd/frame_test.py)
set_tests_properties(xrd_frame PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
# #1167: every kind of run with numpy hidden, against the stored output.
add_test(NAME xrd_reference
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/xrd/xrd_reference.py)
set_tests_properties(xrd_reference PROPERTIES TIMEOUT 900)

add_test(NAME qsar_descriptors
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/qsar/descriptors_test.py)

add_test(NAME qsar_pca
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/qsar/pca_test.py)

add_test(NAME qsar_sklearn
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/qsar/sklearn_test.py)
set_tests_properties(qsar_sklearn PROPERTIES SKIP_RETURN_CODE 77)

add_test(NAME qsar_pls
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/qsar/pls_test.py)

# #1167: every option with numpy hidden, against the stored output.
add_test(NAME qsar_reference
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/qsar/qsar_reference.py)
set_tests_properties(qsar_reference PROPERTIES TIMEOUT 600)

# tests/siexport/rank_test.py -- ecce-si-export --rank (#703).
add_test(NAME rank_table
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/siexport/rank_test.py)

# tests/displace -- scripts/ecce_displace.py on stored ORCA and G16 modes (#618).
add_test(NAME displace
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/displace/run_tests.py)

# tests/mlp -- scripts/ecce-mlp with a model-free mock calculator (#728); the
# real MACE test SKIPs (77) without mace (ECCE_MLP_PYTHON names the Python).
add_test(NAME mlp
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/mlp/run_tests.py)
set_tests_properties(mlp PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
add_test(NAME mlp_mace
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/mlp/mace_test.py)
set_tests_properties(mlp_mace PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
# ecce-mlp-driver against ASE (#728), built-in Lennard-Jones; the real-MACE
# part needs --mace <python> and is run by hand.  Windows has no Python worker
# and may have no sh; ml_driver (src/ml) runs the driver there.
if(TARGET ecce-mlp-driver AND NOT WIN32)
  add_test(NAME mlp_driver
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_SOURCE_DIR}/tests/mlp/driver_test.py
                   --driver $<TARGET_FILE:ecce-mlp-driver>)
  set_tests_properties(mlp_driver PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  # The program choice, from ai.mlp through gensub to a run of ECCE-ML (#955).
  if(ECCE_BUILD_ML)
    add_test(NAME mlp_ecce_ml_job
             COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/mlp/ecce_ml_job_test.py
                     --driver $<TARGET_FILE:ecce-mlp-driver>)
    set_tests_properties(mlp_ecce_ml_job PROPERTIES TIMEOUT 300)
  endif()
  # Site screening: interstitial sites and vacancy pairs against crystallography.
  add_test(NAME mlp_sites
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/mlp/sites_test.py
                   --sites $<TARGET_FILE:ecce-sites>)
  set_tests_properties(mlp_sites PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
endif()

# tests/minff -- MINFF topology builder (scripts/minff_topology.py, #241)
# against atomipy run directly, then grompp + a short EM.  SKIPs (77)
# without gmx or network access (the example systems are fetched).
add_test(NAME minff
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/minff/run_tests.py)
set_tests_properties(minff PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)

# #1167: ecce_minerals.py against atomipy, and with numpy hidden against its
# stored output.
add_test(NAME minff_minerals
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/minff/minerals_test.py)
add_test(NAME minff_minerals_no_numpy
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/minff/minerals_test.py --stored)
add_test(NAME minff_minerals_topology
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/minff/topology_test.py)
set_tests_properties(minff_minerals minff_minerals_no_numpy minff_minerals_topology PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)

# tests/clayff -- ClayFF force field (third_party/clayff) and
# minff_topology.py --forcefield clayff; the NPT comparison with the papers
# is `run_tests.py --long` and is not part of ctest.
add_test(NAME clayff
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/clayff/run_tests.py)
set_tests_properties(clayff PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)

# The same systems through a GROMACS Prepare with the MINFF source:
# md.gmxprep, gromacs.launchpp and the gensub job script, run for real.
add_test(NAME minff_prepare
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/minff/prepare_tests.py)
set_tests_properties(minff_prepare PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

# tests/mqtt -- the messaging library against a private mosquitto on a Unix
# socket; checks delivery, not just acknowledgement.  "auth" is the same on
# a TCP broker with two accounts and the shipped access rules.  SKIPs (77)
# without the mosquitto binary.
# The built-in broker (#990) as a program; the Windows tests start it too.
# On Linux and macOS it is the local session's broker (#1007, `--serve`,
# started by ecce-gateway-start). libexec, not bin: a program in bin with a
# session id counts as an open ECCE window (ecce_session_procs, the gateway).
add_executable(eccebroker tests/mqtt/broker_cli.C)
target_link_libraries(eccebroker PRIVATE ecceutil ${XercesC_LIBRARIES})
if(NOT WIN32)
  install(TARGETS eccebroker RUNTIME DESTINATION libexec COMPONENT client)
endif()
if(NOT WIN32)
add_executable(mqtt_test tests/mqtt/mqtt_test.C)
target_include_directories(mqtt_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(mqtt_test PRIVATE ecceutil ${XercesC_LIBRARIES})
add_test(NAME mqtt COMMAND mqtt_test ${CMAKE_SOURCE_DIR})
add_test(NAME mqtt-auth COMMAND mqtt_test auth ${CMAKE_SOURCE_DIR})
add_test(NAME mqtt-local COMMAND mqtt_test local ${CMAKE_SOURCE_DIR})
# ECCE's own broker (#990), same checks as against mosquitto, plus protocol
# edge cases and the Windows session path (broker file with its own login).
add_test(NAME mqtt-builtin-auth COMMAND mqtt_test auth ${CMAKE_SOURCE_DIR} builtin)
add_test(NAME mqtt-builtin-session COMMAND mqtt_test session ${CMAKE_SOURCE_DIR})
add_test(NAME mqtt-builtin-linger COMMAND mqtt_test linger ${CMAKE_SOURCE_DIR})
add_test(NAME mqtt-builtin-socket COMMAND mqtt_test socket ${CMAKE_SOURCE_DIR})
add_test(NAME mqtt-builtin-cloexec COMMAND mqtt_test cloexec ${CMAKE_SOURCE_DIR})
add_test(NAME mqtt-builtin-fork COMMAND mqtt_test fork ${CMAKE_SOURCE_DIR})
add_test(NAME mqtt-builtin-serve COMMAND mqtt_test serve ${CMAKE_SOURCE_DIR} $<TARGET_FILE:eccebroker>)
add_test(NAME mqtt-builtin-interop COMMAND mqtt_test interop)
set_tests_properties(mqtt-builtin-auth mqtt-builtin-session mqtt-builtin-linger mqtt-builtin-interop
                     mqtt-builtin-socket mqtt-builtin-serve mqtt-builtin-cloexec
                     mqtt-builtin-fork PROPERTIES TIMEOUT 180)
set_tests_properties(mqtt-builtin-interop mqtt-builtin-cloexec PROPERTIES SKIP_RETURN_CODE 77)
if(TARGET ecce_users_auth)
  add_test(NAME mqtt-auth-plugin
           COMMAND mqtt_test auth ${CMAKE_SOURCE_DIR} $<TARGET_FILE:ecce_users_auth>)
  set_tests_properties(mqtt-auth-plugin PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
endif()
set_tests_properties(mqtt mqtt-auth mqtt-local PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)

# A compute machine's password learned in one process reaches the others of
# a local session over the Unix-socket broker (#487).
add_executable(authcache_relay_test tests/mqtt/authcache_relay_test.C)
target_include_directories(authcache_relay_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(authcache_relay_test PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
  ${XercesC_LIBRARIES})
add_test(NAME authcache-relay COMMAND authcache_relay_test ${CMAKE_SOURCE_DIR})
set_tests_properties(authcache-relay PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
# The -pipe handoff returns whichever side starts first, or no writer (#605).
add_executable(authcache_pipe_test tests/mqtt/authcache_pipe_test.C)
target_include_directories(authcache_pipe_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(authcache_pipe_test PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
  ${XercesC_LIBRARIES})
add_test(NAME authcache-pipe COMMAND authcache_pipe_test)
set_tests_properties(authcache-pipe PROPERTIES TIMEOUT 120)
# An ssh password goes to its own host, port and user only (#791).
add_executable(authcache_host_test tests/mqtt/authcache_host_test.C)
target_include_directories(authcache_host_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(authcache_host_test PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
  ${XercesC_LIBRARIES})
add_test(NAME authcache-host COMMAND authcache_host_test ${CMAKE_SOURCE_DIR})
set_tests_properties(authcache-host PROPERTIES TIMEOUT 60)
# A login on a worker thread hands over a copy of the passwords (#780).
add_executable(authcache_deferral_test tests/mqtt/authcache_deferral_test.C)
target_include_directories(authcache_deferral_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(authcache_deferral_test PRIVATE eccercmd
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
  ${XercesC_LIBRARIES})
add_test(NAME authcache-deferral COMMAND authcache_deferral_test ${CMAKE_SOURCE_DIR})
set_tests_properties(authcache-deferral PROPERTIES TIMEOUT 60)

# This computer's name in another case is not a remote host (macOS uname vs
# the registered, resolver-lowercased name).
add_executable(host_case_test tests/hostcase/host_case_test.C)
target_include_directories(host_case_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(host_case_test PRIVATE eccercmd
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
  ${XercesC_LIBRARIES})
add_test(NAME host_case COMMAND host_case_test)
set_tests_properties(host_case PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
endif()

# tests/tls -- https data-server client (#236): pinned certificate, CA mode
# with host-name check, certificate rejection, no fallback to plain http.
# Needs python3 and the openssl command line; SKIPs (77) without them.
add_executable(tls_client_test tests/tls/tls_client_test.C)
target_include_directories(tls_client_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(tls_client_test PRIVATE
  eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil ${XercesC_LIBRARIES})
add_test(NAME tls_client
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/tls/run_tests.py
                 $<TARGET_FILE:tls_client_test> ${CMAKE_BINARY_DIR}/tls-test)
set_tests_properties(tls_client PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
# The first-start window's connection step and when the question is asked (#240).
add_test(NAME tls_first_connect
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/tls/first_connect_test.py
                 ${CMAKE_BINARY_DIR}/tls-first-connect $<TARGET_FILE:ecce-first-start>)
set_tests_properties(tls_first_connect PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
add_test(NAME first_start_question
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/apps/first_start_test.py
                 $<TARGET_FILE:ecce-localdata> ${CMAKE_BINARY_DIR}/first-start-test
                 $<TARGET_FILE:ecce-first-start>)
set_tests_properties(first_start_question PROPERTIES TIMEOUT 60)
add_test(NAME server_list
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/apps/serverlist_test.py
                 $<TARGET_FILE:ecce-localdata> ${CMAKE_BINARY_DIR}/server-list-test)
set_tests_properties(server_list PROPERTIES TIMEOUT 60)
# The per-user data server's deprecation notice (#1455).
if(UNIX)
  add_test(NAME dataserver_deprecation_notice
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/dataserver/deprecation_notice_test.py)
  set_tests_properties(dataserver_deprecation_notice PROPERTIES TIMEOUT 60)
  # Server administration access rules (#1604, #1615): reserved names, shares,
  # locking, profile revisions, mail recipients, bulk import.
  foreach(_case reserved shares lock adduser module lockinput lockbusy profilestale
                recipient bulk deleteprofile dashsave)
    add_test(NAME dataserver_admin_${_case}
             COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/dataserver/admin_access_test.py ${_case})
    set_tests_properties(dataserver_admin_${_case} PROPERTIES TIMEOUT 120)
  endforeach()
  # The server web dashboard's token, Host and peer checks (#1604).
  add_test(NAME dataserver_dashboard_web
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/dataserver/dashboard_web_test.py)
  set_tests_properties(dataserver_dashboard_web PROPERTIES TIMEOUT 60)
endif()
# tests/apps refuses an install built from another commit (#1317).
add_test(NAME apps_install_guard
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/apps/install_guard_test.py)
set_tests_properties(apps_install_guard PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
# Two test processes are never handed the same port (#1316).
add_test(NAME apps_port_reservation
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/apps/port_reservation_test.py)
set_tests_properties(apps_port_reservation PROPERTIES TIMEOUT 60)
add_executable(json_configuration_profile_test
               tests/util/json_configuration_profile_test.C)
target_link_libraries(json_configuration_profile_test PRIVATE ecceutil)
add_test(NAME json_configuration_profile
         COMMAND json_configuration_profile_test
                 ${CMAKE_BINARY_DIR}/configuration-profile-test.json)
set_tests_properties(json_configuration_profile PROPERTIES TIMEOUT 60)
if(UNIX)
  add_test(NAME json_configuration_profile_interop
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/util/profile_interop_test.py
                   $<TARGET_FILE:json_configuration_profile_test>)
  set_tests_properties(json_configuration_profile_interop PROPERTIES TIMEOUT 60)
endif()


# The central server over TLS (#236): the real data server and broker scripts
# on loopback with a fresh certificate, then the clients with and without
# the right pin.
add_executable(tls_broker_test tests/tls/tls_broker_test.C)
target_include_directories(tls_broker_test PRIVATE ${XercesC_INCLUDE_DIRS})
target_link_libraries(tls_broker_test PRIVATE ecceutil ${XercesC_LIBRARIES})
add_test(NAME tls_server
         COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/tls/server_tls.py
                 $<TARGET_FILE:tls_client_test> $<TARGET_FILE:tls_broker_test>
                 ${CMAKE_BINARY_DIR} ${CMAKE_BINARY_DIR}/tls-server-test)
set_tests_properties(tls_server PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
if(PYTHON3_EXECUTABLE)
  add_test(NAME parsers
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/run_tests.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  add_test(NAME parsers_gaussian_expt_basis
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/gaussian_expt_basis_test.py)
  set_tests_properties(parsers_gaussian_expt_basis PROPERTIES TIMEOUT 120)

  foreach(_code ecceqm mopac qe orca nwchem g16)
    add_test(NAME parsers_expt_${_code}_bytes
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/expt_port_test.py
                     --code ${_code})
    set_tests_properties(parsers_expt_${_code}_bytes PROPERTIES TIMEOUT 300)
  endforeach()

  foreach(_code g09 g03 g98 g94 gamess-uk)
    add_test(NAME parsers_expt_${_code}_bytes
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/retired_expt_parity_test.py
                     --code ${_code})
    set_tests_properties(parsers_expt_${_code}_bytes PROPERTIES TIMEOUT 300)
  endforeach()

  add_test(NAME parsers_ai_inputs
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parsers/ai_inputs_test.py
                   --docksplit $<TARGET_FILE:ecce-docksplit>)
  set_tests_properties(parsers_ai_inputs PROPERTIES TIMEOUT 300)
  add_test(NAME parsers_ai_gauss16
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parsers/ai_gauss16_test.py)
  set_tests_properties(parsers_ai_gauss16 PROPERTIES TIMEOUT 600)

  foreach(_code gauss09 gauss03 gauss98 gamess-uk)
    add_test(NAME parsers_ai_${_code}
             COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parsers/retired_ai_parity_test.py
                     --code ${_code})
    set_tests_properties(parsers_ai_${_code} PROPERTIES TIMEOUT 300)
  endforeach()

  add_test(NAME parsers_atom_basis
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parsers/atom_basis_test.py)
  add_test(NAME parsers_ai_orca
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parsers/ai_orca_test.py)
  add_test(NAME parsers_ai_ecceqm
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parsers/ai_ecceqm_test.py)
  set_tests_properties(parsers_ai_ecceqm PROPERTIES TIMEOUT 300)
  foreach(_code gromacs cp2k)
    add_test(NAME parsers_ai_${_code}
             COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parsers/ai_misc2_test.py
                     --code ${_code})
    set_tests_properties(parsers_ai_${_code} PROPERTIES TIMEOUT 300)
  endforeach()
  add_test(NAME parsers_cpparse_bytes
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parsers/cpparse_bytes_test.py)
  set_tests_properties(parsers_cpparse_bytes PROPERTIES TIMEOUT 120)

  add_test(NAME parsers_ai_cpfrag
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parsers/ai_cpfrag_test.py)
  set_tests_properties(parsers_ai_orca parsers_ai_cpfrag PROPERTIES TIMEOUT 300)
  add_test(NAME parsers_ai_fragment_guess
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parsers/ai_fragment_guess_test.py)
  set_tests_properties(parsers_ai_fragment_guess PROPERTIES TIMEOUT 120)
  add_test(NAME parsers_ai_qe
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parsers/ai_qe_test.py)
  set_tests_properties(parsers_ai_qe PROPERTIES TIMEOUT 120)
  add_test(NAME parsers_pw_grid
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parsers/pw_grid_test.py)
  add_test(NAME fetch_as_bytes
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/tools/fetch_as_bytes_test.py)
  add_test(NAME gmxtask_grid
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parsers/gmxtask_grid_test.py)
  set_tests_properties(parsers_pw_grid PROPERTIES TIMEOUT 120)
  add_test(NAME parsers_ai_common
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parsers/ai_common_test.py)
  add_test(NAME parsers_ai_nwchem
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parsers/ai_nwchem_test.py)
  set_tests_properties(parsers_ai_nwchem PROPERTIES TIMEOUT 600)

  add_test(NAME parsers_ecceqm_bytes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/ecceqm_bytes_test.py)
  set_tests_properties(parsers_ecceqm_bytes PROPERTIES TIMEOUT 600)

  add_test(NAME parsers_ecceqm_custom_basis
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/ecceqm_custom_basis_test.py)
  set_tests_properties(parsers_ecceqm_custom_basis PROPERTIES TIMEOUT 60)

  add_test(NAME parsers_nwchem_basis_forms
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/nwchem_basis_forms_test.py)
  set_tests_properties(parsers_nwchem_basis_forms PROPERTIES TIMEOUT 60)

  # #153: levels at the SCF's k-points and along a band path.
  add_test(NAME parsers_qe_bands
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/qe_bands_test.py)
  # #182: neb.x input, its checks, and the path of a real run.
  add_test(NAME parsers_qe_neb
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/qe_neb_test.py)
  # #704: the divided density of states against the plain sum, on made-up levels.
  add_test(NAME parsers_qe_dos_shares
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/qe_dos_shares_test.py)
  add_test(NAME parsers_qe_dos
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/qe_dos_test.py)
  add_test(NAME parsers_qe_pdos
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/qe_pdos_test.py)
  add_test(NAME parsers_qe_spin
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/qe_spin_test.py)

  add_test(NAME parsers_qe_port
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/qe_port_test.py)
  set_tests_properties(parsers_qe_port PROPERTIES TIMEOUT 300)

  add_test(NAME parsers_cp2k_port
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/cp2k_port_test.py)
  set_tests_properties(parsers_cp2k_port PROPERTIES TIMEOUT 300)

  add_test(NAME parsers_cp2k_start_frame
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/cp2k_start_frame_test.py)
  set_tests_properties(parsers_cp2k_start_frame PROPERTIES TIMEOUT 60)

  add_test(NAME parsers_mopac_trace
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/mopac_trace_test.py)
  set_tests_properties(parsers_mopac_trace PROPERTIES TIMEOUT 60)

  add_test(NAME parsers_cp2k_neb
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/cp2k_neb_test.py)
  set_tests_properties(parsers_cp2k_neb PROPERTIES TIMEOUT 60)

  add_test(NAME parsers_cp2k_pdos
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/cp2k_pdos_test.py)
  set_tests_properties(parsers_cp2k_pdos PROPERTIES TIMEOUT 60)

  add_test(NAME parsers_cp2k_old_forces
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/cp2k_old_forces_test.py)
  set_tests_properties(parsers_cp2k_old_forces PROPERTIES TIMEOUT 60)

  add_test(NAME parsers_hessian
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/hessian_test.py)
  set_tests_properties(parsers_hessian PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)

  add_test(NAME parsers_retired_bytes
    COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/retired_bytes_test.py)
  set_tests_properties(parsers_retired_bytes PROPERTIES TIMEOUT 600)

  add_test(NAME parsers_g03_a_bytes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/g03_a_bytes_test.py)
  set_tests_properties(parsers_g03_a_bytes PROPERTIES TIMEOUT 600)

  add_test(NAME parsers_g16_c_bytes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/g16_c_bytes_test.py)
  set_tests_properties(parsers_g16_c_bytes PROPERTIES TIMEOUT 300)

  add_test(NAME parsers_g09_b_bytes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/g09_b_bytes_test.py)
  set_tests_properties(parsers_g09_b_bytes PROPERTIES TIMEOUT 600)

  add_test(NAME parsers_mdmisc_port
    COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parsers/mdmisc_port_test.py)
  set_tests_properties(parsers_mdmisc_port PROPERTIES TIMEOUT 600)

  add_test(NAME parsers_nwchem_b_port
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/nwchem_b_port_test.py)
  set_tests_properties(parsers_nwchem_b_port PROPERTIES TIMEOUT 600)

  add_test(NAME parsers_batch
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/batch_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  add_test(NAME parsers_orca_polar_neb
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/orca_polar_neb_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)
  add_test(NAME parsers_qe_md
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/qe_md_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  add_test(NAME parsers_gromacs_bytes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/gromacs_bytes_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  add_test(NAME parsers_crest_mlp_bytes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/crest_mlp_bytes_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  # CREST host and guest: HGEINT/HGDEPTH from a frame, ai.crest's $hostguest block.
  add_test(NAME parsers_crest_hostguest
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/crest_hostguest_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)
  set_tests_properties(parsers_crest_hostguest PROPERTIES
                       ENVIRONMENT "ECCE_DOCKSPLIT=$<TARGET_FILE:ecce-docksplit>")

  add_test(NAME parsers_mopac_a_bytes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/mopac_a_bytes_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)
  set_tests_properties(parsers_mopac_a_bytes PROPERTIES TIMEOUT 180)

  add_test(NAME parsers_nwchem_a_bytes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/nwchem_a_bytes_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)
  set_tests_properties(parsers_nwchem_a_bytes PROPERTIES TIMEOUT 900)

  add_test(NAME parsers_mopac_part_b
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/mopac_part_b_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  add_test(NAME parsers_orca_port
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/orca_port_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)
  set_tests_properties(parsers_orca_port PROPERTIES TIMEOUT 300)

  add_test(NAME parsers_xtb_bytes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/xtb_bytes_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  add_test(NAME parsers_orca_bytes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/orca_bytes_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  # An xtb run made outside ECCE imports with its companion files (#362).
  add_test(NAME parsers_xtb_import
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/xtb_import_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  # A finished Vina run imports and reproduces the stored poses (#1341).
  # #868: the two small Vina helpers must say in Python exactly what they said
  # in Perl; the originals are kept in tests/parsers/perl/.
  add_test(NAME parsers_vina_port
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/vina_port_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)
  set_tests_properties(parsers_vina_port PROPERTIES TIMEOUT 300
                       SKIP_RETURN_CODE 77)

  add_test(NAME parsers_vina_import
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/vina_import_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)
  set_tests_properties(parsers_vina_import PROPERTIES
                       ENVIRONMENT "ECCE_DOCKSPLIT=${CMAKE_BINARY_DIR}/ecce-docksplit")

  # A Vina run made at the command line imports from its run directory, and a
  # covalent or incomplete one is refused with a message (#1342).
  add_test(NAME parsers_vina_import_external
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/vina_import_external_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)
  set_tests_properties(parsers_vina_import_external PROPERTIES
                       ENVIRONMENT "ECCE_DOCKSPLIT=${CMAKE_BINARY_DIR}/ecce-docksplit")

  # Numerical frequencies: NumFreq alone on the ORCA route line (#1058).
  foreach(_case c_bytes mo_split scan_orbitals irc_orbitals)
    add_test(NAME parsers_orca_${_case}
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/orca_${_case}_test.py
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)
  endforeach()

  add_test(NAME parsers_orca_numfreq_route
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/orca_numfreq_route_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  # One first name, one script in every .desc file, as the client looks them up.
  add_test(NAME parsers_desc_first_name
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/desc_first_name_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  add_test(NAME parsers_orca_goat
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/orca_goat_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  add_test(NAME parsers_orca_raman_b88_warning
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/orca_raman_b88_warning_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  # The stored geometry and the normal modes are in one frame (#312).
  add_test(NAME parsers_vib_frame
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/vib_frame_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  add_test(NAME counterpoise_g16
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/g16_counterpoise_test.py
                   --offline)
  set_tests_properties(counterpoise_g16 PROPERTIES TIMEOUT 120)

  # #178: the NWChem counterpoise correction as its native bsse block
  add_test(NAME counterpoise_nwchem
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/nwchem_counterpoise_test.py)
  set_tests_properties(counterpoise_nwchem PROPERTIES TIMEOUT 120)
  add_test(NAME counterpoise_nwchem_parse
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/nwchem_bsse_parse_test.py)
  set_tests_properties(counterpoise_nwchem_parse PROPERTIES TIMEOUT 120)
  add_test(NAME counterpoise_nwchem_replay
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/nwchem_bsse_replay_test.py)
  set_tests_properties(counterpoise_nwchem_replay PROPERTIES TIMEOUT 120)

  add_test(NAME parsers_g09_a_bytes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/g09_a_bytes_test.py)
  set_tests_properties(parsers_g09_a_bytes PROPERTIES TIMEOUT 600)

  add_test(NAME parsers_g16_a_bytes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/g16_a_bytes_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)
  set_tests_properties(parsers_g16_a_bytes PROPERTIES TIMEOUT 600)

  # Gaussian 16 properties declare the unit their values are in (#946).
  add_test(NAME parsers_g16_units
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/g16_units_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  # NPA of an open-shell run is the total density's, not the beta spin table.
  add_test(NAME parsers_g16_npa_open_shell
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/g16_npa_open_shell_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  # A rigid scan whose title Gaussian wraps onto a second line (#818).
  add_test(NAME parsers_g16_rigid_title
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/g16_rigid_title_test.py)

  add_test(NAME parsers_g03_b_bytes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/g03_b_bytes_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)
  set_tests_properties(parsers_g03_b_bytes PROPERTIES TIMEOUT 600)

  add_test(NAME parsers_g16_b_bytes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/g16_b_port_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)
  set_tests_properties(parsers_g16_b_bytes PROPERTIES TIMEOUT 300)

  add_test(NAME parsers_g16_scan_orbitals
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/g16_scan_orbitals_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  # QE relax / vc-relax: one TEVEC per GEOMTRACE frame, its own energy (#1003).
  add_test(NAME parsers_qe_trace_align
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/qe_trace_align_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  # Gaussian 16 traces: one structure per energy point (#947).
  add_test(NAME parsers_g16_trace_align
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/g16_trace_align_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  # ORCA IRC points while the IRC runs (#949).
  add_test(NAME parsers_orca_irc_live
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/orca_irc_live_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  # ORCA IRC structures while the IRC runs: the trajectories the monitor
  # follows (#949), and the monitor's Follow=yes read itself.
  add_test(NAME parsers_orca_irc_trj_live
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/orca_irc_trj_live_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)
  add_test(NAME parsers_bond_orders
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/bond_orders_test.py)
  add_test(NAME parsers_monitor_release
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/monitor_release_test.py)
  add_test(NAME parsers_monitor_late_end
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/monitor_late_end_test.py)
  add_test(NAME parsers_monitor_meta_encoding
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/monitor_meta_encoding_test.py)
  set_tests_properties(parsers_monitor_meta_encoding PROPERTIES SKIP_RETURN_CODE 77)
  add_test(NAME parsers_scf_history
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/scf_history_test.py)
  add_test(NAME parsers_live_frames
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/live_frames_test.py)
  add_test(NAME parsers_live_frames_md
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/live_frames_md_test.py)
  add_test(NAME parsers_monitor_follow
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/monitor_follow_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)
  # One state file per umbrella window, joined into one table (#1506).
  add_test(NAME parsers_monitor_join
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/monitor_join_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)

  # Perl vs Python parity for scripts/eccejobmonitor{,.pl}: both ship, so this is
  # release-critical. It SKIPs (77, reported as skipped) only where perl is missing.
  add_test(NAME parsers_eccejobmonitor_parity
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/eccejobmonitor_parity_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)
  set_tests_properties(parsers_eccejobmonitor_parity PROPERTIES
                       SKIP_RETURN_CODE 77 TIMEOUT 300)

  # The same fixtures cut off part-way, through the real eccejobmonitor and
  # parser scripts (#107 part B).
  add_test(NAME parsers_partial
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/partial_replay.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers)
  set_tests_properties(parsers_partial PROPERTIES TIMEOUT 600)

  # tests/jobstore -- JobFailureReason/JobLogDates header unit tests,
  # compiled with plain g++ by the driver (no ECCE/X11 dependencies).
  add_test(NAME jobstore
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/jobstore/run_tests.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/jobstore)

  # tests/dialogs -- the GUI-side sibling of the above: runs the real
  # scripts/codereg dialogs headlessly (broadwayd, GTK3's displayless
  # backend; falls back to xvfb; SKIPs cleanly with neither) and diffs what
  # each dialog offers against what the matching ai.<code> generator
  # recognises, in both directions.  Needs python3 + wxPython, no build and
  # no ECCE services.  See tests/dialogs/README.md.
  #
  #     cd build-cmake && ctest -R dialogs --output-on-failure
  add_test(NAME dialogs
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/dialogs/run_tests.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/dialogs)
  set_tests_properties(dialogs PROPERTIES
                       ENVIRONMENT "ECCE_DOCKSPLIT=$<TARGET_FILE:ecce-docksplit>;ECCE_DIALOG=$<TARGET_FILE:ecce-dialog>")

  # The tests' X servers must not restart when their last window closes (#474).
  add_test(NAME test_display_reset
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/dialogs/display_reset_test.py)
  set_tests_properties(test_display_reset PROPERTIES SKIP_RETURN_CODE 77
                       TIMEOUT 120)

  add_test(NAME details_unit COMMAND details_unit_test
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/details)

  # A setting or note that appears makes the Details window larger (#411).
  add_test(NAME details_grow
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/dialogs/grow_test.py
                   $<TARGET_FILE:details_grow_test>)
  set_tests_properties(details_grow PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  # No .dlg dialog is wider than a laptop screen (a one-line note made
  # OpenMolcas Theory 1584 px).
  add_test(NAME details_width
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/dialogs/width_test.py
                   $<TARGET_FILE:details_width_test>)
  set_tests_properties(details_width PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)

  # The native ecce-dialog against the wxPython dialog for ECCE-QM Theory
  # Details: same settings sent, same pixels (tests/dialogs/native_test.py).
  add_test(NAME dialogs_native
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/dialogs/native_test.py
                   --dialog $<TARGET_FILE:ecce-dialog>)
  # Serial because the runs are long and CPU-heavy; the Xvfb number itself is
  # reserved by tests/apps/xdisplay.py.
  set_tests_properties(dialogs_native PROPERTIES SKIP_RETURN_CODE 77
                       TIMEOUT 900 RUN_SERIAL TRUE)
  # The G16 Runtype dialog has 349 contexts; --dedupe replays the restore
  # cases once per group of contexts with identical Python inventories.
  foreach(_d orcatheory orcaruntype ged16theory ged16runtype ecceqmruntype
             xtbtheory xtbruntype mopactheory mopacruntype
             vinatheory vinaruntype
             cresttheory crestruntype mlptheory mlpruntype
             lammpstheory lammpsruntype cp2ktheory cp2kruntype
             qetheory qeruntype
             eccemdtheory eccemdruntype
             nedtheory nedruntype
             ged98theory ged98runtype ged03theory ged03runtype
             ged09theory ged09runtype guktheory gukruntype)
    set(_extra "")
    # 7200, not the ~25 min an ORCA run takes on an idle machine: on a
    # release host orcaruntype reached 46 of its 49 contexts in 3600 s and
    # was killed, which reads as a failure although nothing had failed.
    set(_timeout 7200)
    if(_d MATCHES "^(ged|guk)")
      set(_extra --dedupe --jobs 4)   # half of an 8-core desk machine
    elseif(_d MATCHES "^(mopac|ned)")
      set(_extra --dedupe --jobs 3)
    elseif(_d MATCHES "^(crest|mlp)")
      set(_extra --jobs 3)
    endif()
    add_test(NAME dialogs_native_${_d}
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/dialogs/native_test.py
                     --dialog $<TARGET_FILE:ecce-dialog>
                     --py ${CMAKE_CURRENT_SOURCE_DIR}/scripts/codereg/${_d}.py
                     --dlg ${CMAKE_CURRENT_SOURCE_DIR}/scripts/codereg/${_d}.dlg
                     ${_extra})
    set_tests_properties(dialogs_native_${_d} PROPERTIES SKIP_RETURN_CODE 77
                         TIMEOUT ${_timeout} RUN_SERIAL TRUE)
  endforeach()

  # GROMACS's run control (#1483) has no wxPython twin: what the engine builds
  # from it, against md.gmxtask's keys.
  add_test(NAME dialogs_native_gromacsruntype
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/dialogs/gromacsruntype_test.py
                   --dialog $<TARGET_FILE:ecce-dialog>)

  # tests/verify -- the input-deck checker (#148).  Runs the real
  # scripts/parsers/verifyinput over decks captured from real runs and
  # checks what it says about each.  Weighted against FALSE ALARMS
  # rather than against misses: a user told their working deck is
  # broken stops believing the light, including the time it is right.
  # verifyinput needs only Python 3; the generator-warning checks still use Perl.
  #
  #     cd build-cmake && ctest -R verify --output-on-failure
  add_test(NAME verify
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/verify/run_tests.py
                   --build ${CMAKE_BINARY_DIR} --libssh $<BOOL:${LIBSSH_FOUND}>
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/verify)

  # Static: ask, write, read, show, for every code (#125).
  add_test(NAME capability_matrix
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/verify/capability_matrix_test.py)

  add_test(NAME inputgen_titles
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/inputgen/title_test.py)

  # An EGL-only Coin gets the surfaceless display, not an EGL X11 one (#237).
  if(ECCE_USE_COIN AND ECCE_GL_X11)
    add_test(NAME coin_egl_display COMMAND egl-display-check)
    set_tests_properties(coin_egl_display PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
  endif()

  # tests/look -- the colours that carry meaning (run states, checker
  # status) reach 4.5:1 against light and dark theme backgrounds (#210).
  #
  #     cd build-cmake && ctest -R look --output-on-failure
  add_test(NAME look_contrast
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/look/contrast.py)

  # Text in a window that has lost focus keeps its contrast (GTK :backdrop),
  # and disabled text still looks disabled (#210).  Compiles
  # tests/look/backdrop.C against this build; SKIPs without Xvfb or PIL.
  add_test(NAME look_backdrop
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/look/login_backdrop.py
                   backdrop ${CMAKE_BINARY_DIR}/look-backdrop
                   --libdir ${CMAKE_BINARY_DIR} --tag after)
  set_tests_properties(look_backdrop PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  # The offscreen renderer's .rgb output against ImageMagick and PIL (#231).
  # Needs `ninja render-rgb`, Xvfb, convert and PIL; SKIPs without them.
  add_test(NAME look_imageconv
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/look/imageconv.py
                   ${CMAKE_BINARY_DIR}/render-rgb)
  set_tests_properties(look_imageconv PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  add_test(NAME viewer_zoom_scene
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/viewer_zoom_test.py
                   ${CMAKE_BINARY_DIR}/viewer-scenes)
  set_tests_properties(viewer_zoom_scene PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  # Thumbnail / Save As renders shade an ESP surface like the canvas.
  # Needs `ninja viewer-scenes`, Xvfb and PIL; SKIPs without them.
  add_test(NAME look_offscreen_shading
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/look/offscreen_shading.py
                   ${CMAKE_BINARY_DIR}/viewer-scenes)
  set_tests_properties(look_offscreen_shading PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  # Sticks are thinner while normal-mode arrows are shown, normal again
  # when they are hidden (#227).  Needs `ninja viewer-scenes` and Xvfb.
  add_test(NAME look_nm_sticks
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/look/nm_sticks.py
                   ${CMAKE_BINARY_DIR}/viewer-scenes)
  set_tests_properties(look_nm_sticks PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  # At content scale 2 the viewer fills the canvas and wx clicks pick the
  # atom aimed at (#133, Retina).  Needs `ninja viewer-scenes` and Xvfb.
  add_test(NAME look_hidpi
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/look/hidpi.py
                   ${CMAKE_BINARY_DIR}/viewer-scenes)
  set_tests_properties(look_hidpi PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  # Per-pixel lighting of atoms and bonds changes the shading only: same
  # covered pixels, wireframe, selection, offscreen and MO blending (#210).
  # Needs `ninja viewer-scenes`, Xvfb and PIL; SKIPs in the vendored build.
  add_test(NAME look_perpixel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/look/perpixel.py
                   ${CMAKE_BINARY_DIR}/viewer-scenes)
  set_tests_properties(look_perpixel PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  # Beads: colour by chain or by type, radius, labels, picking, POV-Ray (#1202).
  # Needs `ninja viewer-scenes`, Xvfb and PIL.
  add_test(NAME beads_viewer
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/beads/beads_viewer_test.py
                   ${CMAKE_BINARY_DIR}/viewer-scenes)
  set_tests_properties(beads_viewer PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  # The saved DefaultStyle moves from the old default once (#227).
  add_test(NAME look_default_style
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/look/default_style.py)
  set_tests_properties(look_default_style PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  # Preferences > Colours: Jmol or classic element colours, the saved choice.
  add_test(NAME look_element_colours
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/look/elementcolours.py
                   --libdir ${CMAKE_BINARY_DIR})
  set_tests_properties(look_element_colours PROPERTIES TIMEOUT 300)

  # Run-state icons: flat and shaded both draw and differ (Preferences > Colours).
  add_test(NAME look_state_icons
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/look/stateicons.py
                   ${CMAKE_BINARY_DIR}/state-icons --libdir ${CMAKE_BINARY_DIR})
  set_tests_properties(look_state_icons PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  # The MO diagram's column headings do not overlap at docked widths.
  add_test(NAME look_modiagram_heads
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/look/modiagramheads.py
                   --libdir ${CMAKE_BINARY_DIR})
  set_tests_properties(look_modiagram_heads PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  # No two texts of the MO diagram overlap, and no level loses its name unsaid.
  add_test(NAME look_modiagram_labels
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/look/modiagramlabels.py
                   --libdir ${CMAKE_BINARY_DIR})
  set_tests_properties(look_modiagram_labels PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  # tests/guivalues -- memory sizes saved before the GB-everywhere change
  # (Megawords, Megabytes) are converted by GUIValues::load() before a
  # dialog or a generator reads them.  Needs g++ and libecceutil.a.
  #
  #     cd build-cmake && ctest -R guivalues --output-on-failure
  add_test(NAME guivalues
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/guivalues/run_tests.py
                   ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/guivalues)

  # tests/guivalues -- a detail value set in code is exported, so what a code
  # is asked to compute cannot depend on an uninitialised flag (#1367).
  add_test(NAME guivalue_export_flags
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/guivalues/export_flags_test.py
                   ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/guivalues)

  # tests/guivalues -- a value set by script is not replaced by the details
  # dialog's default batch (#1366).
  add_test(NAME guivalue_pinned
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/guivalues/pinned_test.py
                   ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/guivalues)

  # tests/apps -- the third tier: starts every INSTALLED wx-linked ECCE app
  # on a headless X server with software OpenGL (Xvfb + llvmpipe; broadway
  # cannot be used here because these apps link GLX for the Open Inventor
  # viewer), waits for a window, and watches it for a few seconds.  That is
  # the shape of the wx3.2/GTK3 bugs this port keeps hitting -- #78 crashed
  # during construction, the layout-reentrancy class crashes after Show()
  # returns -- and nothing else in the tree notices either.
  #
  # This one tests /opt/ecce, NOT the build tree, so package and install
  # before trusting a green run.  It SKIPs with nothing installed, no Xvfb,
  # or an install whose Version differs from this tree's.  See tests/apps/README.md.
  #
  #     cd build-cmake && ctest -R apps --output-on-failure
  add_test(NAME apps
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/run_tests.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  # Generous: 20 apps x (window wait + settle), plus broker startup.
  set_tests_properties(apps PROPERTIES TIMEOUT 2700 SKIP_RETURN_CODE 77)
  # Builder Add Structure from File on PDB/XYZ/CAR and on missing paths,
  # through the installed builder's ECCE_TEST_IMPORT hook.
  add_test(NAME apps_import
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/import_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_import PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # Every viewer frame is opaque in the background preference while a large
  # PDB loads (#999), through ECCE_TEST_IMPORT and ECCE_TEST_RENDER_CORNER.
  add_test(NAME apps_render_alpha
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/render_alpha_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_render_alpha PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)

  # #1427: Cartoon chosen a second time must not crash the Builder.
  add_test(NAME apps_cartoon_twice
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/cartoon_twice_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_cartoon_twice PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  # A Builder is marked modified only by its own edits, not by another
  # tab's load (#1307).
  add_test(NAME apps_builder_dirty_scope
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_dirty_scope_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_dirty_scope PROPERTIES TIMEOUT 1800
                       SKIP_RETURN_CODE 77)
  # A save never touches a submitted or finished calculation (#1138).
  add_test(NAME apps_builder_save_readonly
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_save_readonly_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_save_readonly PROPERTIES TIMEOUT 1200
                       SKIP_RETURN_CODE 77)
  # A save that only moves atoms keeps a Ready calculation Ready (#1580).
  add_test(NAME apps_builder_keep_ready
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_keep_ready_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_keep_ready PROPERTIES TIMEOUT 1200
                       SKIP_RETURN_CODE 77)
  # Builder > Tools > Dock Floating Panels returns panels to an emptied dock
  # (#53), through the builder's ECCE_TEST_DOCK hook.
  add_test(NAME apps_dock
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/dock_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_dock PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  # A floating panel docks without Ctrl only on the right (#1215).
  add_test(NAME apps_dock_ctrl
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/dock_ctrl_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_dock_ctrl PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  # MOs panel Spin Density view: largest-spin atom, per-element sums, Show on
  # structure colours and their restore (#616).
  add_test(NAME apps_spin_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/spin_panel_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_spin_panel PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  # Organizer Import Calculation from Output File, ECCE_TEST_CALCIMPORT hook.
  add_test(NAME apps_calcimport
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/calcimport_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_calcimport PROPERTIES TIMEOUT 1200
                       SKIP_RETURN_CODE 77)
  # Import as Calculation on a listed local file, importfile hook (#1092).
  add_test(NAME apps_import_file
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/import_file_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_import_file PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # The same on a whole old run folder: submit script, two codes (#1085).
  add_test(NAME apps_import_folder
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/import_folder_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_import_folder PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # MOPAC normal modes of an imported output sit on the stored atoms and the
  # Builder draws a symmetric ammonia umbrella (#369).
  add_test(NAME apps_mopac_import_modes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/mopac_import_modes_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_mopac_import_modes PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Organizer File > Open Example Calculations: the shipped examples import
  # with their properties; ECCE_TEST_ORGANIZER "examples".
  add_test(NAME apps_examples
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/examples_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_examples PROPERTIES TIMEOUT 1800
                       SKIP_RETURN_CODE 77)
  # The first start after an upgrade replaces the flat example projects.
  add_test(NAME apps_examples_upgrade
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/examples_upgrade_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_examples_upgrade PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # A flat project the upgrade kept for the user's calculations is theirs.
  add_test(NAME apps_examples_upgrade_kept
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/examples_upgrade_kept_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_examples_upgrade_kept PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Every General Chemistry example opens in the Viewer, for a new user and
  # after the top-up of a 9.7 copy: the students' first use of ECCE.
  foreach(_arm fresh upgrade)
    add_test(NAME apps_genchem_open_${_arm}
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/genchem_open_test.py
                     --arm ${_arm}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
    set_tests_properties(apps_genchem_open_${_arm} PROPERTIES TIMEOUT 7200
                         SKIP_RETURN_CODE 77 LABELS long)
  endforeach()
  # The same top-up for a 9.6.1 user, whose copies carry no stamp (v9.6.1).
  add_test(NAME apps_genchem_open_upgrade_96
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/genchem_open_test.py
                   --arm upgrade --from 1d815fb1512f94f51cdbdeb8a979b73d75c9baf8
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_genchem_open_upgrade_96 PROPERTIES TIMEOUT 7200
                       SKIP_RETURN_CODE 77 LABELS long)
  # The common case: no copy changed, so all six Lewis copies and the topic
  # folder go (a1c806284 = 9.7.4).
  add_test(NAME apps_genchem_open_upgrade_untouched
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/genchem_open_test.py
                   --arm upgrade --untouched
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_genchem_open_upgrade_untouched PROPERTIES TIMEOUT 7200
                       SKIP_RETURN_CODE 77 LABELS long)
  # A 9.4 user's state (local data, per-user data server, own server) after
  # the upgrade; skips (77) unless ECCE_TEST_OLD_HOME/ECCE_TEST_OLD_WRAPPERS
  # point at an installed 9.4.
  add_test(NAME apps_upgrade_94
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/upgrade_94_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_upgrade_94 PROPERTIES TIMEOUT 1200
                       SKIP_RETURN_CODE 77)
  # A user of 9.7.0, before every code was a pack: the folder and data are made
  # from its commit; going back needs an installed 9.7.0 (ECCE_TEST_OLD_HOME).
  add_test(NAME apps_upgrade_97
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/upgrade_97_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_upgrade_97 PROPERTIES TIMEOUT 2400
                       SKIP_RETURN_CODE 77)
  # The pre-parsed copies of the examples agree with a parse (#448).
  add_test(NAME apps_examples_preparsed
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/examples_preparsed_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_examples_preparsed PROPERTIES TIMEOUT 3600
                       SKIP_RETURN_CODE 77)
  # A refused stored copy says which check refused it (#1392).
  add_test(NAME apps_examples_refusal
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/examples_refusal_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_examples_refusal PROPERTIES TIMEOUT 1800
                       SKIP_RETURN_CODE 77)
  # No stored copy carries the preparsing machine's paths (#888).
  add_test(NAME apps_examples_stored_paths
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/examples_stored_paths_test.py)
  # Every shipped ORCA example output carries its MOs (#1435).
  add_test(NAME apps_examples_orca_mos
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/examples_orca_mos_test.py)
  # A stored results.h5 keeps the orbitals its Props/MO holds (#1282).
  add_test(NAME apps_examples_stored_orbitals
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/examples_stored_orbitals_test.py)
  # Every stored geometry trace fits its structure's atoms (#920).
  add_test(NAME apps_examples_geomtrace
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/examples_geomtrace_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  # What an example's note says about its dipole moment matches DIPOLE.
  add_test(NAME apps_examples_dipole_notes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/examples_dipole_notes_test.py)
  # Structure Library > Ligands attach to a metal's nub in the Builder
  # (ECCE_BUILDER_SCRIPT select/selectnub/libatom/bonds).
  add_test(NAME apps_ligands
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/ligands_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_ligands PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Geometry Constraints in the Builder, Ctrl+click, dummy atoms (#306).
  add_test(NAME apps_builder_constraints
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_constraints_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_constraints PROPERTIES TIMEOUT 1500
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_builder_counterpoise
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_counterpoise_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_counterpoise PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Tools > Fragments: made from a selection, edited, undone, saved (#252).
  add_test(NAME apps_builder_fragments_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_fragments_panel_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_fragments_panel PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # The column's sashes move Build's edges and release the mouse.
  add_test(NAME apps_builder_sash
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_sash_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_sash PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # A cell shows its boundary atoms at every equivalent position, display
  # only, and a crystal's box starts at the origin (#859).
  add_test(NAME apps_packing_cells
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/packing_cells_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_packing_cells PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # The Unit Cell panel on a silicon cell relaxation: references, stress (#702).
  add_test(NAME apps_unit_cell
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/unit_cell_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_unit_cell PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Coordination polyhedra: octahedral complex, silicate tetrahedra, a
  # perovskite cell with its boundary octahedra, a skewed cell, a tiny cell
  # two calculations in one Builder, Invert Selection and Nubs (#1432).
  # Lattice planes of the Periodic Builder panel (#992).
  add_test(NAME apps_lattice_planes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/plane_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_lattice_planes PROPERTIES TIMEOUT 1200
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_polyhedra_octahedral
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/polyhedra_test.py
                   --build ${CMAKE_BINARY_DIR} --case co
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_polyhedra_octahedral PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_polyhedra_silicate
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/polyhedra_test.py
                   --build ${CMAKE_BINARY_DIR} --case si
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_polyhedra_silicate PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_polyhedra_perovskite
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/polyhedra_test.py
                   --build ${CMAKE_BINARY_DIR} --case srtio3
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_polyhedra_perovskite PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_polyhedra_skewed
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/polyhedra_test.py
                   --build ${CMAKE_BINARY_DIR} --case skewed
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_polyhedra_skewed PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_polyhedra_tiny_cell
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/polyhedra_test.py
                   --build ${CMAKE_BINARY_DIR} --case tiny
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_polyhedra_tiny_cell PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_polyhedra_contexts
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/polyhedra_test.py
                   --build ${CMAKE_BINARY_DIR} --case contexts
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_polyhedra_contexts PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_polyhedra_invert
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/polyhedra_test.py
                   --build ${CMAKE_BINARY_DIR} --case invert
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_polyhedra_invert PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_polyhedra_nub
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/polyhedra_test.py
                   --build ${CMAKE_BINARY_DIR} --case nub
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_polyhedra_nub PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # The Builder's new element chooser (#222) and the old popup it replaces
  # by default, driven headless with the tree's builder binary.
  add_test(NAME apps_builder_chooser
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/builder/chooser_drive.py
                   $<TARGET_FILE:builder> ${CMAKE_BINARY_DIR}/chooser-drive
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  # Disabled until the driver reaches the Builder's script gate (#222).
  set_tests_properties(apps_builder_chooser PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77 DISABLED TRUE)
  # The Calculation Editor is not frozen (no black areas) while the Code
  # Change question is open (#308).
  add_test(NAME apps_calced_code_change
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/calced_code_change_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_calced_code_change PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Switching every Calculation Editor code button must keep the editor alive.
  add_test(NAME apps_calced_code_switch
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/calced_code_switch_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_calced_code_switch PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Theory/Runtype Details buttons are enabled on open as after re-choosing
  # (#427).
  # gui/guiw leave a dependent field's sensitivity to the dialog (#1111).
  add_test(NAME apps_calced_script_solvation
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/calced_script_solvation_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_calced_script_solvation PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # The basis window of an editor without a Set-up tab follows each change.
  add_test(NAME apps_calced_basis_window
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/calced_basis_window_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_calced_basis_window PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # The Notes row shows a long note in full at any width (#1445).
  add_test(NAME apps_calced_notes_row
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/calced_notes_row_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_calced_notes_row PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # A run type change keeps the Theory Details values (#1379).
  add_test(NAME apps_calced_runtype_keeps_theory
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/calced_runtype_keeps_theory_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_calced_runtype_keeps_theory PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_calced_details_enabled
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/calced_details_enabled_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_calced_details_enabled PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # A run type with no details panel must not open an empty Details dialog:
  # the button is disabled and the handler refuses (#676).
  add_test(NAME apps_calced_details_guard
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/calced_details_guard_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_calced_details_guard PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # A stored unrestricted singlet stays unrestricted after Theory Details + OK.
  add_test(NAME apps_calced_singlet_unrestricted
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/calced_singlet_unrestricted_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_calced_singlet_unrestricted PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Details dialogs show no internal setting keys as tooltips (self-contained).
  add_test(NAME apps_details_tooltip
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/details_tooltip_test.py)
  set_tests_properties(apps_details_tooltip PROPERTIES TIMEOUT 300
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_calced_nosym
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/calced_nosym_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_calced_nosym PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # What the editor waits for and starts until its window shows (#628).
  add_test(NAME apps_calced_start
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/calced_start_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_calced_start PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Save asks before regenerating an input that was edited by hand (#622).
  add_test(NAME apps_calced_hand_edit
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/calced_hand_edit_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_calced_hand_edit PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # A series made from an editor-saved template is not a hand edit (#1376).
  add_test(NAME apps_calced_series_not_edited
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/calced_series_not_edited_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_calced_series_not_edited PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # New calculation from a scan point has the settings, not the files (#1457).
  add_test(NAME apps_scan_point_calc_settings
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/scan_point_calc_settings_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_scan_point_calc_settings PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Saving regenerates each code's deck byte for byte as stored (DeckWriter,
  # #621) and starts at most two commands per Save (#940).
  add_test(NAME apps_deck_regen
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/deck_regen_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_deck_regen PROPERTIES TIMEOUT 1200
                       SKIP_RETURN_CODE 77)
  # No input for a structure reduced to its symmetry-unique atoms (#1542).
  add_test(NAME apps_irreducible_deck
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/irreducible_deck_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_irreducible_deck PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # New Series from This (Organizer hook newseries, #621).
  add_test(NAME apps_new_series
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/new_series_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_new_series PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Tools > New Calculations in Another Code (hooks anothercode, #1037).
  add_test(NAME apps_another_code
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/another_code_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_another_code PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Follow-up Calculations > Refine Ensemble with ECCE-QM (hook refineensemble, #1590).
  add_test(NAME ecceqm_refine_organizer
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/ecceqm_refine_organizer_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(ecceqm_refine_organizer PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # The details pane refreshes after a Viewer tab closes (#1237); the Viewer
  # must really open (#1350).
  add_test(NAME apps_refresh_after_viewer
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/refresh_after_viewer_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_refresh_after_viewer PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # The desk is drawn after a minimize and restore (#1339).
  add_test(NAME apps_desk_restore
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/desk_restore_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_desk_restore PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # dialoginfo names an open modal dialog, the .xyz units prompt (#1132).
  add_test(NAME apps_dialoginfo_modal
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/dialoginfo_modal_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_dialoginfo_modal PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Docking set-up: Open File... beside both pickers (hook docksetup, #1399).
  add_test(NAME apps_dock_setup_open
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/dock_setup_open_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_dock_setup_open PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Docking set-up: a second docking in the same project (hook docksetup, #1450).
  add_test(NAME apps_dock_setup_name
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/dock_setup_name_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_dock_setup_name PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Add Hydrogens finishes a crystal structure, leaving no open bonds (#1443).
  add_test(NAME apps_addh_structure
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/addh_structure_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_addh_structure PROPERTIES TIMEOUT 1500
                       SKIP_RETURN_CODE 77)
  # The calculation Docking set-up makes is drawn with its bonds (#1419).
  add_test(NAME apps_dock_setup_bonds
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/dock_setup_bonds_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_dock_setup_bonds PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Details pane fills before the slow parts (hook refreshtimes, #1237).
  add_test(NAME apps_refresh_timing
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/refresh_timing_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_refresh_timing PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # ecce-series: one setup, several structures (ORCA, G16, ECCE-QM; #621).
  add_test(NAME series_cli
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/series/series_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/series)
  set_tests_properties(series_cli PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  # A finished calculation without ecce:progress gets one from its stored
  # output (#284): CalcMgr::backfillProgress.
  add_test(NAME apps_progress_backfill
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/progress_backfill_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_progress_backfill PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Run Mgmt > Re-Parse Outputs (#651): properties from the stored outputs,
  # state and dates kept.
  add_test(NAME apps_reparse_outputs
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/reparse_outputs_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_reparse_outputs PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Compare between GROMACS runs in studies of an imported example set (#560).
  add_test(NAME apps_md_compare_examples
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/md_compare_examples_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_md_compare_examples PROPERTIES TIMEOUT 1800
                       SKIP_RETURN_CODE 77)
  # Preferences > Advanced switches reach started programs (#307).
  add_test(NAME apps_advanced_prefs
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/advanced_prefs_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_advanced_prefs PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Remembered ssh servers log in on a worker; the window draws first (#1272).
  add_test(NAME apps_start_slow_ssh_server
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/start_slow_ssh_server_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_start_slow_ssh_server PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Preferences > Codes hides unticked codes from new calculations (#1049).
  add_test(NAME apps_code_choice
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/code_choice_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_code_choice PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Seeds (#953): Preferences > Seed, File > New, Tools, Seed Editor.
  add_test(NAME apps_seed_organizer
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/seed_organizer_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_seed_organizer PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_code_choice_calced
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/code_choice_calced_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_code_choice_calced PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Preferences > Data and the Add Server dialog (#767).
  add_test(NAME apps_prefs_data
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/prefs_data_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_prefs_data PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Added ECCE servers as Organizer roots, with their own login (#767).
  add_test(NAME apps_server_roots
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/server_roots_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_server_roots PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # The viewer's software/hardware GL path and its measure labels (#566).
  add_test(NAME apps_gl_path
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/gl_path_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_gl_path PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Organizer summary panel: molecule and basis fields of a data-server
  # and of a local-data calculation, ECCE_TEST_ORGANIZER "summary".
  add_test(NAME apps_summary
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/summary_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_summary PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # The summary's Progress box (#284): running from the stored snapshot and
  # from a live one, completed, never launched; ECCE_TEST_ORGANIZER.
  add_test(NAME apps_progress_box
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/progress_box_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_progress_box PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Tools > Compare Forces: selection, shared CLI and dialog.
  add_test(NAME apps_compare_forces
    COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/compare_forces_test.py)
  set_tests_properties(apps_compare_forces PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # Tools > Compare Energies (#573): the hook and the dialog.
  add_test(NAME apps_compare_energies
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/compare_energies_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_compare_energies PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Builder and Calculation Editor as windows of the Organizer's process,
  # ECCE_ONE_PROCESS=1 (#983).
  # The tabbed window (layouts, tabs, tools) in six ctests of under 30 min
  # each (ECCE_TABS_PART, #1253) and the core start/Quit checks.
  foreach(part 1 2 3 4 5 6)
    add_test(NAME apps_organizer_one_process_tabs${part}
             COMMAND ${CMAKE_COMMAND} -E env ECCE_TABS_ONLY=1 ECCE_TABS_PART=${part}
                     ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/one_process_test.py
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
    set_tests_properties(apps_organizer_one_process_tabs${part} PROPERTIES
                         TIMEOUT 1800 SKIP_RETURN_CODE 77)
  endforeach()
  add_test(NAME apps_organizer_one_process_core
           COMMAND ${CMAKE_COMMAND} -E env ECCE_CORE_ONLY=1
                   ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/one_process_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_one_process_core PROPERTIES TIMEOUT 3300
                       SKIP_RETURN_CODE 77)
  # Closing a Viewer tab must not paint an empty window (#1349).
  add_test(NAME apps_tab_close_blank
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/tab_close_blank_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_tab_close_blank PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # 35 Viewer tabs opened and closed in one Organizer: each canvas is its
  # own Coin cache context (macOS crashed at the 30th).
  add_test(NAME apps_many_viewer_tabs
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/many_viewer_tabs_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_many_viewer_tabs PROPERTIES TIMEOUT 1800
                       SKIP_RETURN_CODE 77)
  # The Editor beside a structure not saved yet: shows the code, no crash.
  add_test(NAME apps_unsaved_structure_editor
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/unsaved_structure_editor_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_unsaved_structure_editor PROPERTIES TIMEOUT 300
                       SKIP_RETURN_CODE 77)
  # Closing the window asks Quit ECCE whatever tab is in front (#1291).
  add_test(NAME apps_close_asks
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/close_asks_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_close_asks PROPERTIES TIMEOUT 1800
                       SKIP_RETURN_CODE 77)
  # The same under a window manager, and no edit lost by the way (#1291).
  add_test(NAME apps_close_keeps_edits
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/close_keeps_edits_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_close_keeps_edits PROPERTIES TIMEOUT 1800
                       SKIP_RETURN_CODE 77)
  # The basis panel's contraction editor and exponents view (#1063).
  add_test(NAME apps_basis_contractions
           COMMAND ${CMAKE_COMMAND} -E env ECCE_CONTRACTIONS_ONLY=1
                   ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/one_process_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_basis_contractions PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # A second start brings the running window to the front (#1069).
  add_test(NAME apps_organizer_single_instance
           COMMAND ${CMAKE_COMMAND} -E env ECCE_SINGLE_ONLY=1
                   ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/one_process_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_single_instance PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # The Launch button opens the editor's Launch panel (#1269).
  add_test(NAME apps_launch_button
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/launch_button_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_launch_button PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Other tabs work while a launch waits on a slow remote command (#1390).
  add_test(NAME apps_launch_tabs_free
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/launch_tabs_free_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_launch_tabs_free PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Another machine moves the Launch panel's rows on the screen too.
  add_test(NAME apps_launch_rows
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/launch_rows_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_launch_rows PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # The preview of a new calculation uses the basis set not yet saved.
  add_test(NAME apps_unsaved_basis_preview
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/unsaved_basis_preview_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_unsaved_basis_preview PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # The editor's Launch button launches again after a failed launch (#1391).
  add_test(NAME apps_launch_button_after_failure
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/launch_button_after_failure_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_launch_button_after_failure PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # The release workflow scripts W1-W6 (wiki Release-9.6.0) in one run;
  # launches real jobs, so label long.
  add_test(NAME releaseround
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/releaseround/run_round.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/releaseround)
  # No skip code: a round that could not run must not look like a pass.
  set_tests_properties(releaseround PROPERTIES TIMEOUT 9000 LABELS long)
  # Busy cursor, status line and slow-start window while a tool starts (#1071).
  add_test(NAME apps_organizer_tool_start
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_tool_start_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_tool_start PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Separate tool programs (ECCE_ONE_PROCESS=0): a Viewer beside a Builder,
  # two starts in one batch, Quit (#1106).
  add_test(NAME apps_separate_viewer
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/separate_viewer_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_separate_viewer PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Two close requests before the Quit dialog is answered (#291).
  add_test(NAME apps_organizer_close
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_close_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_close PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # A calculation without propertyCollection/runLogDocument in its
  # .ecce-meta must not end the Organizer (#489).
  add_test(NAME apps_organizer_bad_meta
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_bad_meta_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_bad_meta PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # A folder of 200 calculations lists them all in reasonable time (#675).
  add_test(NAME apps_organizer_big_folder
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_big_folder_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_big_folder PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Requests to the data server per calculation of an opened folder (#675).
  add_test(NAME apps_organizer_server_requests
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_server_requests_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_server_requests PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Two users open an example set on one data server (#193, #569).
  add_test(NAME apps_examples_server
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/examples_server_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_examples_server PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # The window's pauses with 300 calculations and a slow machine (#628).
  add_test(NAME apps_organizer_stalls
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_stalls_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_stalls PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # The window's pauses while a large output is imported and opened (#628).
  add_test(NAME apps_large_result_stalls
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/large_result_stalls_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_large_result_stalls PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Cancel while an output is read for an import (#628).
  foreach(_program organizer builder)
    add_test(NAME apps_import_cancel_${_program}
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/import_cancel_test.py ${_program}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
    set_tests_properties(apps_import_cancel_${_program} PROPERTIES TIMEOUT 900
                         SKIP_RETURN_CODE 77)
  endforeach()
  # Every action that asks a machine that is slow, or never answers (#628).
  add_test(NAME apps_remote_stalls_slow
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/remote_stalls_test.py slow
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_remote_stalls_slow PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_remote_stalls_silent
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/remote_stalls_test.py silent
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_remote_stalls_silent PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # A removal or the session's end during the wait for a login (#780).
  add_test(NAME apps_login_wait_notices
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/login_wait_notices_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_login_wait_notices PROPERTIES TIMEOUT 1500
                       SKIP_RETURN_CODE 77)
  # The same through a central server's broker, and another user's (#193).
  add_test(NAME apps_login_wait_notices_central
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/login_wait_notices_test.py
                   --central
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_login_wait_notices_central PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # A node whose folder was renamed outside ECCE says so (#683).
  add_test(NAME apps_organizer_missing_node
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_missing_node_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_missing_node PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # A calculation with no code shows the overview, not the property table.
  add_test(NAME apps_organizer_codeless_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_codeless_panel_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_codeless_panel PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Stored DirDyVTST/Polyrate/Amica calculations still list (#873).
  add_test(NAME apps_organizer_retired_codes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_retired_codes_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_retired_codes PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Workflows (#341): steps linked by carried geometry, the view's labels.
  add_test(NAME apps_workflow
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/workflow_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_workflow PROPERTIES TIMEOUT 1200
                       SKIP_RETURN_CODE 77)
  # Archived workflows still open when their files cannot be written (#952).
  add_test(NAME apps_workflow_readonly
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/workflow_test.py --readonly-only
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_workflow_readonly PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Protonation Sites recipe: CREST's launch check and the protomer after it (#851).
  add_test(NAME apps_workflow_protonation
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/workflow_test.py --protonation-only
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_workflow_protonation PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Auto-run and the box play button (#736).
  add_test(NAME apps_workflow_autorun
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/workflow_test.py --autorun-only
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_workflow_autorun PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # The Workflows example set imports as a workflow session (#341).
  add_test(NAME apps_examples_workflow
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/examples_workflow_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_examples_workflow PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Every step and link of each workflow.txt arrives, fresh and on update (#954).
  add_test(NAME apps_examples_workflow_steps
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/examples_workflow_steps_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_examples_workflow_steps PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Modal dialogs are shown without the busy cursor and presented
  # (ewxModalGuard); ECCE_DEBUG_MODAL.
  add_test(NAME apps_modal_guard
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/modal_guard_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_modal_guard PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Windows keep painting under a headless gnome-shell's Xwayland (GTK 3
  # frame sync off, ewxModalGuard); skips without gnome-shell.
  add_test(NAME apps_xwayland_paint
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/xwayland_paint_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_xwayland_paint PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # The same on Xvfb with a stand-in compositor that never answers frame
  # sync (#1249): the Starting window and the Viewer tab still paint.
  add_test(NAME apps_frame_sync_x11
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/frame_sync_x11_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_frame_sync_x11 PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Preferences > Colours run-state icon style reaches the Organizer's tree.
  add_test(NAME apps_state_icon_style
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/state_icon_style_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_state_icon_style PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # The project table's Progress column (#284): stored and live snapshots.
  add_test(NAME apps_progress_table
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/progress_table_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_progress_table PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # The Viewer button keeps its place in every run state (#1088).
  add_test(NAME apps_viewer_button_states
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/viewer_button_states_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_viewer_button_states PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # A box placed in the Builder survives into the Calculation Editor (#1410).
  add_test(NAME apps_vina_box_kept
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/vina_box_kept_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_vina_box_kept PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # The Poses panel says why it is empty (#1407).
  add_test(NAME apps_poses_empty
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/poses_empty_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_poses_empty PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # The Poses panel keeps its share of the window (#1413): the shipped
  # acetylcholinesterase + huprine example at 1366x768.
  add_test(NAME apps_poses_pane_width
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/poses_pane_width_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_poses_pane_width PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Out of contact and the folding Progress box (#284): state icons, the
  # greyed box and its actions, the amber table cell, the remembered fold.
  add_test(NAME apps_progress_contact
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/progress_contact_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_progress_contact PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # A job notice reaching the calculation panel after its tree item was
  # deleted (#1431).
  add_test(NAME apps_context_panel_item
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/context_panel_item_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_context_panel_item PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # The Quantum ESPRESSO tutorial (help/src/qe-first-calculation.md) replayed
  # in the real apps: silicon scf and a water relax, run by pw.x through the
  # Launcher and the job monitor, checked against pw.x on a hand-written deck.
  add_test(NAME apps_qe_walkthrough
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/qe_walkthrough_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_qe_walkthrough PROPERTIES TIMEOUT 3000
                       SKIP_RETURN_CODE 77)

  # The first ECCE-MD and ECCE-PW calculation of a new user, nothing registered.
  add_test(NAME apps_builtin_walkthrough
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builtin_walkthrough_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builtin_walkthrough PROPERTIES TIMEOUT 1800
                       SKIP_RETURN_CODE 77)

  # A lattice made in the Builder reaches a crystal code's calculation (Save
  # enabled, cell stored, editor ready); the editor's log takes extra height.
  add_test(NAME apps_crystal_lattice_save
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/crystal_lattice_save_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_crystal_lattice_save PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # The Builder with a calculation's MOs panel open in every panel layout,
  # on a 1366x768 screen: viewer and panel on screen and inside the window.
  add_test(NAME apps_panel_layouts
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/panel_layouts_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_panel_layouts PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # The same table and list rows on a 1920x1080 screen.
  add_test(NAME apps_panel_layouts_large
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/panel_layouts_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_panel_layouts_large PROPERTIES TIMEOUT 900
                       ENVIRONMENT "ECCE_LAYOUT_SCREEN=1920x1080x24;ECCE_LAYOUT_MODES=detail,default"
                       SKIP_RETURN_CODE 77)

  # The Density Map panel of a long molecule, zoomed and panned (#1433).
  add_test(NAME apps_densitymap_long_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/densitymap_long_panel_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_densitymap_long_panel PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # A side column width set by the user is kept through every property panel
  # switch at 1366x768 and 1024x600; wider panels scroll (#843).
  add_test(NAME apps_property_width
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/property_width_test.py
                   --png ${CMAKE_CURRENT_BINARY_DIR}/property_width
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_property_width PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # The Reaction Energies panel (#419): differences in every unit, and no
  # numbers when basis set or density fitting (#1472) differ.
  add_test(NAME apps_rxn_energies_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/rxn_energies_panel_test.py --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_rxn_energies_panel PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # The Builder on an ECCE-QM calculation (fixture from the bundled engine):
  # MOs panel present, MO Diagram not offered; an ORCA calculation as control.
  add_test(NAME apps_ecceqm_builder
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/ecceqm_builder_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_ecceqm_builder PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # The Builder opens a calculation when wxbuilder.ini is from an older
  # version: no modal before the frame exists (#605).
  add_test(NAME apps_builder_upgrade
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_upgrade_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_upgrade PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)

  # The Relaxed Scan panel's Show Graph/Table choice (#584).
  add_test(NAME apps_scan_view
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/scan_view_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_scan_view PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # Relaxed Scan and IRC Path: the Options fold, narrow panes, GDK_SCALE 2 (#1232).
  add_test(NAME apps_scan_options_fold
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/scan_options_fold_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_scan_options_fold PROPERTIES TIMEOUT 1500 SKIP_RETURN_CODE 77)

  # runScript fails on a script line the Builder does not know (#1361).
  add_test(NAME apps_script_unknown_command
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/script_unknown_command_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_script_unknown_command PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)

  # Scan and trace steps keep every atom in view (#832).
  add_test(NAME apps_h2_far_atoms
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/h2_far_atoms_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_h2_far_atoms PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # Relaxed Scan panel, new calculation from a point, constraints delete (#393, #1377).
  add_test(NAME apps_scan_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/scan_panel_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_scan_panel PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # One energy unit, followed by every open panel (#520).
  add_test(NAME apps_energy_unit_follow
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/energy_unit_follow_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_energy_unit_follow PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # The panels name the scan/IRC point their data belongs to (#1231).
  foreach(_case g16irc orcairc scan)
    add_test(NAME apps_path_point_notes_${_case}
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/path_point_notes_test.py
                     --build ${CMAKE_BINARY_DIR} --case ${_case}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
    set_tests_properties(apps_path_point_notes_${_case} PROPERTIES TIMEOUT 600
                         SKIP_RETURN_CODE 77)
  endforeach()

  # Fit Morse and Compare in the Relaxed Scan panel equal ecce-morse (#858).
  add_test(NAME apps_morse_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/morse_panel_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_morse_panel PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # The Relaxed Scan panel on an ECCE-QM scan (#450): engine output through
  # ecceqm.parse into the panel.
  if(ECCE_BUILD_QM)
    add_test(NAME apps_ecceqm_scan_panel
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/ecceqm_scan_panel_test.py
                     --build ${CMAKE_BINARY_DIR}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
    set_tests_properties(apps_ecceqm_scan_panel PROPERTIES TIMEOUT 900
                         SKIP_RETURN_CODE 77)
    # IRC playback: the shown MO follows the path by overlap (#757).
    add_test(NAME apps_ecceqm_irc_follow
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/ecceqm_irc_follow_test.py
                     --build ${CMAKE_BINARY_DIR}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
    set_tests_properties(apps_ecceqm_irc_follow PROPERTIES TIMEOUT 900
                         SKIP_RETURN_CODE 77)
  endif()

  # The Rigid Scan panel on a stored ECCE-QM Energy scan (#1592).
  add_test(NAME apps_ecceqm_rigid_scan_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/ecceqm_rigid_scan_panel_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_ecceqm_rigid_scan_panel PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # CREST ensemble around an ion grouped by coordination pattern (#682).
  add_test(NAME apps_ensemble_patterns
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/ensemble_patterns_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_ensemble_patterns PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Displacement section of the Geometry Trace panel against the CLI (#701).
  add_test(NAME apps_displacement_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/displacement_panel_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_displacement_panel PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Take Coordinates From... with a stored calculation's final geometry (#620).
  add_test(NAME apps_takecoords_calc
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/takecoords_calc_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_takecoords_calc PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Thermochemistry panel against ecce-thermo (#692).
  add_test(NAME apps_thermo_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/thermo_panel_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_thermo_panel PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Energy Calculator H, G and S at a chosen temperature (#1044).
  add_test(NAME apps_thermo_temperature
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/thermo_temperature_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_thermo_temperature PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Compare Energies > Reaction overview: chart data equals ecce-thermo (#709).
  add_test(NAME apps_reaction_overview
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/reaction_overview_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_reaction_overview PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # One delta G in the Energy Calculator and the Reaction overview, equal to
  # the stored ORCA Gibbs energies (#1512).
  add_test(NAME apps_gibbs_one_reaction
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/gibbs_one_reaction_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_gibbs_one_reaction PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Rate box of a workflow and rates in the Reaction overview equal ecce-rate (#872).
  add_test(NAME apps_rate_gui
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/rate_gui_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_rate_gui PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Reaction overview energy profile: no label touches a line or another label.
  add_test(NAME apps_reaction_profile_layout
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/reaction_profile_layout_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_reaction_profile_layout PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Fragment analysis recipe and Fragment orbitals box equal ecce-fragorb (#201).
  add_test(NAME apps_fragorb_gui
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/fragorb_gui_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_fragorb_gui PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Fragment-orbital interaction diagram: GUI equals ecce-fragorb diagram, no label overlap (#201).
  add_test(NAME apps_fragorb_diagram
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/fragorb_diagram_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_fragorb_diagram PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Density of States (OPDOS) panel on Cr(CO)6: integrated OPDOS at the HOMO equals the A-B overlap population (#171).
  add_test(NAME apps_opdos_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/opdos_panel_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_opdos_panel PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # SCF Process panel on the steps of a water run (#1199).
  add_test(NAME apps_scf_process
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/scf_process_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_scf_process PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # #704: the curves by element, shell and site in the Band Structure panel.
  add_test(NAME apps_band_split_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/band_split_panel_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_band_split_panel PROPERTIES TIMEOUT 300
                       SKIP_RETURN_CODE 77)
  # #704: Compare With... of the charge panel of two periodic cells.
  add_test(NAME apps_charge_difference_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/charge_difference_panel_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_charge_difference_panel PROPERTIES TIMEOUT 300
                       SKIP_RETURN_CODE 77)
  # The Mulliken panel's atom colours on water, C2 and He from genchem.
  add_test(NAME apps_charge_colours
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/charge_colours_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_charge_colours PROPERTIES TIMEOUT 300
                       SKIP_RETURN_CODE 77)
  # Band Structure panel on silicon from ecce-pw's own output (#1188).
  add_test(NAME apps_band_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/band_panel_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_band_panel PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Every property panel with a plot at 1366 x 768: the plot can be read (#1225).
  add_test(NAME apps_plot_panels
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/plot_panels_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_plot_panels PROPERTIES TIMEOUT 1800
                       SKIP_RETURN_CODE 77)

  # ecce-thermo --reactions: reaction overview data (#709).
  add_test(NAME apps_thermo_reactions
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/thermo_reactions_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_thermo_reactions PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Organizer File > Export > Supporting Information (#625).
  add_test(NAME apps_si_export
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/si_export_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_si_export PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # The counted-check helper itself: a script that checks nothing fails
  # (#1309).  Needs no install, no display and no services.
  add_test(NAME apps_checks_helper
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/checks_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_checks_helper PROPERTIES TIMEOUT 120
                       SKIP_RETURN_CODE 77)

  # Exclude a calculation with a reason (#617).
  add_test(NAME apps_exclude
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/exclude_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_exclude PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Organizer right-click menus and project table columns (#805).
  add_test(NAME apps_organizer_menus
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_menus_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_menus PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Duplicate with Final Geometry after a band; the items of a table row's menu.
  add_test(NAME apps_table_row_menu
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/table_row_menu_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_table_row_menu PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # SSH folder root: the right-click menu on a slow link (#1273).
  add_test(NAME apps_ssh_root_menu
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/ssh_root_menu_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_ssh_root_menu PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Selecting an SSH folder lists it off the GUI thread (#1220).
  add_test(NAME apps_ssh_listing_async
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/ssh_listing_async_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_ssh_listing_async PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # The work per calculation of an SSH folder's table (#1299).
  add_test(NAME apps_ssh_folder_table
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/ssh_folder_table_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_ssh_folder_table PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Connecting an SSH folder leaves the window answering (#1303).
  add_test(NAME apps_ssh_connect_async
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/ssh_connect_async_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_ssh_connect_async PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # From the Organizer's start to the first ssh call of an SSH folder (#1300).
  add_test(NAME apps_start_first_ssh
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/start_first_ssh_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_start_first_ssh PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)

  # A password-only host: no empty or silently repeated password (#1274).
  add_test(NAME apps_ssh_password_refused
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/ssh_password_refused_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_ssh_password_refused PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Organizer file view: bounded reads, Follow, binary files (#1084).
  add_test(NAME apps_organizer_file_view
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_file_view_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_file_view PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Organizer Move to... / Copy to... (#929).
  add_test(NAME apps_organizer_moveto
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_moveto_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_moveto PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Organizer Delete: a folder holding a running job, a delete that fails.
  add_test(NAME apps_organizer_delete_guard
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_delete_guard_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_delete_guard PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Organizer moves and deletes that must keep the original.
  add_test(NAME apps_organizer_move_dataloss
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_move_dataloss_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_move_dataloss PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Organizer drag to another project moves on a data server too.
  add_test(NAME apps_organizer_drag_move
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_drag_move_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_drag_move PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Organizer follows changes made outside ECCE in the shown folder (#889).
  add_test(NAME apps_organizer_autorefresh
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_autorefresh_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_autorefresh PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)

  # Project table: calculations deleted and replaced while it is shown.
  add_test(NAME apps_organizer_table_removed
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_table_removed_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_table_removed PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)

  # Project table: Ctrl/Shift multi-selection through the grid's handlers (#925).
  add_test(NAME apps_organizer_table_selection
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/organizer_table_selection_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_organizer_table_selection PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)

  # Checks table: the dialog's rows equal ecce-si-export --checks (#615).
  add_test(NAME apps_checks_table
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/checks_table_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_checks_table PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Tools > Diffraction...: the dialog's CSV equals ecce-xrd fibre (#971).
  add_test(NAME apps_fibre_dialog
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/fibre_dialog_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_fibre_dialog PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Results > Diffraction on the NaCl example: the dialog's CSV equals ecce-xrd powder (#587).
  add_test(NAME apps_diffraction_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/diffraction_panel_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_diffraction_panel PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Its settings fold open in the pane, every view, narrow and at GDK_SCALE 2 (#1223).
  add_test(NAME apps_diffraction_options_fold
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/diffraction_options_fold_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_diffraction_options_fold PROPERTIES TIMEOUT 1500
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_diffraction_nodefault
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/diffraction_nodefault_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_diffraction_nodefault PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # A large cell's reflection table is a virtual list, not filled row by row.
  add_test(NAME apps_diffraction_large_table
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/diffraction_large_table_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_diffraction_large_table PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_powder_dialog
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/powder_dialog_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_powder_dialog PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  add_test(NAME apps_debye_dialog
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/debye_dialog_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_debye_dialog PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Same, Single crystal: the dialog's CSV equals ecce-xrd layer (#972).
  add_test(NAME apps_layer_dialog
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/layer_dialog_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_layer_dialog PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # The Diffraction topic: six examples import and open powder or fibre (#972).
  add_test(NAME apps_diffraction_examples
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/diffraction_examples_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_diffraction_examples PROPERTIES TIMEOUT 1800
                       SKIP_RETURN_CODE 77)

  # Pocket view: the same residues around every pose (Andy 12-27).
  add_test(NAME apps_poses_pocket_steady
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/poses_pocket_steady_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_poses_pocket_steady PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Residue labels follow the residues drawn (Andy 12-27).
  add_test(NAME apps_residue_labels_drawn
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/residue_labels_drawn_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_residue_labels_drawn PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Compare Docking: the window's table against the stored poses (#1373).
  add_test(NAME apps_dock_compare_window
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/dock_compare_window_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_dock_compare_window PROPERTIES TIMEOUT 1200
                       SKIP_RETURN_CODE 77)

  # QSAR table: the dialog's rows equal ecce-qsar table (#961).
  add_test(NAME apps_qsar_table
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/qsar_table_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_qsar_table PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # QSAR Analysis: the dialog's PCA equals ecce-qsar pca (#961).
  add_test(NAME apps_qsar_pca
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/qsar_pca_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_qsar_pca PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # QSAR Analysis: the dialog's PLS equals ecce-qsar pls (#961).
  add_test(NAME apps_qsar_pls
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/qsar_pls_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_qsar_pls PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Rank table: the dialog's deltas equal ecce-si-export --rank (#703).
  add_test(NAME apps_rank_table
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/rank_table_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_rank_table PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Rank and Checks on a killed calculation, an empty folder and 60 large
  # ones all answer (#793).
  add_test(NAME apps_rank_freeze
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/rank_freeze_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_rank_freeze PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Vibrations panel Displace: new calculations along a mode (#618).
  add_test(NAME apps_nmode_displace
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/nmode_displace_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_nmode_displace PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Vibrations panel Match bands: the table equals ecce-bandshift (#707).
  add_test(NAME apps_nmode_bandshift
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/nmode_bandshift_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_nmode_bandshift PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  add_test(NAME apps_nmr_spectrum
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/nmr_spectrum_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_nmr_spectrum PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Vibrations panel spectrum: difference, experimental curve, zoom; the
  # exported curves equal ecce-spectrum (#707).
  add_test(NAME apps_nmode_spectrum
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/nmode_spectrum_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_nmode_spectrum PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # The PED in the Composition window, the Mode column and the amber
  # highlight agree; without a stored Hessian the window says so (#486).
  add_test(NAME apps_nmode_ped
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/nmode_ped_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_nmode_ped PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # ORCA orbitals in the MOs panel (#239): a 24-function cc-pVDZ water run
  # draws; a 23-function one gives one plain dialog; the pane fits its rows.
  add_test(NAME apps_orca_mo
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/orca_mo_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_orca_mo PROPERTIES TIMEOUT 1200
                       SKIP_RETURN_CODE 77)

  # A row click in the MOs panel draws the orbital, the last click wins, and
  # Show surface unticked draws nothing (#1218).
  add_test(NAME apps_mo_click
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/mo_click_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_mo_click PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # The Density Map draws each orbital it steps to in 3-D as well (#1217).
  add_test(NAME apps_densitymap_3d
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/densitymap_3d_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_densitymap_3d PROPERTIES TIMEOUT 1800
                       SKIP_RETURN_CODE 77)

  # MO Diagram docked, Density Map open: a click on a level moves the viewer
  # and the map (#1217 builds on it).
  add_test(NAME apps_mo_explore_workflow
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/mo_explore_workflow_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_mo_explore_workflow PROPERTIES TIMEOUT 1800
                       SKIP_RETURN_CODE 77)

  # The Density Map's Fill tick and its Options row (#1077, #1081).
  add_test(NAME apps_densitymap_fill
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/densitymap_fill_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_densitymap_fill PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # The MO panel's Table / Graph / Graph by Symmetries views each show with a
  # size and the orbital levels (#882).
  add_test(NAME apps_mo_graph_views
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/mo_graph_views_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_mo_graph_views PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)

  # results.h5 (#690): the Density Map reads the properties without one and
  # the file once `ecce-results write` has made it, with the same plane.
  if(ECCE_HAVE_RESULTSH5)
    add_test(NAME apps_results_h5
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/results_h5_test.py
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
    set_tests_properties(apps_results_h5 PROPERTIES TIMEOUT 900
                         SKIP_RETURN_CODE 77)
  endif()

  # ELF, LOL and NCI as 3-D views (#799, #800): each builds a surface for the
  # water dimer; NCI shows the hydrogen bond blue and carries its colour bar.
  add_test(NAME apps_density_fields_3d
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/density_fields_3d_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_density_fields_3d PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # #801, #802: deformation density and Fukui functions in the Surfaces panel.
  add_test(NAME apps_fukui_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/fukui_panel_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_fukui_panel PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # #362: xtb results in the Builder (MOs, MO Diagram, Density Map,
  # vibrations, charges) from real Launch runs; skipped without xtb or Xvfb.
  add_test(NAME apps_xtb_viewer
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/xtb_viewer_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_xtb_viewer PROPERTIES TIMEOUT 1200
                       SKIP_RETURN_CODE 77)
  # #682: a CREST ensemble from a real Launch run in the Geometry Trace panel.
  add_test(NAME apps_crest_viewer
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/crest_viewer_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_crest_viewer PROPERTIES TIMEOUT 1200
                       SKIP_RETURN_CODE 77)

  # The Periodic Builder pane (docked, closable, reopenable in every panel
  # layout) and the layout choice for run and not-yet-run calculations.
  add_test(NAME apps_pbc_ux
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/pbc_ux_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_pbc_ux PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # No GTK "for_size smaller than min-size" warning from a spin control
  # squeezed to 1 px while the Builder opens and the PBC panes are used (#995).
  add_test(NAME apps_spin_width
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/spin_width_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_spin_width PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Builder scene-script photo hooks (#860): measure labels and no selection,
  # assigncharges, gtstep moving the plot marker, panelfloat/panelsize.
  add_test(NAME apps_shot_hooks
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/shot_hooks_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_shot_hooks PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Viewer row "Natural (NPA) Charges, computed by ECCE" beside NBO's (#1054).
  add_test(NAME apps_npa_charges
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/npa_charges_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_npa_charges PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # tools/screenshots/shots.py on a two-shot list.
  add_test(NAME apps_shots_driver
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/shots_driver_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_shots_driver PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # The default tool panes of a calculation not yet run (Symmetry last) stay
  # docked, clear of the viewer, at 1024x600, 1366x768 and 1400x900.
  add_test(NAME apps_tool_column
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/tool_column_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_tool_column PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)

  # Every app's main window and every codereg Theory/Runtype dialog fits a
  # small screen (#189): measured on private Xvfb screens, no window may
  # extend past the screen.  Same installed tree and isolation as `apps`.
  foreach(size 1366x768 1024x768 1024x600)
    add_test(NAME apps_smallscreen_${size}
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/smallscreen_test.py
                     --size ${size}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
    set_tests_properties(apps_smallscreen_${size} PROPERTIES TIMEOUT 1800
                         SKIP_RETURN_CODE 77)
  endforeach()

  # Details dialogs are resizable and keep Close/Reset in view (self-contained).
  add_test(NAME apps_details_resize
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/details_resize_test.py)
  set_tests_properties(apps_details_resize PROPERTIES TIMEOUT 300
                       SKIP_RETURN_CODE 77)

  # No control is cut off (tests/apps/clip_test.py): every app window, every
  # Builder panel in every layout and every codereg dialog, at the default
  # and at a small screen.  Same installed tree as `apps`.
  foreach(size 1920x1080 1366x768 1024x600)
    add_test(NAME apps_clip_${size}
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/clip_test.py
                     --size ${size}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
    set_tests_properties(apps_clip_${size} PROPERTIES TIMEOUT 3000
                         SKIP_RETURN_CODE 77)
  endforeach()

  # App fixtures must also work in installs without static ECCE libraries.
  add_executable(resourceTest tests/filedsi/resourceTest.C)
  target_link_libraries(resourceTest PRIVATE
    eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
    ${XercesC_LIBRARIES})
  install(TARGETS resourceTest RUNTIME DESTINATION libexec/tests COMPONENT client)

  # A study's linkbase written by another process is re-read (#1463).
  add_executable(sessionReloadTest tests/filedsi/sessionReloadTest.C)
  target_link_libraries(sessionReloadTest PRIVATE
    eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
    ${XercesC_LIBRARIES})
  add_test(NAME session_linkbase_reload
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/filedsi/session_reload_test.py
                   $<TARGET_FILE:sessionReloadTest>)
  set_tests_properties(session_linkbase_reload PROPERTIES TIMEOUT 300)

  # A shipped example replaces only an untouched copy, once complete (#569).
  add_executable(exampleCopyTest tests/filedsi/exampleCopyTest.C)
  target_link_libraries(exampleCopyTest PRIVATE
    eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
    ${XercesC_LIBRARIES} ZLIB::ZLIB)
  add_test(NAME example_copy
           COMMAND exampleCopyTest ${CMAKE_CURRENT_SOURCE_DIR}/data/client/examples
                   ${CMAKE_BINARY_DIR}/example-copy-test)
  set_tests_properties(example_copy PROPERTIES TIMEOUT 120
    ENVIRONMENT "ECCE_HOME=${CMAKE_CURRENT_SOURCE_DIR}")
  # Real copies of 9.7.4 are known as untouched by their fingerprints.
  add_test(NAME example_copy_earlier
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/filedsi/example_copy_earlier_test.py
                   $<TARGET_FILE:exampleCopyTest>)
  set_tests_properties(example_copy_earlier PROPERTIES TIMEOUT 600
    SKIP_RETURN_CODE 77 ENVIRONMENT "ECCE_HOME=${CMAKE_CURRENT_SOURCE_DIR}")

  # Tools > Allocations: every window that waits for a query is told.
  add_executable(allocation_waiters_test tests/allocations/waiters_test.C)
  target_link_libraries(allocation_waiters_test PRIVATE
    eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
    ${XercesC_LIBRARIES})
  add_test(NAME allocation_waiters
           COMMAND allocation_waiters_test ${CMAKE_BINARY_DIR}/allocation-waiters-home)
  set_tests_properties(allocation_waiters PROPERTIES TIMEOUT 60
    ENVIRONMENT "ECCE_HOME=${CMAKE_CURRENT_SOURCE_DIR}")

  # A moved, copied or renamed umbrella study keeps its windows (#762).
  add_executable(umbrellaMoveTest tests/filedsi/umbrellaMoveTest.C)
  target_link_libraries(umbrellaMoveTest PRIVATE
    eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
    ${XercesC_LIBRARIES})
  add_test(NAME umbrella_move
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/filedsi/umbrella_move_test.py
                   $<TARGET_FILE:umbrellaMoveTest>)
  set_tests_properties(umbrella_move PROPERTIES TIMEOUT 300)

  # tests/filedsi -- FileEDSI (file:// storage, no Apache, #216) against a
  # temp directory, linked from the static libraries of build-cmake.
  #
  #     cd build-cmake && ctest -R filedsi --output-on-failure
  # Bounded local and SSH-side range reads, checked with strace (#1084).
  add_test(NAME filedsi_range
           COMMAND ${CMAKE_COMMAND} -E env ECCE_TEST_BUILD=${CMAKE_BINARY_DIR}
                   ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/filedsi/range_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/filedsi)
  set_tests_properties(filedsi_range PROPERTIES SKIP_RETURN_CODE 77)

  add_test(NAME filedsi
           COMMAND ${CMAKE_COMMAND} -E env ECCE_TEST_BUILD=${CMAKE_BINARY_DIR}
                   ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/filedsi/run_tests.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/filedsi)
  set_tests_properties(filedsi PROPERTIES TIMEOUT 300)

  # tests/transport -- DirectTransport against a real /bin/sh (#204).
  if(NOT WIN32)
    add_executable(testTransport tests/transport/testTransport.C)
    target_link_libraries(testTransport PRIVATE eccercmd ecceutil)
    add_test(NAME transport COMMAND testTransport)
    set_tests_properties(transport PROPERTIES TIMEOUT 120)
  endif()

  # Process launch (POSIX fork/exec and the Windows CreateProcess path, #133).
  add_executable(testWinProcess tests/transport/testWinProcess.C)
  target_link_libraries(testWinProcess PRIVATE eccercmd ecceutil)
  add_test(NAME transport_process COMMAND testWinProcess)
  set_tests_properties(transport_process PROPERTIES TIMEOUT 180)

  # A detached command's VAR=value prefix reaches the program through env:
  # the job store's ECCE_SSH_MASTER_REQUIRE on Windows (#1284).
  add_executable(testDetachedEnv tests/transport/detachedEnv.C)
  target_link_libraries(testDetachedEnv PRIVATE eccercmd ecceutil)
  add_test(NAME transport_detached_env COMMAND testDetachedEnv)
  set_tests_properties(transport_detached_env PROPERTIES TIMEOUT 60)

  # A command run without ecce.cmd's HOST joins the same session topics
  # as the Organizer (Windows, #1287).
  add_executable(session_host_test tests/session/session_host_test.C)
  target_link_libraries(session_host_test PRIVATE ecceutil)
  add_test(NAME session_host COMMAND session_host_test)
  set_tests_properties(session_host PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30)

  # A command run from a plain Command Prompt finds ECCE_HOME, the session
  # and its data folder, and gets its replies without a wake-up socket (#1287).
  add_executable(command_env_test tests/session/command_env_test.C)
  target_include_directories(command_env_test PRIVATE ${XercesC_INCLUDE_DIRS})
  target_link_libraries(command_env_test PRIVATE ecceutil ${XercesC_LIBRARIES})
  add_test(NAME command_env COMMAND command_env_test)
  set_tests_properties(command_env PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)

  # Replacing a file another program is reading, as a calculation's
  # properties are, must wait for it on Windows, not fail (#1479).
  add_executable(renameReplaceTest tests/filedsi/renameReplaceTest.C)
  find_package(Threads REQUIRED)
  target_include_directories(renameReplaceTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
  target_link_libraries(renameReplaceTest PRIVATE Threads::Threads)
  add_test(NAME rename_replace COMMAND renameReplaceTest)
  set_tests_properties(rename_replace PROPERTIES TIMEOUT 60)

  # The Tail window's read on a blocking pipe must not wait (Windows hang).
  add_executable(testStreamRead tests/transport/streamRead.C)
  find_package(Threads REQUIRED)
  target_link_libraries(testStreamRead PRIVATE Threads::Threads)
  add_test(NAME transport_stream_read COMMAND testStreamRead)
  set_tests_properties(transport_stream_read PROPERTIES TIMEOUT 60)

  # RCommand on a local machine against results recorded from the old pty
  # path (#204).
  add_executable(testRCommandDirect tests/transport/testRCommandDirect.C)
  target_link_libraries(testRCommandDirect PRIVATE
    eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat
    ecceutil ${XercesC_LIBRARIES})
  add_test(NAME transport_rcommand COMMAND testRCommandDirect)
  set_tests_properties(transport_rcommand PROPERTIES TIMEOUT 120)

  # The machine's sourceFile on a local machine, against recorded results.
  add_executable(testRCommandSource tests/transport/testRCommandSource.C)
  target_link_libraries(testRCommandSource PRIVATE
    eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat
    ecceutil ${XercesC_LIBRARIES})
  add_test(NAME transport_source COMMAND testRCommandSource)
  set_tests_properties(transport_source PROPERTIES TIMEOUT 240)

  # telnet, Globus and Globus-ssh were removed; a machine still registered
  # with one must fail with a message, not a spawn.
  add_executable(testRemovedShells tests/transport/testRemovedShells.C)
  target_link_libraries(testRemovedShells PRIVATE
    eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat
    ecceutil ${XercesC_LIBRARIES})
  add_test(NAME transport_removed_shells COMMAND testRemovedShells)
  set_tests_properties(transport_removed_shells PROPERTIES TIMEOUT 120)

  # EcceShell's local terminal for an ssh machine (#204): command line and
  # argv with stub terminals, no connection.
  add_executable(testTerminalArgv tests/transport/testTerminalArgv.C)
  target_link_libraries(testTerminalArgv PRIVATE
    eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
    eccetdat ecceutil ${XercesC_LIBRARIES})
  add_test(NAME transport_terminal COMMAND testTerminalArgv)
  set_tests_properties(transport_terminal PROPERTIES TIMEOUT 60)

  # EcceShell on a local machine: the configured terminal, its directory
  # options and quoting, with stub terminals and no display.
  add_executable(testLocalTerminal tests/transport/testLocalTerminal.C)
  target_compile_definitions(testLocalTerminal PRIVATE
    ECCE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  target_link_libraries(testLocalTerminal PRIVATE
    eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
    eccetdat ecceutil ${XercesC_LIBRARIES})
  add_test(NAME transport_local_terminal COMMAND testLocalTerminal)
  set_tests_properties(transport_local_terminal PROPERTIES TIMEOUT 60)

  # The editor command (UserEditor) per platform, and macOS open(1) waiting
  # for its own copy; ecce-macos-terminal with a stub open (#133).
  add_executable(testEditorCommand tests/transport/testEditorCommand.C)
  target_link_libraries(testEditorCommand PRIVATE
    eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
    eccetdat ecceutil ${XercesC_LIBRARIES})
  add_test(NAME editor_command COMMAND testEditorCommand)
  set_tests_properties(editor_command PROPERTIES TIMEOUT 60)
  add_test(NAME macos_terminal
    COMMAND sh ${CMAKE_SOURCE_DIR}/tests/transport/macos_terminal_test.sh
            ${CMAKE_SOURCE_DIR})
  set_tests_properties(macos_terminal PROPERTIES TIMEOUT 60)

  # Run Management's Tail (TailSource) on a local machine; the same program
  # runs against the test sshd from tests/transport/sshd/tail_test.sh.
  add_executable(testTail tests/transport/testTail.C)
  target_compile_definitions(testTail PRIVATE
    ECCE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  target_link_libraries(testTail PRIVATE
    eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
    eccetdat ecceutil ${XercesC_LIBRARIES})
  add_test(NAME transport_tail COMMAND testTail)
  set_tests_properties(transport_tail PROPERTIES TIMEOUT 120)

  # The Tail window itself on Xvfb, local machine (tail_window_test.sh).
  add_executable(tailwindow tests/transport/tailwindow.C)
  target_compile_definitions(tailwindow PRIVATE ${wxWidgets_DEFINITIONS})
  target_include_directories(tailwindow PRIVATE ${wxWidgets_INCLUDE_DIRS}
    ${XercesC_INCLUDE_DIRS})
  target_link_libraries(tailwindow PRIVATE
    eccewxguicomm eccewxgui eccecomm eccercmd eccedsi eccedav eccecipc
    eccefaces eccexml eccetdat ecceutil ${wxWidgets_LIBRARIES}
    ${XercesC_LIBRARIES})
  if(WIN32)   # GNU ld resolves static libraries in order (#133)
    target_link_libraries(tailwindow PRIVATE "$<LINK_GROUP:RESCAN,eccewxguicomm;eccewxgui;eccecomm;eccercmd;eccedsi;eccedav;eccecipc;eccefaces;eccexml;eccetdat;ecceutil>" ${XercesC_LIBRARIES})
  endif()
  add_test(NAME transport_tail_window
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/transport/tail_window_test.sh
                   $<TARGET_FILE:tailwindow> ${CMAKE_CURRENT_SOURCE_DIR})
  set_tests_properties(transport_tail_window PROPERTIES TIMEOUT 120
                       SKIP_RETURN_CODE 77)

  # OpenSshTransport against a stand-in ssh script and the real `ssh -G`:
  # process handling, file copies, streams, messages, backend choice.
  add_executable(testOpenSshTransport tests/transport/testOpenSshTransport.C)
  target_link_libraries(testOpenSshTransport PRIVATE eccercmd ecceutil)
  add_test(NAME transport_openssh COMMAND testOpenSshTransport)
  set_tests_properties(transport_openssh PROPERTIES TIMEOUT 180)

  # The files of a launch go over in one session (#1504).
  add_executable(testPutAll tests/transport/testPutAll.C)
  target_link_libraries(testPutAll PRIVATE eccercmd ecceutil)
  add_test(NAME transport_put_all
           COMMAND sh -c "d=$(mktemp -d) && $<TARGET_FILE:testPutAll> \"$d\"; r=$?; rm -rf \"$d\"; exit $r")
  set_tests_properties(transport_put_all PROPERTIES TIMEOUT 120
    ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR}")

  # SecretStore: the password is only ever on the helper's stdin (stub tool).
  add_executable(testSecretStore tests/transport/testSecretStore.C)
  target_link_libraries(testSecretStore PRIVATE eccercmd ecceutil)
  add_test(NAME transport_secretstore
           COMMAND ${CMAKE_COMMAND} -E env STUB_DIR=${CMAKE_CURRENT_BINARY_DIR}/secretstore-stub
                   sh -c "mkdir -p $STUB_DIR && $<TARGET_FILE:testSecretStore> stub")
  set_tests_properties(transport_secretstore PROPERTIES TIMEOUT 60)

  # A copy from a host that cannot be asked fails rather than "succeeding"
  # with nothing copied (#732).  A fake transport, no ssh.
  if(NOT WIN32)
  add_executable(testCopyUnreachable tests/transport/testCopyUnreachable.C)
  target_link_libraries(testCopyUnreachable PRIVATE
    eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat
    ecceutil ${XercesC_LIBRARIES})
  add_test(NAME transport_copy_unreachable COMMAND testCopyUnreachable)
  set_tests_properties(transport_copy_unreachable PROPERTIES TIMEOUT 60)
  endif()

  # A host that accepts TCP and never sends the ssh banner fails in bounded
  # time, with no libssh retry after OpenSSH timed out.  POSIX sockets.
  if(NOT WIN32)
  add_executable(testSilentHost tests/transport/testSilentHost.C)
  target_link_libraries(testSilentHost PRIVATE
    eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat
    ecceutil ${XercesC_LIBRARIES})
  add_test(NAME transport_silent_host COMMAND testSilentHost)
  set_tests_properties(transport_silent_host PROPERTIES TIMEOUT 120
    ENVIRONMENT "ECCE_SSH_CONNECT_TIMEOUT=5" SKIP_RETURN_CODE 77)
  endif()

  # SshTransport against tests/transport/sshd; needs that sshd running, so
  # not a ctest.  tests/transport/sshd/build_test.sh builds it in a container.
  if(LIBSSH_FOUND)
    add_executable(testSshTransport tests/transport/testSshTransport.C)
    target_link_libraries(testSshTransport PRIVATE eccercmd ecceutil)

    # RCommand over ssh against recorded results; same sshd, run by
    # tests/transport/sshd/rcommand_test.sh, so not a ctest either.
    add_executable(testRCommandSsh tests/transport/testRCommandSsh.C)
    target_link_libraries(testRCommandSsh PRIVATE
      eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat
      ecceutil ${XercesC_LIBRARIES})

    # SftpEDSI (#767) against the same sshd, both backends; a ctest that
    # SKIPs (77) without podman.
    add_executable(testSftpEDSI tests/transport/testSftpEDSI.C)
    target_link_libraries(testSftpEDSI PRIVATE
      eccedsi eccedav eccercmd eccecipc eccefaces eccexml eccetdat
      ecceutil ${XercesC_LIBRARIES})
    add_test(NAME sftpedsi
             COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/transport/sshd/sftpedsi_test.sh)
    set_tests_properties(sftpedsi PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)

    # The same through a front end; tests/transport/sshd/frontend_test.sh.
    add_executable(testRCommandFrontend tests/transport/testRCommandFrontend.C)
    target_link_libraries(testRCommandFrontend PRIVATE
      eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat
      ecceutil ${XercesC_LIBRARIES})

    # EcceShell's terminals over ssh; tests/transport/sshd/terminal_test.sh.
    add_executable(testTerminal tests/transport/testTerminal.C)
    target_link_libraries(testTerminal PRIVATE
      eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
      eccetdat ecceutil ${XercesC_LIBRARIES})

    # A shared ssh connection that goes away; controlmaster_test.sh.
    add_executable(testControlMasterLoss tests/transport/testControlMasterLoss.C)
    target_link_libraries(testControlMasterLoss PRIVATE
      eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat
      ecceutil ${XercesC_LIBRARIES})

    # ECCE's own ssh master; tests/transport/sshd/owned_master_test.sh.
    add_executable(testOwnedMaster tests/transport/testOwnedMaster.C)
    target_link_libraries(testOwnedMaster PRIVATE
      eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat
      ecceutil ${XercesC_LIBRARIES})

    # bgcommand -> ecmd -> command; tests/transport/sshd/bgcommand_test.sh.
    add_executable(testBgcommand tests/transport/testBgcommand.C)
    target_link_libraries(testBgcommand PRIVATE
      eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat
      ecceutil ${XercesC_LIBRARIES})
  endif()

  # tests/launch -- submit real jobs on localhost/Shell through the real
  # Launch class and assert they reach "completed".  launchjob is a test
  # driver and is not installed.  The suites SKIP (77) when a prerequisite
  # is absent.
  add_executable(launchjob tests/launch/launchjob.C)
  target_include_directories(launchjob PRIVATE ${XercesC_INCLUDE_DIRS})
  target_link_libraries(launchjob PRIVATE
    eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
    eccetdat ecceutil ${XercesC_LIBRARIES})
  # Where an uploaded file goes: line breaks in folder names (no login).
  add_executable(put_target_test tests/launch/put_target_test.C)
  target_include_directories(put_target_test PRIVATE ${XercesC_INCLUDE_DIRS})
  target_link_libraries(put_target_test PRIVATE
    eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
    eccetdat ecceutil ${XercesC_LIBRARIES})
  add_test(NAME put_target COMMAND put_target_test ${CMAKE_BINARY_DIR}/put-target-files)
  set_tests_properties(put_target PROPERTIES TIMEOUT 60
    ENVIRONMENT "ECCE_HOME=${CMAKE_CURRENT_SOURCE_DIR};ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}")
  # Memory one core may use on a machine (fake CONFIG), and the launch
  # scripts' warning when an input asks for more.
  add_executable(mem_per_core_test tests/memlimit/mem_per_core_test.C)
  target_include_directories(mem_per_core_test PRIVATE ${XercesC_INCLUDE_DIRS})
  target_link_libraries(mem_per_core_test PRIVATE
    eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
    eccetdat ecceutil ${XercesC_LIBRARIES})
  add_test(NAME mem_per_core COMMAND mem_per_core_test
           WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
  add_test(NAME memlimit_launchpp
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/memlimit/launchpp_test.py)
  # A job is submitted once, also when the connection ends during the submit
  # (stand-in ssh and Slurm; Launch.C is part of the test's own source).
  if(NOT WIN32)
  add_executable(testSubmitOnce tests/launch/testSubmitOnce.C)
  target_include_directories(testSubmitOnce PRIVATE ${XercesC_INCLUDE_DIRS})
  target_link_libraries(testSubmitOnce PRIVATE
    eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
    eccetdat ecceutil ${XercesC_LIBRARIES})
  add_test(NAME launch_submit_once COMMAND testSubmitOnce)
  set_tests_properties(launch_submit_once PROPERTIES TIMEOUT 180
    ENVIRONMENT "ECCE_HOME=${CMAKE_CURRENT_SOURCE_DIR};ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}")
  # The old files of a run directory, and the answers a batch keeps.
  add_executable(testLaunchFiles tests/launch/testLaunchFiles.C)
  target_include_directories(testLaunchFiles PRIVATE ${XercesC_INCLUDE_DIRS})
  target_link_libraries(testLaunchFiles PRIVATE
    eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
    eccetdat ecceutil ${XercesC_LIBRARIES})
  add_test(NAME launch_old_files COMMAND testLaunchFiles)
  set_tests_properties(launch_old_files PROPERTIES TIMEOUT 180
    ENVIRONMENT "ECCE_HOME=${CMAKE_CURRENT_SOURCE_DIR};ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}")
  # The ssh sessions each job of a batch opens (#1504).
  add_executable(testLaunchSessions tests/launch/testLaunchSessions.C)
  target_include_directories(testLaunchSessions PRIVATE ${XercesC_INCLUDE_DIRS})
  target_link_libraries(testLaunchSessions PRIVATE
    eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
    eccetdat ecceutil ${XercesC_LIBRARIES})
  add_test(NAME launch_sessions_per_job COMMAND testLaunchSessions)
  set_tests_properties(launch_sessions_per_job PROPERTIES TIMEOUT 180
    ENVIRONMENT "ECCE_HOME=${CMAKE_CURRENT_SOURCE_DIR};ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}")
  endif()
  # #720: the copy-back wildcards a CP2K deck's sections ask for.
  add_executable(testCp2kPatterns tests/launch/testCp2kPatterns.C)
  target_include_directories(testCp2kPatterns PRIVATE ${XercesC_INCLUDE_DIRS})
  target_link_libraries(testCp2kPatterns PRIVATE
    eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
    eccetdat ecceutil ${XercesC_LIBRARIES})
  add_test(NAME launch_cp2kpatterns COMMAND testCp2kPatterns)
  set_tests_properties(launch_cp2kpatterns PROPERTIES TIMEOUT 60
    ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=cp2kpatterns;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/cp2kpatterns-home")
  # tests/queues/configdump: RefMachine::config() for config_test.py.
  add_executable(configdump tests/queues/configdump.C)
  target_link_libraries(configdump PRIVATE eccetdat ecceutil)
  # tests/queues/sharedconfig: Preferences > Save/Load Configuration... .
  add_executable(sharedconfig tests/queues/sharedconfig.C)
  target_link_libraries(sharedconfig PRIVATE
    eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
    ${XercesC_LIBRARIES})
  # tests/queues/configedit: ConfigFile, MachineConfigDraft and MiniJson.
  add_executable(configedit tests/queues/configedit.C)
  target_link_libraries(configedit PRIVATE eccetdat ecceutil)
  # tests/queues/pmform: the GUI's processmachine form encoder.
  add_executable(pmform tests/queues/pmform.C)
  target_link_libraries(pmform PRIVATE ecceutil)
  # tests/queues/pmrun: ProcessMachine::run against the real script.
  add_executable(pmrun tests/queues/pmrun.C)
  target_link_libraries(pmrun PRIVATE ecceutil)
  add_test(NAME queues_pmrun
           COMMAND pmrun ${CMAKE_CURRENT_SOURCE_DIR}/scripts/processmachine)
  set_tests_properties(queues_pmrun PROPERTIES TIMEOUT 60)
  # tests/spawn: starting programs without a shell (#415), and which calls
  # may still use one.
  add_executable(spawn_check tests/spawn/spawn.C)
  target_link_libraries(spawn_check PRIVATE ecceutil)
  add_test(NAME spawn COMMAND spawn_check)
  set_tests_properties(spawn PROPERTIES TIMEOUT 120)
  # tests/helpers: the helper programs behind the Rate box, Fit Morse, Isotope
  # Pattern and Fragment orbitals (#1528); needs an installed tree
  # (ECCE_TEST_HOME) and SKIPs without.  The Windows CI runs it on the zip.
  add_executable(helper_run tests/helpers/helper_run.C)
  target_link_libraries(helper_run PRIVATE ecceutil)
  add_test(NAME helper_programs
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers/run_tests.py
                   $<TARGET_FILE:helper_run>)
  set_tests_properties(helper_programs PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  # Symmetry and MO helpers with ECCE and its temporary files in folders with a
  # space, an apostrophe and an A-ring in their names.
  if(NOT WIN32)
    add_executable(spawn_odd_folders_test tests/spawn/odd_folders.C)
    target_link_libraries(spawn_odd_folders_test PRIVATE eccetdat ecceutil)
    add_test(NAME spawn_odd_folders COMMAND spawn_odd_folders_test
      $<TARGET_FILE:autosym_cpp> $<TARGET_FILE:cleansym_cpp> $<TARGET_FILE:genmol_cpp>
      $<TARGET_FILE:getfrag_cpp> $<TARGET_FILE:symops>)
    set_tests_properties(spawn_odd_folders PROPERTIES TIMEOUT 120
      ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=odd;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/odd-home")
    # The job store started with a list of words; one killed by a signal
    # still counts as ended (#415).
    add_test(NAME spawn_jobmaster_words
      COMMAND ${PYTHON3_EXECUTABLE}
              ${CMAKE_CURRENT_SOURCE_DIR}/tests/spawn/jobmaster_words_test.py
              $<TARGET_FILE:eccejobmaster> ${CMAKE_BINARY_DIR}/jobmaster-words)
    set_tests_properties(spawn_jobmaster_words PROPERTIES TIMEOUT 120)
    add_test(NAME spawn_jobstore_signal
      COMMAND ${PYTHON3_EXECUTABLE}
              ${CMAKE_CURRENT_SOURCE_DIR}/tests/spawn/jobstore_signal_test.py
              $<TARGET_FILE:eccejobmaster> ${CMAKE_BINARY_DIR}/jobstore-signal)
    set_tests_properties(spawn_jobstore_signal PROPERTIES TIMEOUT 120)
    # The sign-in dialogs from a list of words; the words eccejobmaster is
    # started with (#415).
    add_executable(spawn_dialog_words_test tests/spawn/dialog_words.C)
    target_include_directories(spawn_dialog_words_test PRIVATE ${XercesC_INCLUDE_DIRS})
    target_link_libraries(spawn_dialog_words_test PRIVATE
      eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
      ${XercesC_LIBRARIES})
    add_test(NAME spawn_dialog_words COMMAND spawn_dialog_words_test
      ${CMAKE_BINARY_DIR}/dialog-words)
    set_tests_properties(spawn_dialog_words PROPERTIES TIMEOUT 60)
    add_executable(spawn_jobmaster_args_test tests/spawn/jobmaster_args.C)
    target_include_directories(spawn_jobmaster_args_test PRIVATE ${XercesC_INCLUDE_DIRS})
    target_link_libraries(spawn_jobmaster_args_test PRIVATE
      eccecommxt eccercmd eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
      ${XercesC_LIBRARIES})
    add_test(NAME spawn_jobmaster_args COMMAND spawn_jobmaster_args_test)
    # The libraries it links read $ECCE_HOME when they load, before main;
    # every ECCE program runs with it set.
    set_tests_properties(spawn_jobmaster_args PROPERTIES TIMEOUT 60
      ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR}")
  endif()
  # tests/backgroundwork: the threads of panels that may close meanwhile.
  add_executable(background_work_check tests/backgroundwork/background_work.C)
  target_link_libraries(background_work_check PRIVATE ecceutil)
  add_test(NAME background_work COMMAND background_work_check)
  set_tests_properties(background_work PROPERTIES TIMEOUT 60)
  add_test(NAME spawn_shell_calls
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/spawn/shell_calls_test.py)
  # tests/fragreaders: PDB/XYZ/CAR import through FragUtil::load, as the
  # Builder's Add Structure from File does.
  add_executable(fragreaders tests/fragreaders/fragreaders.C)
  target_link_libraries(fragreaders PRIVATE eccetdat ecceutil)
  # tests/cifio: CIF reader/writer (#358) and its gemmi / Open Babel oracle.
  add_executable(cifio tests/cifio/cifio.C)
  target_link_libraries(cifio PRIVATE eccetdat ecceutil)
  add_test(NAME cifio
           COMMAND cifio ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/cif)
  add_test(NAME cifio_oracle
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/cifio/cifio_oracle_test.py
                   $<TARGET_FILE:cifio>)
  # Disorder groups, deuterium and ordered cells for partial sites (#595).
  add_executable(cif_choices tests/cifio/cif_choices.C)
  target_link_libraries(cif_choices PRIVATE eccetdat ecceutil)
  add_test(NAME cif_choices COMMAND cif_choices
           ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/cif/partial)
  # Hydrogens for water oxygens, bonds across the cell edge (#595).
  add_executable(cif_water tests/cifio/cif_water.C)
  target_link_libraries(cif_water PRIVATE eccetdat ecceutil)
  add_test(NAME cif_water COMMAND cif_water
           ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/cif)
  add_executable(cif_order tests/cifio/cif_order.C)
  target_link_libraries(cif_order PRIVATE eccetdat ecceutil)
  add_test(NAME cif_order COMMAND cif_order)
  # Fractional coordinates and formula units per cell (#992); the core compiles alone.
  add_executable(cell_sites tests/celltable/cell_sites.C src/tdat/chemistry/CellSites.C)
  target_include_directories(cell_sites PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
  add_test(NAME cell_sites COMMAND cell_sites)
  add_executable(cell_files tests/celltable/cell_files.C)
  target_link_libraries(cell_files PRIVATE eccetdat ecceutil)
  file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/cell_files_work)
  add_test(NAME cell_files COMMAND cell_files ${CMAKE_BINARY_DIR}/cell_files_work)
  set_tests_properties(cell_files PROPERTIES
    ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=cellfiles;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/cellfiles-home")
  # A cell against a reference: settings, per formula unit, per cent (#702).
  add_executable(cell_compare tests/cellcompare/cell_compare_test.C)
  target_link_libraries(cell_compare PRIVATE eccetdat ecceutil)
  add_test(NAME cell_compare COMMAND cell_compare ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/cif)
  set_tests_properties(cell_compare PROPERTIES
    ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR}")
  # PDBx/mmCIF, the RCSB's default download, against the entry's own PDB (#1415).
  add_executable(mmcif tests/cifio/mmcif.C)
  target_link_libraries(mmcif PRIVATE eccetdat ecceutil)
  add_test(NAME mmcif COMMAND mmcif ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  set_tests_properties(mmcif PROPERTIES TIMEOUT 300
    ENVIRONMENT
    "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home"
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}")
  # A CIF with only a space-group name goes through the genmollat helper,
  # which is found on PATH when $ECCE_HOME/bin lacks it.
  set_tests_properties(cifio cifio_oracle cif_choices cif_water PROPERTIES SKIP_RETURN_CODE 77
    ENVIRONMENT
    "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home"
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}")
  # tests/structlib: every Teaching > Diatomics entry of the Structure Library
  # loads with its stored bond length (and the library agrees with
  # tests/qm/diatomic_order_test.py).
  add_executable(structlib_diatomics tests/structlib/diatomics.C)
  target_link_libraries(structlib_diatomics PRIVATE eccetdat ecceutil)
  # Polyoxometalates folder: every entry parses and matches its formula/charge.
  add_executable(structlib_pom tests/structlib/pom.C)
  target_link_libraries(structlib_pom PRIVATE eccetdat ecceutil)
  # tests/importcode: the code Import Calculation picks for an output file.
  add_executable(importcode tests/importcode/importcode.C)
  target_include_directories(importcode PRIVATE ${XercesC_INCLUDE_DIRS})
  target_link_libraries(importcode PRIVATE
    eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
    eccetdat ecceutil ${XercesC_LIBRARIES})
  set(_pf ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/fixtures)
  add_test(NAME importcode
           COMMAND importcode -v
                   ${_pf}/nwchem/h2o_opt_stdout.out=NWChem
                   ${_pf}/gaussian-16/co_freq.log=Gaussian-16
                   ${_pf}/orca/h2o_sym.out=ORCA
                   ${_pf}/mopac/ch4_opt.out=MOPAC
                   ${_pf}/gromacs/water_md.log=-
                   ${_pf}/qe/h2o_gamma.pwout=QuantumESPRESSO
                   ${_pf}/qe/si_vcrelax.pwout=QuantumESPRESSO)
  set_tests_properties(importcode PROPERTIES ENVIRONMENT
    "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")
  # tests/importcode/importmeta: the metadata an imported calculation gets
  # (#235), checked against values read from the output files themselves.
  add_executable(importmeta tests/importcode/importmeta.C)
  target_include_directories(importmeta PRIVATE ${XercesC_INCLUDE_DIRS})
  target_link_libraries(importmeta PRIVATE
    eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
    eccetdat ecceutil ${XercesC_LIBRARIES})
  add_test(NAME importmeta
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/importcode/importmeta_test.py
                   $<TARGET_FILE:importmeta>)
  set_tests_properties(importmeta PROPERTIES TIMEOUT 300 ENVIRONMENT
    "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders")
  # #1374, #1110: an imported ORCA or ECCE-QM calculation keeps its input's
  # settings, and a series made from it writes them again.
  add_test(NAME import_setup
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/importcode/import_setup_test.py
                   $<TARGET_FILE:importmeta> $<TARGET_FILE:ecce-series>)
  set_tests_properties(import_setup PROPERTIES TIMEOUT 300 ENVIRONMENT
    "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders")
  # tests/basis/testCoordSys: the spherical/Cartesian convention recorded
  # for a basis, per code (ORCA is spherical-only).
  add_executable(gbscoordsys tests/basis/testCoordSys.C)
  target_include_directories(gbscoordsys PRIVATE ${XercesC_INCLUDE_DIRS})
  #  The data-model libraries refer to each other in a cycle that the
  #  code under test does not happen to pull in the right order.
  set(_gbs_libs eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc
    eccefaces eccexml eccetdat ecceutil)
  if(APPLE)   # ld64 rescans archives itself and rejects --start-group
    target_link_libraries(gbscoordsys PRIVATE ${_gbs_libs} ${XercesC_LIBRARIES})
  else()
    target_link_libraries(gbscoordsys PRIVATE
      "$<LINK_GROUP:RESCAN,${_gbs_libs}>" ${XercesC_LIBRARIES})
  endif()
  # Which stored inputs count as edited, with the codes' own launch scripts.
  add_executable(input_mark_test tests/input_mark/input_mark_test.C)
  target_include_directories(input_mark_test PRIVATE ${XercesC_INCLUDE_DIRS})
  if(APPLE)
    target_link_libraries(input_mark_test PRIVATE ${_gbs_libs} ${XercesC_LIBRARIES})
  else()
    target_link_libraries(input_mark_test PRIVATE
      "$<LINK_GROUP:RESCAN,${_gbs_libs}>" ${XercesC_LIBRARIES})
  endif()
  add_test(NAME input_mark COMMAND input_mark_test ${CMAKE_CURRENT_SOURCE_DIR}
           ${CMAKE_CURRENT_BINARY_DIR})
  set_tests_properties(input_mark PROPERTIES ENVIRONMENT
    "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=inputmark;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/inputmark-home")
  add_executable(long_lines_deck tests/long_lines/deck_copy.C)
  add_test(NAME long_lines_deck COMMAND long_lines_deck)
  # Long records must neither truncate a reader nor leave it spinning on failbit.
  add_executable(long_lines_basis tests/long_lines/basis.C)
  target_include_directories(long_lines_basis PRIVATE ${XercesC_INCLUDE_DIRS})
  if(APPLE)
    target_link_libraries(long_lines_basis PRIVATE ${_gbs_libs} ${XercesC_LIBRARIES})
  else()
    target_link_libraries(long_lines_basis PRIVATE
      "$<LINK_GROUP:RESCAN,${_gbs_libs}>" ${XercesC_LIBRARIES})
  endif()
  add_executable(long_lines_properties tests/long_lines/properties.C)
  target_link_libraries(long_lines_properties PRIVATE eccetdat ecceutil)
  add_executable(long_lines_text tests/long_lines/text_readers.C)
  target_link_libraries(long_lines_text PRIVATE eccetdat ecceutil)
  add_executable(long_lines_trajectory tests/long_lines/trajectory.C)
  target_compile_definitions(long_lines_trajectory PRIVATE ${wxWidgets_DEFINITIONS})
  target_include_directories(long_lines_trajectory PRIVATE
    ${wxWidgets_INCLUDE_DIRS} ${XercesC_INCLUDE_DIRS})
  set(_long_lines_viz_libs eccewxviz eccewxinv eccevizsg eccemoiv ecceinv
    ${_gbs_libs} eccewxgui eccewxplotctrl eccewxthings)
  if(APPLE)
    target_link_libraries(long_lines_trajectory PRIVATE ${_long_lines_viz_libs}
      ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES} ${ECCE_X11_LIBS} jpeg freetype)
  else()
    target_link_libraries(long_lines_trajectory PRIVATE
      "$<LINK_GROUP:RESCAN,${_long_lines_viz_libs}>"
      ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES} ${ECCE_X11_LIBS} jpeg freetype)
  endif()
  add_executable(viz_atom_index_guard tests/viz/atom_index_guard.C)
  target_compile_definitions(viz_atom_index_guard PRIVATE ${wxWidgets_DEFINITIONS})
  target_include_directories(viz_atom_index_guard PRIVATE
    ${wxWidgets_INCLUDE_DIRS} ${XercesC_INCLUDE_DIRS})
  if(APPLE)
    target_link_libraries(viz_atom_index_guard PRIVATE ${_long_lines_viz_libs}
      ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES} ${ECCE_X11_LIBS} jpeg freetype)
  else()
    target_link_libraries(viz_atom_index_guard PRIVATE
      "$<LINK_GROUP:RESCAN,${_long_lines_viz_libs}>"
      ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES} ${ECCE_X11_LIBS} jpeg freetype)
  endif()
  add_test(NAME viz_atom_index_guard COMMAND viz_atom_index_guard)
  set_tests_properties(viz_atom_index_guard PROPERTIES TIMEOUT 40
    ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=atomindex;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/atomindex-home;XDG_CACHE_HOME=${CMAKE_BINARY_DIR}/atomindex-cache")
  # #1181: the box of an MD run around a structure without a cell.
  add_executable(viz_frame_box tests/viz/frame_box_test.C)
  target_compile_definitions(viz_frame_box PRIVATE ${wxWidgets_DEFINITIONS})
  target_include_directories(viz_frame_box PRIVATE
    ${wxWidgets_INCLUDE_DIRS} ${XercesC_INCLUDE_DIRS})
  if(APPLE)
    target_link_libraries(viz_frame_box PRIVATE ${_long_lines_viz_libs}
      ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES} ${ECCE_X11_LIBS} jpeg freetype)
  else()
    target_link_libraries(viz_frame_box PRIVATE
      "$<LINK_GROUP:RESCAN,${_long_lines_viz_libs}>"
      ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES} ${ECCE_X11_LIBS} jpeg freetype)
  endif()
  add_test(NAME viz_frame_box COMMAND viz_frame_box)
  set_tests_properties(viz_frame_box PROPERTIES TIMEOUT 40
    ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=framebox;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/framebox-home;XDG_CACHE_HOME=${CMAKE_BINARY_DIR}/framebox-cache")
  # #1430: a geometry trace on a replicated cell.
  add_executable(viz_trace_replicated tests/viz/trace_replicated_test.C)
  target_compile_definitions(viz_trace_replicated PRIVATE ${wxWidgets_DEFINITIONS})
  target_include_directories(viz_trace_replicated PRIVATE
    ${wxWidgets_INCLUDE_DIRS} ${XercesC_INCLUDE_DIRS})
  if(APPLE)
    target_link_libraries(viz_trace_replicated PRIVATE ${_long_lines_viz_libs}
      ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES} ${ECCE_X11_LIBS} jpeg freetype)
  else()
    target_link_libraries(viz_trace_replicated PRIVATE
      "$<LINK_GROUP:RESCAN,${_long_lines_viz_libs}>"
      ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES} ${ECCE_X11_LIBS} jpeg freetype)
  endif()
  add_test(NAME viz_trace_replicated COMMAND viz_trace_replicated)
  set_tests_properties(viz_trace_replicated PROPERTIES TIMEOUT 40
    ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=tracereplicated;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/tracereplicated-home;XDG_CACHE_HOME=${CMAKE_BINARY_DIR}/tracereplicated-cache")
  # The numbers behind surfaces, lattice planes, added atoms and frame cells.
  add_executable(viz_viewer_numbers tests/viz/viewer_numbers_test.C)
  target_compile_definitions(viz_viewer_numbers PRIVATE ${wxWidgets_DEFINITIONS})
  target_include_directories(viz_viewer_numbers PRIVATE
    ${wxWidgets_INCLUDE_DIRS} ${XercesC_INCLUDE_DIRS})
  if(APPLE)
    target_link_libraries(viz_viewer_numbers PRIVATE ${_long_lines_viz_libs}
      ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES} ${ECCE_X11_LIBS} jpeg freetype)
  else()
    target_link_libraries(viz_viewer_numbers PRIVATE
      "$<LINK_GROUP:RESCAN,${_long_lines_viz_libs}>"
      ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES} ${ECCE_X11_LIBS} jpeg freetype)
  endif()
  add_test(NAME viz_viewer_numbers COMMAND viz_viewer_numbers ${CMAKE_SOURCE_DIR})
  set_tests_properties(viz_viewer_numbers PROPERTIES TIMEOUT 120
    ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=viewernumbers;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/viewernumbers-home;XDG_CACHE_HOME=${CMAKE_BINARY_DIR}/viewernumbers-cache")
  # tests/beads (#1202): the commands that rebuild bonds, on a melt.
  add_executable(beads_commands_test tests/beads/beads_commands_test.C)
  target_compile_definitions(beads_commands_test PRIVATE ${wxWidgets_DEFINITIONS})
  target_include_directories(beads_commands_test PRIVATE
    ${wxWidgets_INCLUDE_DIRS} ${XercesC_INCLUDE_DIRS})
  if(APPLE)
    target_link_libraries(beads_commands_test PRIVATE ${_long_lines_viz_libs}
      ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES} ${ECCE_X11_LIBS} jpeg freetype)
  else()
    target_link_libraries(beads_commands_test PRIVATE
      "$<LINK_GROUP:RESCAN,${_long_lines_viz_libs}>"
      ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES} ${ECCE_X11_LIBS} jpeg freetype)
  endif()
  add_test(NAME beads_commands COMMAND beads_commands_test)
  set_tests_properties(beads_commands PROPERTIES TIMEOUT 60
    ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=beads;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/beads-home;XDG_CACHE_HOME=${CMAKE_BINARY_DIR}/beads-cache")
  # tests/pointgroup (#1541): the stored point group through edits, Undo, Redo.
  add_executable(pointgroup_commands_test tests/pointgroup/pointgroup_commands_test.C)
  target_compile_definitions(pointgroup_commands_test PRIVATE ${wxWidgets_DEFINITIONS})
  target_include_directories(pointgroup_commands_test PRIVATE
    ${wxWidgets_INCLUDE_DIRS} ${XercesC_INCLUDE_DIRS})
  if(APPLE)
    target_link_libraries(pointgroup_commands_test PRIVATE ${_long_lines_viz_libs}
      ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES} ${ECCE_X11_LIBS} jpeg freetype)
  else()
    target_link_libraries(pointgroup_commands_test PRIVATE
      "$<LINK_GROUP:RESCAN,${_long_lines_viz_libs}>"
      ${wxWidgets_LIBRARIES} ${XercesC_LIBRARIES} ${ECCE_X11_LIBS} jpeg freetype)
  endif()
  # The symmetry programs are looked up in $ECCE_HOME/bin.
  add_dependencies(pointgroup_commands_test autosym autosym_cpp getfrag getfrag_cpp genmol genmol_cpp)
  if(WIN32)
    set(_pg_home ${CMAKE_SOURCE_DIR})
  else()
    set(_pg_home ${CMAKE_BINARY_DIR}/pointgroup-ecce)
    file(MAKE_DIRECTORY ${_pg_home}/bin)
    file(CREATE_LINK ${CMAKE_SOURCE_DIR}/data ${_pg_home}/data SYMBOLIC)
    foreach(_h autosym autosym_cpp getfrag getfrag_cpp genmol genmol_cpp)
      file(CREATE_LINK ${CMAKE_BINARY_DIR}/${_h} ${_pg_home}/bin/${_h} SYMBOLIC)
    endforeach()
  endif()
  add_test(NAME pointgroup_commands COMMAND pointgroup_commands_test)
  set_tests_properties(pointgroup_commands PROPERTIES TIMEOUT 60
    ENVIRONMENT "ECCE_HOME=${_pg_home};ECCE_REALUSER=pointgroup;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/pointgroup-home;XDG_CACHE_HOME=${CMAKE_BINARY_DIR}/pointgroup-cache")
  foreach(_reader basis properties trajectory text)
    add_test(NAME long_lines_${_reader} COMMAND ${PYTHON3_EXECUTABLE}
      ${CMAKE_SOURCE_DIR}/tests/long_lines/run_test.py
      $<TARGET_FILE:long_lines_${_reader}>)
    set_tests_properties(long_lines_${_reader} PROPERTIES TIMEOUT 40)
  endforeach()
  # tests/spawn/dialog_command (#415): the Details dialog's command as a list,
  # from an ECCE folder with a space, quotes and an umlaut in its name.
  add_executable(dialog_command tests/spawn/dialog_command.C)
  target_include_directories(dialog_command PRIVATE ${XercesC_INCLUDE_DIRS})
  if(APPLE)
    target_link_libraries(dialog_command PRIVATE ${_gbs_libs} ${XercesC_LIBRARIES})
  else()
    target_link_libraries(dialog_command PRIVATE
      "$<LINK_GROUP:RESCAN,${_gbs_libs}>" ${XercesC_LIBRARIES})
  endif()
  add_test(NAME spawn_dialog_command
           COMMAND dialog_command ${CMAKE_CURRENT_SOURCE_DIR})
  set_tests_properties(spawn_dialog_command PROPERTIES TIMEOUT 120
    ENVIRONMENT "ECCE_HOME=${CMAKE_CURRENT_SOURCE_DIR}")
  # tests/basis/testCodeContraction (#942): ORCA's segmented copy of a
  # general contraction, compared with ORCA's own print of its basis.
  add_executable(gbscodecontraction tests/basis/testCodeContraction.C)
  target_include_directories(gbscodecontraction PRIVATE ${XercesC_INCLUDE_DIRS})
  if(APPLE)
    target_link_libraries(gbscodecontraction PRIVATE ${_gbs_libs} ${XercesC_LIBRARIES})
  else()
    target_link_libraries(gbscodecontraction PRIVATE
      "$<LINK_GROUP:RESCAN,${_gbs_libs}>" ${XercesC_LIBRARIES})
  endif()
  add_test(NAME gbscodecontraction COMMAND ${PYTHON3_EXECUTABLE}
    ${CMAKE_SOURCE_DIR}/tests/basis/code_contraction_test.py
    $<TARGET_FILE:gbscodecontraction>)
  set_tests_properties(gbscodecontraction PROPERTIES ENVIRONMENT
    "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=gbscodecontraction;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/gbscodecontraction-home")
  # tests/basis/testDuplicateOrbitalBasis (#497): identical orbital sets
  # listed twice for one element count once.
  add_executable(gbsdupbasis tests/basis/testDuplicateOrbitalBasis.C)
  target_include_directories(gbsdupbasis PRIVATE ${XercesC_INCLUDE_DIRS})
  if(APPLE)
    target_link_libraries(gbsdupbasis PRIVATE ${_gbs_libs} ${XercesC_LIBRARIES})
  else()
    target_link_libraries(gbsdupbasis PRIVATE
      "$<LINK_GROUP:RESCAN,${_gbs_libs}>" ${XercesC_LIBRARIES})
  endif()
  # The fitting sets of ECCE-QM are in the library but never offered (#1472).
  add_executable(gbsfitting tests/basis/testFittingNotOffered.C)
  target_include_directories(gbsfitting PRIVATE ${XercesC_INCLUDE_DIRS})
  if(APPLE)
    target_link_libraries(gbsfitting PRIVATE ${_gbs_libs} ${XercesC_LIBRARIES})
  else()
    target_link_libraries(gbsfitting PRIVATE
      "$<LINK_GROUP:RESCAN,${_gbs_libs}>" ${XercesC_LIBRARIES})
  endif()
  add_test(NAME gbsfitting COMMAND gbsfitting ${CMAKE_SOURCE_DIR}/data/admin/basissets)
  set_tests_properties(gbsfitting PROPERTIES ENVIRONMENT
    "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")
  # The radial functions the basis panel plots (#1199).
  add_executable(gbsradial tests/basis/testBasisRadial.C)
  target_include_directories(gbsradial PRIVATE ${XercesC_INCLUDE_DIRS})
  if(APPLE)
    target_link_libraries(gbsradial PRIVATE ${_gbs_libs} ${XercesC_LIBRARIES})
  else()
    target_link_libraries(gbsradial PRIVATE
      "$<LINK_GROUP:RESCAN,${_gbs_libs}>" ${XercesC_LIBRARIES})
  endif()
  add_test(NAME gbsradial COMMAND gbsradial ${CMAKE_SOURCE_DIR}/data/admin/basissets)
  set_tests_properties(gbsradial PROPERTIES ENVIRONMENT
    "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=gbsradial;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/gbsradial-home")
  add_test(NAME gbsdupbasis COMMAND gbsdupbasis)
  set_tests_properties(gbsdupbasis PROPERTIES ENVIRONMENT
    "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")
  add_test(NAME gbscoordsys
           COMMAND gbscoordsys ${CMAKE_CURRENT_SOURCE_DIR}/data/admin/basissets)
  set_tests_properties(gbscoordsys PROPERTIES ENVIRONMENT
    "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")
  # tests/mocomp: ecce-mocomp's Mulliken and c^2 compositions against
  # checked-in Multiwfn numbers (#161); re-derives them where Multiwfn is
  # installed (MULTIWFN, or Multiwfn_noGUI on PATH).
  add_test(NAME mocomp
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/mocomp/run_tests.py
                   ${CMAKE_BINARY_DIR})
  set_tests_properties(mocomp PROPERTIES TIMEOUT 300)
  add_test(NAME mocompspin
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/mocomp/spin_test.py
                   ${CMAKE_BINARY_DIR})
  set_tests_properties(mocompspin PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
  add_test(NAME mocomp_nh3_norms
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/mocomp/nh3_norms_test.py
                   ${CMAKE_BINARY_DIR})
  set_tests_properties(mocomp_nh3_norms PROPERTIES TIMEOUT 120)

  # tests/fragorb: fragment orbitals and MO composition in them (#301);
  # EHT against YAeHMOP, the projection against Multiwfn, ML6 classes.
  add_test(NAME fragorb
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/fragorb/run_tests.py
                   ${CMAKE_BINARY_DIR})
  set_tests_properties(fragorb PROPERTIES TIMEOUT 600)
  add_test(NAME fragreaders
           COMMAND fragreaders ${CMAKE_CURRENT_SOURCE_DIR}/tests/fragreaders/data)
  file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/fragreaders-home)
  set_tests_properties(fragreaders PROPERTIES ENVIRONMENT
    "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")
  add_test(NAME structlib_diatomics
           COMMAND structlib_diatomics
                   ${CMAKE_CURRENT_SOURCE_DIR}/data/client/StructureLibrary/Teaching/Diatomics)
  set_tests_properties(structlib_diatomics PROPERTIES ENVIRONMENT
    "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")
  # Every entry of the library: geometry, bond lengths, valences (no build needed).
  add_test(NAME structlib_all
           COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/structlib/library_check.py
                   ${CMAKE_CURRENT_SOURCE_DIR}/data/client/StructureLibrary)
  # Bond lengths, flatness and charge of the larger pi ligands (no build needed).
  add_test(NAME structlib_pi_ligands
           COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/structlib/pi_ligand_check.py
                   ${CMAKE_CURRENT_SOURCE_DIR}/data/client/StructureLibrary)
  # The named molecules are the right stereoisomers; skipped (77) without obabel.
  add_test(NAME structlib_stereo
           COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/structlib/stereo_check.py
                   ${CMAKE_CURRENT_SOURCE_DIR}/data/client/StructureLibrary)
  set_tests_properties(structlib_stereo PROPERTIES SKIP_RETURN_CODE 77)
  add_test(NAME structlib_pom
           COMMAND structlib_pom
                   ${CMAKE_CURRENT_SOURCE_DIR}/data/client/StructureLibrary/Inorganic/Polyoxometalates)
  set_tests_properties(structlib_pom PROPERTIES ENVIRONMENT
    "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")
  # Same under a decimal-comma locale; skipped (77) where it is not installed.
  add_test(NAME fragreaders_de
           COMMAND fragreaders ${CMAKE_CURRENT_SOURCE_DIR}/tests/fragreaders/data)
  set_tests_properties(fragreaders_de PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
    "LC_ALL=de_DE.utf8;ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")

  add_test(NAME launch
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/run_tests.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # #924: the start-up sweep of stale job folders and temp files.
  add_test(NAME launch_tmp_sweep
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/tmp_sweep_test.py
                   --build ${CMAKE_BINARY_DIR})
  set_tests_properties(launch_tmp_sweep PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
  # The compute host without python3 3.6+: the job store starts the Perl
  # monitor eccejobmonitor.pl and the job still completes.
  add_test(NAME launch_perl_monitor
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/run_tests.py
                   --build ${CMAKE_BINARY_DIR} --monitor-interpreter perl
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_perl_monitor PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  add_test(NAME launch_socketcomms
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/run_tests.py
                   --build ${CMAKE_BINARY_DIR} --job-comms socket
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_socketcomms PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # #989: the machine's QE pseudopotential directory and its launch check.
  add_test(NAME launch_qe_pseudodir
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/qe_pseudodir_test.py
                   --build ${CMAKE_BINARY_DIR})
  set_tests_properties(launch_qe_pseudodir PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
  # #1422: the code is not installed on the machine, so Launch says so.
  add_test(NAME launch_code_missing
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/code_missing_test.py
                   --build ${CMAKE_BINARY_DIR})
  set_tests_properties(launch_code_missing PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
  # #216: the same job with the data in a local folder, no data server.
  add_test(NAME launch_local
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/run_tests.py
                   --build ${CMAKE_BINARY_DIR} --local
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_local PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # #922: the same with a space and a-ring/a-umlaut/o-umlaut in HOME and the name.
  add_test(NAME launch_oddnames
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/run_tests.py
                   --build ${CMAKE_BINARY_DIR} --local --odd-names
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_oddnames PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # Scan Compare (#1095): scans of several calculations in one plot, Zero
  # modes, Join, CSV/PNG export, through the Builder's script hooks.
  add_test(NAME apps_scan_compare
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/scan_compare_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_scan_compare PROPERTIES TIMEOUT 900)
  # ECCE-QM, the bundled engine: water and triplet O2 created, run through
  # Launch in a local data folder, energies against ORCA, MOs normalised.
  if(ECCE_BUILD_QM)
    add_test(NAME launch_ecceqm
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/ecceqm_test.py
                     --build ${CMAKE_BINARY_DIR}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
    set_tests_properties(launch_ecceqm PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
    # #284: a stopped job monitor makes the job "out of contact", never
    # failed; a killed engine is reported gone by the machine check and is
    # final only from its output; silence past the reconnect time reconnects
    # with the job still running.
    add_test(NAME launch_contact
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/contact_test.py
                     --build ${CMAKE_BINARY_DIR}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
    set_tests_properties(launch_contact PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)
  endif()
  # #1091: counterpoise inputs, parser, and the water dimer run by ECCE-QM
  # (and ORCA when ECCE_ORCA names it); then through Launch.
  #  --qm only when ecce-qm is built: given, a missing engine fails the test.
  set(_cp_qm "")
  if(ECCE_BUILD_QM)
    set(_cp_qm --qm $<TARGET_FILE:ecce-qm>)
  endif()
  add_test(NAME counterpoise_input
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/counterpoise_test.py
                   --offline ${_cp_qm}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(counterpoise_input PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
  #  Tests that run ecce-qm exist only when it is built, so that a missing
  #  ecce-qm in a build that has it is a failure, not a skip (#1368).
  if(ECCE_BUILD_QM)
  add_test(NAME launch_counterpoise
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/counterpoise_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_counterpoise PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
  endif()

  add_test(NAME counterpoise_scan_input
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/counterpoise_scan_test.py --offline
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(counterpoise_scan_input PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
  if(ECCE_BUILD_QM)
  add_test(NAME launch_counterpoise_scan
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/counterpoise_scan_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_counterpoise_scan PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
  # Stretched NaCl: complexes start from the scan's orbitals (#1109).
  add_test(NAME launch_counterpoise_nacl_scan
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/counterpoise_nacl_scan_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_counterpoise_nacl_scan PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
  endif()

  # #1052: Psi4 (code pack), a water optimisation and a SAPT0 water dimer,
  # created and run through Launch; skipped (77) without Psi4.
  add_test(NAME launch_psi4
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/psi4_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_psi4 PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # #1613: a Psi4 GeoVib of water through Launch; the frequencies, IR
  # intensities and thermochemistry stored as the output prints them.
  add_test(NAME launch_psi4_freq
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/psi4_freq_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_psi4_freq PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # #1540, #1545: OpenMolcas and GPAW (code packs) run for real through Launch;
  # skipped (77) without pymolcas or gpaw.
  foreach(_code openmolcas gpaw)
    add_test(NAME launch_${_code}
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/${_code}_test.py
                     --build ${CMAKE_BINARY_DIR}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
    set_tests_properties(launch_${_code} PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)
  endforeach()
  # #329: CP2K, silicon and a NiO+U optimisation, created and run through
  # Launch in a local data folder; skipped (77) without cp2k.psmp and mpirun.
  add_test(NAME launch_cp2k
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/cp2k_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_cp2k PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
  # #1171: LAMMPS from its pack; skipped (77) without lmp and mpirun.
  if(ECCE_CODE_PACKS)
    add_test(NAME launch_lammps
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/lammps_test.py
                     --build ${CMAKE_BINARY_DIR}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
    set_tests_properties(launch_lammps PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
    # #752: the frames of a running job in the job store, with a stand-in for lmp.
    add_test(NAME launch_live_store
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/live_store_test.py
                     --build ${CMAKE_BINARY_DIR}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
    set_tests_properties(launch_live_store PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)
    # ECCE-PW (#1189), ECCE-MD (#1181), a GROMACS preparation run by LAMMPS
    # (#1482) and a water box built in ECCE, minimised and run as a liquid with its
    # MD Analysis (9.8.0); skipped (77) with ECCE_OFFER_PW or ECCE_OFFER_MD off, without lmp.
    foreach(_job eccepw eccemd lammps_prepared lammps_liquid)
      add_test(NAME launch_${_job}
               COMMAND ${PYTHON3_EXECUTABLE}
                       ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/${_job}_test.py
                       --build ${CMAKE_BINARY_DIR}
               WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
      set_tests_properties(launch_${_job} PROPERTIES TIMEOUT 1500 SKIP_RETURN_CODE 77)
    endforeach()
  endif()
  # #362: xtb, water energy and a methane optimisation, created and run
  # through Launch in a local data folder; skipped (77) without xtb.
  add_test(NAME launch_xtb
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/xtb_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_xtb PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # #1034: a harness-made xTB template (theory, run type) works with ecce-series.
  add_test(NAME launch_series_setup
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/series_setup_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_series_setup PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  # #682: CREST conformer search of n-butane (GFN-FF) through Launch; skipped
  # (77) without crest and xtb.
  add_test(NAME launch_crest
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/crest_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_crest PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # #682: xtb dock (aISS) of 18-crown-6 + K+ through Launch; skipped (77)
  # without xtb.  Uses a stand-in when this xtb's dock aborts.
  add_test(NAME launch_dock
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/dock_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_dock PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # #682: xTB "Conformer search (simple)" of n-butane and pentane through
  # Launch; skipped (77) without xtb.
  add_test(NAME launch_confsearch
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/confsearch_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_confsearch PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # #728: ecce-mlp with the mock calculator through Launch; skipped (77)
  # without ASE.
  add_test(NAME launch_mlp
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/mlp_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_mlp PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # ECCE-ML, the real program, through Launch with a small model of the tree;
  # every MLP run type.  Skipped (77) without ECCE_BUILD_ML.
  add_test(NAME launch_ecceml
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/ecceml_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_ecceml PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # The same with the published model medium-mpa-0: water Energy + Geometry,
  # silicon MD.  Skipped (77) when its file is not already in ~/.cache/mace.
  add_test(NAME launch_ecceml_mace
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/ecceml_mace_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_ecceml_mace PROPERTIES TIMEOUT 1500 SKIP_RETURN_CODE 77 LABELS long)
  # ECCE-SE through Launch, every run type; skipped (77) without ECCE_OFFER_SE.
  add_test(NAME launch_eccese
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/eccese_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_eccese PROPERTIES TIMEOUT 1500 SKIP_RETURN_CODE 77)
  # #728: MLP site screening (ecce-sites, ecce-site-screen) through Launch.
  add_test(NAME launch_site_screen
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/site_screen_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_site_screen PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)
  # #1599: the Organizer path (Screen Adsorption Sites, Launch Selected); needs Xvfb.
  add_test(NAME launch_site_screen_organizer
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/site_screen_test.py
                   --build ${CMAKE_BINARY_DIR} --organizer
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_site_screen_organizer PROPERTIES TIMEOUT 1500 SKIP_RETURN_CODE 77)
  # #961: Batch Add from SMILES, five xTB optimisations through Launch.
  add_test(NAME launch_batch_smiles
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/batch_smiles_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_batch_smiles PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)
  # #1373: a Vina template makes a docking series -- one receptor, one search
  # box, one calculation per ligand.  Nothing is launched.
  add_test(NAME launch_dock_series
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/dock_series_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_dock_series PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)
  # #1373 part 2: the comparison view of a docking series, over shipped docked
  # examples; the stored POSESCORE file is the oracle.  Local data, no session.
  add_test(NAME launch_dock_compare
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/dock_compare_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_dock_compare PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # #329: a CP2K calculation in the real Calculation Editor (script hook, private
  # Xvfb): settings sent as the dialogs send them, the saved deck checked.
  add_test(NAME launch_cp2k_calced
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/cp2k_calced_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_cp2k_calced PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # #492: Organizer Launch Selected submits several ready calculations with
  # their stored settings (private Xvfb, Organizer test hook); skipped (77)
  # without Xvfb.
  add_test(NAME launch_selected
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/launch_selected_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_selected PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # #687: ecce-launch launches Ready calculations inside the running
  # Organizer's session; skipped (77) without Xvfb.
  add_test(NAME ecce_launch
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/ecce_launch_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(ecce_launch PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # #830: ecce-launch --move cancels a pending Slurm job and resubmits elsewhere.
  add_test(NAME ecce_launch_move
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/ecce_launch_move_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(ecce_launch_move PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # #695: ecce-terminate cancels a running calculation inside the running
  # Organizer's session and keeps the given reason; skipped (77) without Xvfb.
  add_test(NAME ecce_terminate
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/ecce_terminate_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(ecce_terminate PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # ecce-move / ecce-rename go through the running Organizer's own move (#824);
  # skipped (77) without Xvfb.
  add_test(NAME ecce_move
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/ecce_move_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(ecce_move PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  add_test(NAME ecce_rerun
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/ecce_rerun_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(ecce_rerun PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # Register Machines' Test job button: finished, failed, no session (#857).
  add_test(NAME machregister_testjob
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/machregister_testjob_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(machregister_testjob PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # Several stored calculations into one workflow, with proposed links (#874).
  add_test(NAME ecce_workflow_create
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/ecce_workflow_create_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(ecce_workflow_create PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # ecce-reconnect asks the running Organizer to reconnect calculations;
  # skipped (77) without Xvfb.
  add_test(NAME ecce_reconnect
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/ecce_reconnect_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(ecce_reconnect PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # ecce-reparse re-parses stored outputs through the running Organizer;
  # skipped (77) without Xvfb.
  add_test(NAME ecce_reparse
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/ecce_reparse_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(ecce_reparse PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # ecce-fetch copies run-directory files into the Outputs through the
  # running Organizer; skipped (77) without Xvfb.
  add_test(NAME ecce_fetch
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/ecce_fetch_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(ecce_fetch PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # ecce-remote puts files into and runs commands in a run directory; skipped
  # (77) without Xvfb.
  add_test(NAME ecce_remote
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/ecce_remote_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(ecce_remote PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # #75: an ORCA job's final orbitals as the guess of the next (local data,
  # then a data server); skipped (77) without ORCA 6 under /opt/orca.
  add_test(NAME launch_orca_guess
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/orca_guess_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_orca_guess PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)
  add_test(NAME launch_orca_guess_central
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/orca_guess_test.py
                   --build ${CMAKE_BINARY_DIR} --central
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_orca_guess_central PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)

  # #614: MOPAC / Quantum ESPRESSO output that did not converge gives status
  # 241 through the generated job script; no code needed.
  add_test(NAME notconverged_gensub
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/notconverged_gensub_test.py)

  # #153: a QE band structure runs pw.x again only after a good SCF.
  add_test(NAME qe_bands_gensub
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/qe_bands_gensub_test.py)

  # #182: a Quantum ESPRESSO path is run by the neb.x beside pw.x.
  add_test(NAME qe_neb_gensub
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/qe_neb_gensub_test.py)

  # #1449: a node count of 0 is named, not a division by zero.
  add_test(NAME gensub_zero_nodes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/gensub_zero_nodes_test.py)

  # #526: GPUs in the job script (request line, mdrun flags, GPU build); none
  # without GPUs.
  add_test(NAME gensub_gpu
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/gensub_gpu_test.py)

  # A job whose module is missing on its node stops and names both; stand-ins
  # for Lmod and the Tcl modules under each sh found here.
  add_test(NAME gensub_module_missing
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/module_missing_test.py)

  # #1401: the machine's excluded nodes in the job script; gensub and the C++
  # check accept the same lists.
  add_test(NAME queues_exclude_nodes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues/exclude_nodes_test.py
                   --build ${CMAKE_BINARY_DIR})
  set_tests_properties(queues_exclude_nodes PROPERTIES TIMEOUT 300
                       SKIP_RETURN_CODE 77)

  # #614: an ORCA optimisation at its cycle limit ends Unsuccessful, not
  # Complete; skipped (77) without ORCA 6 under /opt/orca.
  add_test(NAME launch_orca_notconverged
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/orca_notconverged_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_orca_notconverged PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)

  # #957: input lines of 254 characters or more survive Launch, in the stored
  # deck and in the run directory; a stand-in ORCA, so it runs everywhere.
  add_test(NAME launch_long_lines
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/long_lines_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_long_lines PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)

  # #407: a Gaussian 16 job's checkpoint as the guess of the next; skipped (77)
  # without Gaussian 16 under /opt/gaussian/g16.
  add_test(NAME launch_g16_guess
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/g16_guess_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_g16_guess PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  add_test(NAME launch_g16_guess_central
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/g16_guess_test.py
                   --build ${CMAKE_BINARY_DIR} --central
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_g16_guess_central PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # #407: an NWChem job's final MO vectors as the guess of the next; skipped
  # (77) without nwchem.
  add_test(NAME launch_nwchem_guess
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/nwchem_guess_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_nwchem_guess PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  add_test(NAME launch_nwchem_guess_central
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/nwchem_guess_test.py
                   --build ${CMAKE_BINARY_DIR} --central
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_nwchem_guess_central PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # #407: an ECCE-QM job's final orbitals as the guess of the next.
  if(ECCE_BUILD_QM)
  add_test(NAME launch_ecceqm_guess
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/ecceqm_guess_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_ecceqm_guess PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  add_test(NAME launch_ecceqm_guess_central
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/ecceqm_guess_test.py
                   --build ${CMAKE_BINARY_DIR} --central
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_ecceqm_guess_central PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # A calculation folder that cannot be written when the job ends (#1479).
  add_test(NAME launch_store_write_fails
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/store_write_fails_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_store_write_fails PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  endif()

  foreach(_code mopac cp2k qe)
    foreach(_mode local central)
      set(_suffix "")
      set(_args "")
      if(_mode STREQUAL "central")
        set(_suffix "_central")
        set(_args --central)
      endif()
      add_test(NAME launch_${_code}_guess${_suffix}
               COMMAND ${PYTHON3_EXECUTABLE}
                       ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/${_code}_guess_test.py
                       --build ${CMAKE_BINARY_DIR} ${_args}
               WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
      set_tests_properties(launch_${_code}_guess${_suffix} PROPERTIES
                           TIMEOUT 900 SKIP_RETURN_CODE 77)
    endforeach()
  endforeach()

  # A GROMACS MD study through the real editors (private Xvfb), launches and
  # results; skipped (77) without gmx or Xvfb.  Needs the GUI apps built.
  add_test(NAME launch_gromacs
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/gromacs_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_gromacs PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)
  # The Run settings page's per-chain "Restrain chain" boxes on a prepared
  # two-chain system; grompp counts the restrained atoms.
  add_test(NAME launch_gromacs_chain_posres
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/gromacs_chain_posres_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_gromacs_chain_posres PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # Where a GROMACS task starts from in a chain (the provider's result, not
  # its attachment) and Launch Selected waiting for the provider (#735).
  add_test(NAME launch_gromacs_md_chain
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/gromacs_md_chain_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_gromacs_md_chain PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # A running GROMACS study task offers Terminate in its right-click menu (#731).
  add_test(NAME launch_md_terminate
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/md_terminate_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_md_terminate PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # A GROMACS Prepare (pdb2gmx, editconf, solvate, genion) and the Optimize
  # after it, through the real launch path; skipped (77) without gmx.
  # The GROMACS tutorial (help/src/gromacs-first-calculation.md): a protein
  # through New, Prepare, Optimize, Equilibrate and Dynamics, in the real editors.
  add_test(NAME launch_gromacs_protein_walk
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/gromacs_protein_walk_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_gromacs_protein_walk PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)
  # The whole umbrella-sampling lab chain on 2BEG (#762), shortened: Prepare,
  # Optimize, NPT, pull, windows, WHAM, all launched through ECCE; about an hour.
  add_test(NAME launch_umbrella_2beg
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/umbrella_2beg_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  # The same with all windows in one job (#1506).
  add_test(NAME launch_umbrella_2beg_together
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/umbrella_2beg_test.py
                   --build ${CMAKE_BINARY_DIR} --together
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_umbrella_2beg launch_umbrella_2beg_together PROPERTIES TIMEOUT 7200
                       SKIP_RETURN_CODE 77 LABELS long)
  # All umbrella windows in one job (#1506), from a local folder and from a data server.
  add_test(NAME launch_gromacs_windows_job
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/gromacs_windows_job_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  add_test(NAME launch_gromacs_windows_job_server
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/gromacs_windows_job_test.py
                   --build ${CMAKE_BINARY_DIR} --server
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_gromacs_windows_job launch_gromacs_windows_job_server
                       PROPERTIES TIMEOUT 3600 SKIP_RETURN_CODE 77)
  # The GROMACS run importer (#375): a finished run becomes a study whose
  # energies come from the job monitor's parse of the logs.
  add_test(NAME launch_gromacs_import
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/gromacs_import_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_gromacs_import PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  # #1038: a plain GROMACS run from the user's own .mdp/.gro/.top or .tpr.
  add_test(NAME launch_gromacs_run
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/gromacs_run_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_gromacs_run PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)
  # #1201: a Martini 3 bilayer launched from its files is stored as beads.
  add_test(NAME launch_martini
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/martini_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_martini PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  # #877: every GROMACS run gets the Speed Distribution and Displacement data
  # (mdanalysis in the job script), and so does an imported run directory.
  add_test(NAME launch_gromacs_md_analysis
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/gromacs_md_analysis_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_gromacs_md_analysis PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  # #877 steps 2-3: the box per frame, the fetched files, the client-side
  # mdanalysis, ecce-gmxanalysis against gmx itself and the MD Analysis panel.
  add_test(NAME launch_gromacs_md_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/gromacs_md_panel_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_gromacs_md_panel PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # The classic NWChem MD workflow (Prepare, Optimize, Energy, Dynamics), headless.
  add_test(NAME launch_nwchem_md_walk
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/nwchem_md_walk_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  # NWChem aborts in ARMCI (exit 216) beside other jobs; alone it passes.
  set_tests_properties(launch_nwchem_md_walk PROPERTIES TIMEOUT 3600 SKIP_RETURN_CODE 77
                       RUN_SERIAL TRUE)
  add_test(NAME launch_gromacs_prepare
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/gromacs_prepare_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_gromacs_prepare PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
  # Prepare with a system built by a code pack, and the settings the later
  # editors take from its topology (private Xvfb, no GROMACS); 77 without Xvfb.
  add_test(NAME prepare_pack_source
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/prepare_pack_source_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(prepare_pack_source PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)
  # The same settings for a step that is launched and was never opened.
  add_test(NAME run_settings_at_launch
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/run_settings_at_launch_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(run_settings_at_launch PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)
  # The MD Optimize editor and the Organizer's editor button for a GROMACS
  # and an NWChem MD study (private Xvfb); skipped (77) without Xvfb.
  add_test(NAME launch_md_editors
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/md_editors_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_md_editors PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  # The GROMACS Run control page starts at the top, with no empty band above
  # its first control, for each task type and window size (private Xvfb).
  add_test(NAME launch_md_runcontrol_layout
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/md_runcontrol_layout_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_md_runcontrol_layout PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  # Builder overlays, the Organizer thumbnail and New of MD studies, through
  # the controls' own event paths (private Xvfb); skipped (77) without Xvfb,
  # ImageMagick's import or python3-pil.
  add_test(NAME apps_builder_overlay
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_overlay_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_overlay PROPERTIES TIMEOUT 1200
                       SKIP_RETURN_CODE 77)
  # Speed Distribution and Displacement panels: Export, Compare, fit, and
  # the legend, line labels and text of a comparison (#1080).
  add_test(NAME apps_md_analysis_panels
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/md_analysis_panels_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_md_analysis_panels PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Umbrella sampling (#762): window tasks from a stored pull run, WHAM and
  # the PMF in the Pull Force panel; skipped (77) without gmx or Xvfb.
  add_test(NAME apps_umbrella_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/umbrella_panel_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_umbrella_panel PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # The whole umbrella workflow through real launches and the Builder's
  # panels, on a small ion pair (about 10 min on four threads).
  add_test(NAME apps_gromacs_umbrella_walk
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/gromacs_umbrella_walk_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_gromacs_umbrella_walk PROPERTIES TIMEOUT 2400 PROCESSORS 4
                       SKIP_RETURN_CODE 77 LABELS long)
  # Stepping and playing a geometry trace (GROMACS box, ORCA optimisation)
  # keeps a zoomed-in camera; skipped (77) without Xvfb.
  add_test(NAME apps_trace_camera
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/trace_camera_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_trace_camera PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # The MOPAC ammonia example's charges colour the atoms without closing the
  # Builder (#429); skipped (77) without Xvfb, import or python3-pil.
  add_test(NAME apps_example_charges
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/example_charges_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_example_charges PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Real (xdotool) clicks on atoms still select after File > Save, a second
  # Save and a switch back to the calculation (#423); skipped (77) without
  # Xvfb or xdotool.
  add_test(NAME apps_builder_save_pick
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_save_pick_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_save_pick PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Builder bond orders from the Bond tool, deleting atoms with their nubs,
  # a Select-mode drag box through the X server; skipped (77) without Xvfb
  # or xdotool.
  add_test(NAME apps_builder_edit_bugs
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_edit_bugs_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_edit_bugs PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Edit > Distort Bonds on an octahedral atom, and its undo (#619).
  add_test(NAME apps_builder_distort
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_distort_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_distort PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_builder_select_within
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_select_within_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_select_within PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Every script selection is drawn as well as stored (#1359).
  add_test(NAME apps_builder_selection_drawn
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_selection_drawn_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_selection_drawn PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_builder_import_pdb
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_import_pdb_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_import_pdb PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_builder_delete_undo
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_delete_undo_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_delete_undo PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_builder_dirty_execute
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_dirty_execute_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_dirty_execute PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_builder_pdb_open
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_pdb_open_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_pdb_open PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_builder_large_open
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_large_open_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_large_open PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
  add_test(NAME apps_builder_open_drawings
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_open_drawings_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_open_drawings PROPERTIES TIMEOUT 300
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_builder_large_open_stalls
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_large_open_stalls_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_large_open_stalls PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_builder_label_colour
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_label_colour_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_label_colour PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_builder_select_protein_ligand
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_select_protein_ligand_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_select_protein_ligand PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # A click in the Properties list selects the row clicked, also on a
  # scrolled list, with real X clicks (#965).
  # The Stress Tensor panel: principal stresses on the cell, pressure (#1015).
  add_executable(testStressTensor tests/stress/stress_tensor_test.C)
  target_include_directories(testStressTensor PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_link_libraries(testStressTensor PRIVATE ecceutil)
  add_test(NAME stress_tensor COMMAND testStressTensor)
  add_test(NAME apps_stress_tensor
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/stress_tensor_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_stress_tensor PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # MOs <-> Surfaces paints only the settled panel (#1263).
  add_test(NAME apps_props_switch_paint
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/props_switch_paint_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_props_switch_paint PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  add_test(NAME apps_property_list_click
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/property_list_click_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_property_list_click PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Edit > Take Coordinates From...: atoms from another structure, and undo (#620).
  add_test(NAME apps_builder_takecoords
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_takecoords_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_takecoords PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Tools > Add from SMILES... and Replace Group... (#833).
  add_test(NAME apps_builder_smiles
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_smiles_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_smiles PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # The Builder opens a CIF file (#358).
  add_test(NAME apps_builder_cif
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_cif_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_cif PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Beads in the running Builder: mixed units, undo, copy and paste (#1202).
  add_test(NAME apps_builder_beads
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_beads_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_beads PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Saved pictures: small spheres are there, none is cut between two tiles.
  add_test(NAME apps_image_tiles
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/image_tiles_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_image_tiles PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Build > Cut Cluster on quartz and a molecular crystal (#1033).
  add_test(NAME apps_builder_cut_cluster
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_cut_cluster_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_cut_cluster PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Build > Rotamers: 2-methoxyphenol, with xtb and with Clean's force field;
  # Complete Shell with Water, Ligands round an Ion, Ion Sites on a Cluster (#643).
  add_test(NAME apps_builder_rotamers
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_rotamers_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_rotamers PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Refine: the quick optimiser a pack offers, one undo, refusals (#1616).
  # The test finds ecce-se in the build tree (src/xtb is added further down).
  add_test(NAME apps_builder_refine
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_refine_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_refine PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Refine with the structure's own charge: library ion, SMILES (#1616).
  add_test(NAME apps_builder_refine_charge
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_refine_charge_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_refine_charge PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Build > Solvate: water round methanol, saved and undone (#1118).
  add_test(NAME apps_builder_solvate
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_solvate_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_solvate PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # No bond orders in building; Clean's derived orders and bond lengths (#439).
  add_test(NAME apps_builder_bond_model
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_bond_model_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_bond_model PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # The Bond button of the mode toolbar (#462).
  add_test(NAME apps_builder_bond_button
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/builder_bond_button_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_builder_bond_button PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # ECCE-QM Geometry and Vibration runs of water in the Builder: the IR
  # spectrum's sticks against the engine's output, the geometry trace.
  add_test(NAME apps_ecceqm_vib_builder
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/ecceqm_vib_builder_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_ecceqm_vib_builder PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Vibrational Frequencies in a Viewer too low for the spectrum shows the
  # table, and the spectrum again when the Viewer grows (#1568).
  add_test(NAME apps_nmode_fit_table
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/nmode_fit_table_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_nmode_fit_table PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # The vibration table's Sym and Mode columns for six molecules: the
  # textbook assignments through the panel, every cell whole at the docked
  # width, nothing widening the dock (#367).
  add_test(NAME apps_vibration_modes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/vibanalysis/panel_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/vibanalysis)
  set_tests_properties(apps_vibration_modes PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Mode composition window and the spectrum highlight (#486).
  add_test(NAME apps_mode_composition
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/modecomp/panel_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/modecomp)
  set_tests_properties(apps_mode_composition PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Geometry Step Plots listed only without a Geometry Trace (#1008).
  add_test(NAME apps_step_plots_listing
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/step_plots_listing_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_step_plots_listing PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # The Energies panel's groups and their fold state (#283).
  add_test(NAME apps_energies_groups
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/energies_groups_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_energies_groups PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # The Properties list groups spectra and diffraction by technique (#1079).
  add_test(NAME apps_property_groups
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/property_groups_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_property_groups PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # One Charges entry under Orbitals with a choice of method (#1554).
  add_test(NAME apps_charges_entry
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/charges_entry_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_charges_entry PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # The vibrational spectrum as CSV (#392).
  add_test(NAME apps_spectrum_csv
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/spectrum_csv_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_spectrum_csv PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Seeds (#953): the Lab 1 seed in the Builder's menus and panels.
  add_test(NAME apps_seed_builder
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/seed_builder_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_seed_builder PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Isotope Pattern panel: From structure, and the export of what is typed.
  add_test(NAME apps_isotope_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/isotope_panel_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_isotope_panel PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Contacts panel: the table of each frame against ecce_contacts.py (#693).
  add_test(NAME apps_contacts_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/contacts_panel_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_contacts_panel PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # One hydrogen-bond rule: the table lists what the view draws (#693).
  add_test(NAME apps_contacts_hbond_rule
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/contacts_hbond_rule_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_contacts_hbond_rule PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # UV/Vis Spectrum panel: velocity and length ECD, and the Compare list.
  add_test(NAME apps_uvvis_panel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/uvvis_panel_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_uvvis_panel PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # verifyinput's ecce-qm keyword list must match src/qm/input.cpp (#148).
  add_test(NAME ecceqm_checker_keywords
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/ecceqm/keywords_test.py)
  # SCF iteration and geometry step limits from the dialogs' keys to the deck
  # and back through the import (#504).
  add_test(NAME ecceqm_limits
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/ecceqm/limits_test.py)
  # The search from a reactant and a product: deck, checker, stored run (#1480).
  add_test(NAME ecceqm_two_ends
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/ecceqm/two_ends_test.py)
  # Refining an ensemble: deck, checker, stored run (#1590).
  add_test(NAME ecceqm_refine_input
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/ecceqm/refine_input_test.py)
  # A set contracted for a relativistic Hamiltonian (x2c, ZORA, DKH) is
  # refused with a warning: ECCE-QM has no such Hamiltonian.
  add_test(NAME ecceqm_relativistic_basis
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/ecceqm/relativistic_basis_test.py)
  # Launch warns before a large ECCE-QM run, never blocks (#248).
  add_test(NAME apps_ecceqm_size_warning
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/ecceqm_size_warning_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_ecceqm_size_warning PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # An 8.x eccejobmaster exports ECCE_TRANSPORT=pty; it must be ignored.
  add_test(NAME launch_legacy_transport
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/run_tests.py
                   --build ${CMAKE_BINARY_DIR} --legacy-transport pty
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_legacy_transport PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  add_test(NAME launch_jobwait
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/jobwait_test.py --control
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_jobwait PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
  add_test(NAME launch_cancel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/cancel_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_cancel PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  add_test(NAME launch_cancel_local
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/cancel_test.py
                   --build ${CMAKE_BINARY_DIR} --local
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_cancel_local PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Needs NWChem; skipped (77) without it.
  add_test(NAME launch_nwchem_restart_local
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/run_tests.py
                   --build ${CMAKE_BINARY_DIR} --local --nwchem-restart
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_nwchem_restart_local PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  add_test(NAME launch_waiting
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/waiting_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_waiting PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)
  # Reconnect Selected (#601): parked local jobs reconnected through the
  # Organizer's hooks; skipped (77) without Xvfb, mopac or the binaries.
  add_test(NAME launch_reconnect_selected
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/reconnect_selected_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_reconnect_selected PROPERTIES TIMEOUT 1200
                       SKIP_RETURN_CODE 77)
  # Session-start catch-up against a host that never sends the ssh banner
  # (#780): the Organizer survives and no libssh retry follows.
  add_test(NAME launch_silent_host_catchup
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/silent_host_catchup_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_silent_host_catchup PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Two windows catch up one job together: one monitor.
  add_test(NAME launch_two_reconnects
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/two_reconnects_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_two_reconnects PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # Reset for Rerun + Launch the moment the state is final: the old store
  # has left the run folder by then.
  add_test(NAME launch_rerun_at_once
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/rerun_at_once_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  add_test(NAME launch_rerun_at_once_server
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/rerun_at_once_test.py
                   --build ${CMAKE_BINARY_DIR} --server
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_rerun_at_once launch_rerun_at_once_server
                       PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  # An output file that cannot be copied back is named, not Complete.
  add_test(NAME launch_copy_back_short
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/copy_back_short_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_copy_back_short PROPERTIES TIMEOUT 600
                       SKIP_RETURN_CODE 77)
  # A Reconnect that cannot fetch the results again keeps the stored ones.
  add_test(NAME launch_reconnect_keeps_results
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/reconnect_keeps_results_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_reconnect_keeps_results PROPERTIES TIMEOUT 900
                       SKIP_RETURN_CODE 77)
  # Reconnect with the old job store still alive (#601).
  add_test(NAME launch_reconnect_race
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/reconnect_race_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_reconnect_race PROPERTIES TIMEOUT 1800
                       SKIP_RETURN_CODE 77)
  add_test(NAME launch_jobtimes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/jobtimes_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_jobtimes PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  add_test(NAME launch_filewait
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/filewait_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_filewait PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
  add_test(NAME launch_failed_output
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/failed_output_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_failed_output PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
  add_test(NAME launch_progress_final_chunk
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/progress_final_chunk_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_progress_final_chunk PROPERTIES TIMEOUT 180 SKIP_RETURN_CODE 77)
  add_test(NAME launch_scheduler_stderr
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/scheduler_stderr_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_scheduler_stderr PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
  # #636: a Slurm job cancelled on the machine ends the monitor (status 304).
  add_test(NAME launch_slurm_cancel
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/slurm_cancel_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_slurm_cancel PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
  # #855: a cancelled job leaves no program running in its run directory.
  add_test(NAME launch_terminate_leftover
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/terminate_leftover_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_terminate_leftover PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
  # #641: a pending Slurm job's reason and start reach ECCE once per change.
  add_test(NAME launch_slurm_pending
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/slurm_pending_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_slurm_pending PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
  # SGE: a suspended, rescheduled or held job is alive; job 12 is not job 120.
  add_test(NAME launch_sge_states
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/sge_states_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_sge_states PROPERTIES TIMEOUT 600)
  # A CONFIGURING or SUSPENDED Slurm job is alive, not finished.
  add_test(NAME launch_slurm_alive_states
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/slurm_alive_states_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_slurm_alive_states PROPERTIES TIMEOUT 300)
  add_test(NAME launch_machines
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/machines_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_machines PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
  add_test(NAME launch_queues_reload
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/queues_reload_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_queues_reload PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
  # #1577: a broken queue registration is reported, not fatal.
  add_test(NAME launch_queue_manager_missing
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/queue_manager_missing_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_queue_manager_missing PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)

  # tests/teaching -- introductory chemistry teaching calculations run end
  # to end through Launch, with NWChem, and checked against known answers.
  add_test(NAME teaching
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/teaching/run_tests.py
                   --build ${CMAKE_BINARY_DIR} --jobs 4
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/teaching)
  set_tests_properties(teaching PROPERTIES TIMEOUT 7200 SKIP_RETURN_CODE 77)

  add_test(NAME gensub_parity
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/gensub_parity_test.py)
  set_tests_properties(gensub_parity PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)

  # A code gensub has no method for brings its job step as a file (#1171).
  if(NOT WIN32)
    add_test(NAME gensub_code_step
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/gensub_code_step_test.py)
    set_tests_properties(gensub_code_step PROPERTIES TIMEOUT 120)
  endif()

  # ECCE-MD as a code (#1181), from the tree whether it is offered or not; the
  # inputs also go through ecce-md itself where it is built.
  set(_md_program)
  if(ECCE_BUILD_MD)
    set(_md_program --program $<TARGET_FILE:ecce-md>)
  endif()
  add_test(NAME eccemd_input
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/md/ecce_input_test.py ${_md_program})
  # The stored inputs of the class examples (#1183) are the generator's.
  add_test(NAME eccemd_examples
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/src/md/examples/make_examples.py --check)
  add_test(NAME eccemd_code
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/md/ecce_code_test.py)
  # The job script of the fresh runs is a shell script.
  if(WIN32)
    set(_md_program)
  endif()
  add_test(NAME eccemd_results
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/md/ecce_results_test.py ${_md_program})
  add_test(NAME eccemd_beads
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/md/ecce_beads_test.py ${_md_program}
                   --analysis $<TARGET_FILE:mdanalysis>)
  add_test(NAME eccemd_made_structure
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/md/made_structure_test.py ${_md_program})
  add_test(NAME md_frame_boxes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/md/box_test.py)
  add_test(NAME md_frame_times
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/md/frame_times_test.py ${CMAKE_CXX_COMPILER})
  add_test(NAME eccemd_analysis
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/md/ecce_analysis_test.py
                   --program $<TARGET_FILE:mdanalysis>)
  set_tests_properties(eccemd_analysis PROPERTIES SKIP_RETURN_CODE 77)
  # Runs stored without their trajectory file, as the class examples are (#1183).
  add_test(NAME eccemd_stored_frames
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/md/stored_frames_test.py
                   --program $<TARGET_FILE:mdanalysis>)
  set_tests_properties(eccemd_stored_frames PROPERTIES TIMEOUT 300)
  set_tests_properties(eccemd_input eccemd_examples eccemd_code eccemd_results eccemd_beads eccemd_made_structure eccemd_analysis PROPERTIES TIMEOUT 300)

  # Martini 3 bilayers for GROMACS (#1201): the builder alone, and one short run.
  add_test(NAME martini_bilayer
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/martini/bilayer_test.py)
  add_test(NAME martini_analysis
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/martini/analysis_test.py $<TARGET_FILE:mdanalysis>)
  add_test(NAME martini_beads_view
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/martini/beads_view_test.py)
  if(NOT WIN32)
    add_test(NAME martini_gmx
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/martini/gmx_test.py)
    set_tests_properties(martini_gmx PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77 PROCESSORS 2)
    add_test(NAME martini_prepare
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/martini/prepare_test.py)
    set_tests_properties(martini_prepare PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
  endif()

  # The order of the codes in New, the editor, Workflows and Preferences, from
  # the <ListPlace> entries of the descriptors and packs (#475).
  add_executable(listOrderTest tests/packs/list_order.C)
  target_include_directories(listOrderTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
  add_test(NAME packs_list_order
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/list_order_test.py
                   --program $<TARGET_FILE:listOrderTest>)
  # Merging the packs' blocks gives the document it always gave, without
  # searching all of it again for each block (#628).
  add_executable(packMergeTest tests/packs/pack_merge.C)
  # Exported, so that Xerces calls the test's counting function.
  set_target_properties(packMergeTest PROPERTIES ENABLE_EXPORTS ON)
  # A group: these libraries need each other, and GNU ld reads each once.
  if(APPLE)   # ld64 resolves the cycles itself and has no RESCAN group
    target_link_libraries(packMergeTest PRIVATE
      eccedsi eccedav eccecipc eccefaces eccexml eccetdat ecceutil
      ${XercesC_LIBRARIES} ${CMAKE_DL_LIBS})
  else()
    target_link_libraries(packMergeTest PRIVATE
      "$<LINK_GROUP:RESCAN,eccercmd;eccedsi;eccedav;eccecipc;eccefaces;eccexml;eccetdat;ecceutil>"
      ${XercesC_LIBRARIES} ${CMAKE_DL_LIBS})
  endif()
  add_test(NAME packs_merge
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/pack_merge_test.py
                   --program $<TARGET_FILE:packMergeTest>)
  # What those lists say about a code, from its <CodeEntry> (#475).
  add_executable(codeEntryTest tests/packs/code_entry.C)
  target_include_directories(codeEntryTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
  add_test(NAME packs_code_entry
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/code_entry_test.py
                   --program $<TARGET_FILE:codeEntryTest>)

  # LAMMPS (#1171), a code that is a pack only: its files are tested from the
  # tree in both builds, through Launch only where packs exist (launch_lammps).
  add_test(NAME packs_lammps
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/lammps_pack_test.py)
  add_test(NAME lammps_input
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/input_test.py)
  add_test(NAME lammps_analysis
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/analysis_test.py
                   --program $<TARGET_FILE:mdanalysis>)
  set_tests_properties(lammps_analysis PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
  # Energy terms, rms, rmsf, gyrate and hbond of a stored LAMMPS run, shared with GROMACS.
  add_test(NAME lammps_shared_analyses
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/shared_analyses_test.py
                   --program $<TARGET_FILE:mdanalysis>)
  set_tests_properties(lammps_shared_analyses PROPERTIES TIMEOUT 300)
  # Ionic conductivity of a stored LAMMPS run: the data file's charges, Mg2+ with q^2 = 4.
  add_test(NAME lammps_conductivity
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/conductivity_test.py
                   --program $<TARGET_FILE:mdanalysis>)
  set_tests_properties(lammps_conductivity PROPERTIES TIMEOUT 300)
  # The class example's input and script (#1177); the run itself takes hours.
  add_test(NAME lammps_example
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/example_test.py)
  set_tests_properties(packs_lammps lammps_input lammps_example PROPERTIES TIMEOUT 300)
  if(NOT WIN32)
    add_test(NAME lammps_runs
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/runs_test.py)
    add_test(NAME lammps_data
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/data_test.py)
    add_test(NAME lammps_molecules
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/molecules_test.py)
    set_tests_properties(lammps_molecules PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
    add_test(NAME lammps_shipped_ff
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/shipped_ff_test.py)
    set_tests_properties(lammps_shipped_ff PROPERTIES TIMEOUT 300)
    add_test(NAME lammps_built_system
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/built_test.py)
    set_tests_properties(lammps_built_system PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
    add_test(NAME lammps_molecular
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/molecular_test.py)
    set_tests_properties(lammps_molecular PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
    add_test(NAME lammps_mineral_ions
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/ions_test.py)
    set_tests_properties(lammps_mineral_ions PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
    add_test(NAME lammps_martini
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/martini_test.py)
    set_tests_properties(lammps_martini PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
    add_test(NAME lammps_clay
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/clay_test.py)
    set_tests_properties(lammps_clay PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
    add_test(NAME lammps_prepared
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/prepared_test.py)
    set_tests_properties(lammps_prepared PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
    add_test(NAME lammps_results
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/results_test.py)
    set_tests_properties(lammps_results PROPERTIES TIMEOUT 300)
    add_test(NAME lammps_stages
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/stages_test.py)
    set_tests_properties(lammps_stages PROPERTIES TIMEOUT 300)
    add_test(NAME lammps_held
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/held_test.py)
    set_tests_properties(lammps_held PROPERTIES TIMEOUT 300)
    add_test(NAME lammps_cell_shape
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/cell_shape_test.py)
    set_tests_properties(lammps_cell_shape PROPERTIES TIMEOUT 300)
    add_test(NAME lammps_restraints
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/restraints_test.py)
    set_tests_properties(lammps_restraints PROPERTIES TIMEOUT 600)
    add_test(NAME lammps_reaxff
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/reaxff_test.py)
    set_tests_properties(lammps_reaxff PROPERTIES TIMEOUT 600)
    add_test(NAME lammps_frame_bonds
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/frame_bonds_test.py)
    # The energies of SNAP against its published definition; the run itself
    # needs a LAMMPS with ML-SNAP, which Debian's is not.
    add_test(NAME lammps_learned
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/learned_test.py)
    set_tests_properties(lammps_learned PROPERTIES TIMEOUT 300)
    add_test(NAME lammps_metals
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/metals_test.py)
    set_tests_properties(lammps_metals PROPERTIES TIMEOUT 600)
    add_test(NAME lammps_elastic
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/elastic_test.py)
    set_tests_properties(lammps_elastic PROPERTIES TIMEOUT 600)
    add_test(NAME lammps_heat
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/heat_test.py $<TARGET_FILE:mdanalysis>)
    set_tests_properties(lammps_heat PROPERTIES TIMEOUT 600)
    add_test(NAME lammps_beads
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/lammps/beads_test.py)
    set_tests_properties(lammps_beads PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
    set_tests_properties(lammps_runs lammps_data PROPERTIES TIMEOUT 900 PROCESSORS 2 SKIP_RETURN_CODE 77)
  endif()

  # Code packs (#475), only in the flag-ON build. Label packs-pending: waits
  # for a later stage of #475 and is expected to fail until then (none now).
  if(ECCE_CODE_PACKS)
    add_test(NAME packs_cli
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/ecce_pack_cli_test.py)
    foreach(_pack G09 G03)
      string(TOLOWER ${_pack} _lc)
      add_test(NAME packs_${_lc}
               COMMAND ${PYTHON3_EXECUTABLE}
                       ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/gaussian_pack_test.py --pack ${_pack})
      # The zip the code_packs target built, so the test checks the artifact itself.
      set_tests_properties(packs_${_lc} PROPERTIES TIMEOUT 2400 LABELS packs
                           ENVIRONMENT "ECCE_PACK_ZIP=${CMAKE_BINARY_DIR}/packs/${_pack}-1.0.0.zip")
    endforeach()
    add_test(NAME packs_gensub_staging
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/gensub_staging_test.py)
    add_test(NAME packs_example_foo
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/example_foo_test.py)
    set_tests_properties(packs_example_foo PROPERTIES TIMEOUT 300 LABELS packs)
    add_test(NAME packs_psi4
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/psi4_pack_test.py)
    set_tests_properties(packs_psi4 PROPERTIES TIMEOUT 300 LABELS packs)
    add_test(NAME packs_openmolcas
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/openmolcas_pack_test.py)
    set_tests_properties(packs_openmolcas PROPERTIES TIMEOUT 300 LABELS packs)
    add_test(NAME packs_gpaw
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/gpaw_pack_test.py)
    set_tests_properties(packs_gpaw PROPERTIES TIMEOUT 300 LABELS packs)
    add_test(NAME packs_mopac
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/mopac_pack_test.py)
    add_test(NAME packs_cp2k
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/cp2k_pack_test.py)
    set_tests_properties(packs_cp2k PROPERTIES TIMEOUT 2400 LABELS packs
                         ENVIRONMENT "ECCE_CP2K_PACK_ZIP=${CMAKE_BINARY_DIR}/packs/CP2K-1.0.0.zip")
    add_test(NAME packs_qe
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/qe_pack_test.py)
    set_tests_properties(packs_qe PROPERTIES TIMEOUT 2400 LABELS packs
                         ENVIRONMENT "ECCE_QE_PACK_ZIP=${CMAKE_BINARY_DIR}/packs/QuantumESPRESSO-1.0.0.zip")
    add_test(NAME packs_g16
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/g16_pack_test.py)
    set_tests_properties(packs_g16 PROPERTIES TIMEOUT 2400 LABELS packs
                         ENVIRONMENT "ECCE_G16_PACK_ZIP=${CMAKE_BINARY_DIR}/packs/G16-1.0.0.zip")
    add_test(NAME packs_gromacs
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/gromacs_pack_test.py)
    set_tests_properties(packs_gromacs PROPERTIES TIMEOUT 2400 LABELS packs
                         ENVIRONMENT "ECCE_PACK_ZIP=${CMAKE_BINARY_DIR}/packs/GROMACS-1.0.0.zip")
    add_test(NAME packs_nwchem
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/nwchem_pack_test.py)
    set_tests_properties(packs_nwchem PROPERTIES TIMEOUT 2400 LABELS packs
                         ENVIRONMENT "ECCE_PACK_ZIP=${CMAKE_BINARY_DIR}/packs/NWChem-1.0.0.zip")
    foreach(_pack xTB CREST MLP ORCA)
      string(TOLOWER ${_pack} _lc)
      add_test(NAME packs_${_lc}
               COMMAND ${PYTHON3_EXECUTABLE}
                       ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/xtb_pack_test.py --pack ${_pack})
      set_tests_properties(packs_${_lc} PROPERTIES TIMEOUT 2400 LABELS packs
                           ENVIRONMENT "ECCE_PACK_ZIP=${CMAKE_BINARY_DIR}/packs/${_pack}-1.0.0.zip")
    endforeach()
    # The packs that come with ECCE; the program gives the C++ search path.
    add_executable(packDirsTest tests/packs/pack_dirs.C)
    target_include_directories(packDirsTest PRIVATE ${XercesC_INCLUDE_DIRS})
    target_link_libraries(packDirsTest PRIVATE ecceutil ${XercesC_LIBRARIES})
    add_test(NAME packs_preinstalled
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/preinstalled_test.py
                     --program $<TARGET_FILE:packDirsTest>)
    # What a user of 9.7.0 has, against 9.7.0's own scripts from git; skips
    # without the history.
    add_test(NAME packs_upgrade_97
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/upgrade_97_test.py)
    set_tests_properties(packs_upgrade_97 PROPERTIES TIMEOUT 900
                         SKIP_RETURN_CODE 77 LABELS packs)
    add_test(NAME packs_spaces
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/spaces_test.py)
    set_tests_properties(packs_spaces PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
    add_test(NAME packs_examples
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/examples_pack_test.py
                     --program $<TARGET_FILE:packDirsTest>)
    add_test(NAME packs_index
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/index_test.py)
    set_tests_properties(packs_cli packs_examples packs_mopac packs_index packs_gensub_staging packs_preinstalled PROPERTIES
                         TIMEOUT 2400 LABELS packs)
    set_tests_properties(packs_index PROPERTIES ENVIRONMENT "ECCE_PACK_BUILT=${CMAKE_BINARY_DIR}/packs")
    # The release assets: each pack that does not come with ECCE installs by
    # name from their index, and ecce-pack's default index is the release's.
    add_test(NAME packs_downloads
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/downloads_test.py)
    set_tests_properties(packs_downloads PROPERTIES TIMEOUT 600 LABELS packs
                         ENVIRONMENT "ECCE_PACK_DOWNLOADS=${CMAKE_BINARY_DIR}/packs/downloads")
    set_tests_properties(packs_mopac PROPERTIES
                         ENVIRONMENT "ECCE_MOPAC_PACK_ZIP=${CMAKE_BINARY_DIR}/packs/MOPAC-1.0.1.zip;ECCE_PACK_DESCRIPTORS=${CMAKE_BINARY_DIR}/packs/descriptors")
    if(NOT WIN32)
      add_test(NAME apps_packs_offered
               COMMAND ${PYTHON3_EXECUTABLE}
                       ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/packs_offered_test.py
               WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
      # An old Gaussian-09 calculation with and without the pack.
      add_test(NAME apps_packs_missing
               COMMAND ${PYTHON3_EXECUTABLE}
                       ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/packs_missing_test.py
               WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
      # A pack installed by hand is offered at once, a shipped one only when ticked.
      add_test(NAME apps_packs_handinstalled
               COMMAND ${PYTHON3_EXECUTABLE}
                       ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/packs_handinstalled_test.py
               WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
      set_tests_properties(apps_packs_offered apps_packs_missing apps_packs_handinstalled PROPERTIES TIMEOUT 1200
                           SKIP_RETURN_CODE 77 LABELS packs)
    endif()
  else()
    # OFF install leaves out no file of a pack that is not pack_only (#475); reads
    # this build's cmake_install.cmake.
    add_test(NAME packs_off
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/packs_off_test.py ${CMAKE_BINARY_DIR})
    set_tests_properties(packs_off PROPERTIES LABELS packs)
  endif()

  # RunMgmt::checkOnMachine output-stat snippet against original Perl stat (#868).
  add_test(NAME runmgmt_stat
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/runmgmt_stat_test.py)

  add_test(NAME ircend_parity
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/parsers/ircend_parity_test.py)
  set_tests_properties(ircend_parity PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)

  # tests/csh2sh -- ecce-csh2sh and the csh rules gensub shares with it: fixtures
  # converted and reported, converted snippets run under dash against tcsh's own
  # environment, backups and idempotence, and the launcher's once-per-version
  # run.  The tcsh comparisons skip without tcsh.
  add_test(NAME csh2sh
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/csh2sh/run_tests.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/csh2sh)
  set_tests_properties(csh2sh PROPERTIES TIMEOUT 300)

  # tests/queues -- batch-queue support.  "queues" needs no scheduler: gensub
  # scripts against golden files, and PBS/LSF/Moab against stand-in clients.
  # "queues_slurm", "queues_sge" and "queues_htcondor" use this machine's real
  # scheduler and SKIP without one.
  add_test(NAME queues
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues/run_tests.py
                   --build ${CMAKE_BINARY_DIR} --suite local
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues)
  set_tests_properties(queues PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
  # CONFIG precedence (C++ against gensub), processmachine's writer, and what
  # a central server publishes to -remote clients; needs only perl and curl.
  add_test(NAME queues_config
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues/config_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues)
  set_tests_properties(queues_config PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
  # The configuration file carries what Register Machines can set.
  add_test(NAME queues_machine_profile
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues/machine_profile_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues)
  set_tests_properties(queues_machine_profile PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
  # Which layer a machine comes from (user, server, install) and localhost.
  add_test(NAME queues_layers
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues/layers_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues)
  set_tests_properties(queues_layers PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
  add_test(NAME queues_configedit
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues/configedit_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues)
  set_tests_properties(queues_configedit PROPERTIES TIMEOUT 300
                       SKIP_RETURN_CODE 77)
  # Memory-unit and submit-header-warning (#829) drivers; header-only, no ECCE.
  add_test(NAME machregister_units
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/machregister/run_tests.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/machregister)
  set_tests_properties(machregister_units PROPERTIES TIMEOUT 120)
  # The program names, signatures and examples in the .edml files; no build.
  add_test(NAME machregister_program_texts
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/machregister/program_texts_test.py)
  set_tests_properties(machregister_program_texts PROPERTIES TIMEOUT 60)
  # Register Machines through its real window under Xvfb (test hook), user,
  # -remote and -admin; SKIPs without Xvfb.
  add_test(NAME machregister_gui
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/machregister/gui_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/machregister)
  set_tests_properties(machregister_gui PROPERTIES TIMEOUT 1200
                       SKIP_RETURN_CODE 77)
  # Remote Browse's listing parser and paths (wx-free, header-only).
  add_executable(remotelisting_test tests/machregister/remotelisting_test.C)
  add_test(NAME machregister_remotelisting COMMAND remotelisting_test)
  # First-start registration finds the codes on the PATH (#377).
  add_executable(localcodes tests/machregister/localcodes.C)
  target_include_directories(localcodes PRIVATE ${XercesC_INCLUDE_DIRS})
  target_link_libraries(localcodes PRIVATE
    eccecommxt eccecomm eccercmd eccedsi eccedav eccecipc eccefaces eccexml
    eccetdat ecceutil eccedsi eccedav eccecipc eccefaces eccexml eccetdat
    ecceutil ${XercesC_LIBRARIES})
  add_test(NAME machregister_localcodes
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/machregister/localcodes_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/machregister)
  set_tests_properties(machregister_localcodes PROPERTIES TIMEOUT 120
                       SKIP_RETURN_CODE 77)
  # The Launcher's "Machine settings..." button and its reload after a save.
  add_test(NAME help_pages
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/help/check.py
                   ${CMAKE_CURRENT_SOURCE_DIR}/help/src
                   ${CMAKE_BINARY_DIR}/help-check)
  add_test(NAME machregister_launcher
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/machregister/launcher_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/machregister)
  # Allocation profile rules (#541): file format, which profile opens.
  add_test(NAME machregister_profiles
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/machregister/profiles_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/machregister)
  set_tests_properties(machregister_profiles PROPERTIES TIMEOUT 120
                       SKIP_RETURN_CODE 77)
  set_tests_properties(machregister_launcher PROPERTIES TIMEOUT 300
                       SKIP_RETURN_CODE 77)
  # The Machine Browser's "Machine settings..." button (#234).
  add_test(NAME machregister_browser
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/machregister/browser_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/machregister)
  set_tests_properties(machregister_browser PROPERTIES TIMEOUT 300
                       SKIP_RETURN_CODE 77)
  add_test(NAME queues_publish
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues/publish_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues)
  set_tests_properties(queues_publish PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
  # ecce -admin on a -remote client: ecce-site-admin on a simulated central
  # server, publishing, and the client's ecce-remote-setup --refresh (#234).
  add_test(NAME queues_siteadmin
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues/siteadmin_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues)
  set_tests_properties(queues_siteadmin PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
  add_test(NAME queues_slurm
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues/run_tests.py
                   --build ${CMAKE_BINARY_DIR} --suite slurm
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues)
  set_tests_properties(queues_slurm PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)
  foreach(qm sge htcondor)
    add_test(NAME queues_${qm}
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues/run_tests.py
                     --build ${CMAKE_BINARY_DIR} --suite ${qm}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/queues)
    set_tests_properties(queues_${qm} PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)
  endforeach()
endif()

# ecce-qm: the small built-in HF/DFT engine (src/qm), registered as the code
# "ECCE-QM" (data/client/cap/ECCE-QM.edml).  On by default, in every package.
# It fetches libcint (always), and libxc and Eigen unless the system has them
# (Debian: libxc-dev libeigen3-dev as build dependencies), at configure time.
# See docs/qm/README.md.
if(ECCE_BUILD_QM)
  add_subdirectory(src/qm)
  install(TARGETS ecce-qm RUNTIME DESTINATION bin COMPONENT client)
endif()
# ecce-se: GFN2-xTB (#1520), the code ECCE-SE.
if(ECCE_BUILD_SE)
  add_subdirectory(src/xtb)
endif()
if(ECCE_OFFER_SE)
  install(TARGETS ecce-se RUNTIME DESTINATION bin COMPONENT client)
endif()
# ecce-pw: the built-in plane-wave code (#1032), docs/pw/README.md; installed
# with its pseudopotentials and their licence with ECCE_OFFER_PW.
if(ECCE_BUILD_PW)
  add_subdirectory(src/pw)
endif()
# ecce-ml: MACE models without PyTorch (#955). ecce-mlp-driver has the same code
# inside; the notice names mace and e3nn, from which formulas are derived.
if(ECCE_BUILD_ML)
  add_subdirectory(src/ml)
  install(TARGETS ecce-ml RUNTIME DESTINATION bin COMPONENT client)
  install(FILES ${CMAKE_SOURCE_DIR}/src/ml/NOTICE.txt
          DESTINATION doc/licenses RENAME ecce-ml-NOTICE.TXT COMPONENT client)
endif()
if(ECCE_OFFER_PW)
  install(TARGETS ecce-pw RUNTIME DESTINATION bin COMPONENT client)
  install(DIRECTORY ${CMAKE_SOURCE_DIR}/third_party/pseudodojo
          DESTINATION data/client COMPONENT client)
endif()
# ECCE-PW as a code (#1189), from the tree whether it is offered or not.
if(PYTHON3_EXECUTABLE)
  set(_pw_program)
  if(ECCE_BUILD_PW)
    set(_pw_program --program $<TARGET_FILE:ecce-pw>)
  endif()
  add_test(NAME eccepw_input
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/pw/ecce_input_test.py ${_pw_program})
  set_tests_properties(eccepw_input PROPERTIES TIMEOUT 300)
  if(TARGET cifio)  # a CIF's 0.33333 keeps its symmetry up to the inputs (#1525)
    set(_cif_pw)
    if(ECCE_BUILD_PW)
      set(_cif_pw $<TARGET_FILE:ecce-pw>)
    endif()
    add_test(NAME cif_symmetry
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/cifio/cif_symmetry_test.py
                     $<TARGET_FILE:cifio> ${_cif_pw})
  endif()
  add_test(NAME eccepw_results
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/pw/ecce_results_test.py ${_pw_program})
  set_tests_properties(eccepw_results PROPERTIES TIMEOUT 300)
endif()
if(PYTHON3_EXECUTABLE)  # needs neither program (#1190)
  add_test(NAME eccepw_validation_reference
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/pw/validation_reference_test.py)
  set_tests_properties(eccepw_validation_reference PROPERTIES TIMEOUT 60)
  if(ECCE_BUILD_PW)  # this ecce-pw against the stored numbers of pw.x
    add_test(NAME eccepw_validation_run
             COMMAND ${PYTHON3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tests/pw/validation_reference_test.py
                     --run $<TARGET_FILE:ecce-pw> ${CMAKE_CURRENT_SOURCE_DIR}/third_party/pseudodojo/pbe)
    set_tests_properties(eccepw_validation_run PROPERTIES TIMEOUT 900 PROCESSORS 2)
  endif()
endif()
# ecce-md: the built-in classical MD engine (#1031), docs/md/README.md; as a
# code of ECCE only with ECCE_OFFER_MD.
if(ECCE_BUILD_MD)
  add_subdirectory(src/md)
  install(TARGETS ecce-md RUNTIME DESTINATION bin COMPONENT client)
endif()
# The MO composition's Loewdin S^1/2 is a dense eigenproblem of the whole
# basis (thousands of functions for a metal cluster): Eigen's solver takes
# seconds where the Jacobi fallback takes minutes.
if(NOT TARGET Eigen3::Eigen)
  find_package(Eigen3 3.3 CONFIG QUIET)
endif()
if(TARGET Eigen3::Eigen)
  target_link_libraries(eccetdat PRIVATE Eigen3::Eigen)
  target_compile_definitions(eccetdat PRIVATE ECCE_HAVE_EIGEN)
endif()

# Loewdin composition (#170) and the cluster-sized S^1/2.
add_executable(lowdin_composition_test tests/symmetry/testLowdinComposition.C)
target_link_libraries(lowdin_composition_test PRIVATE eccetdat ecceutil)
add_test(NAME lowdin_composition COMMAND lowdin_composition_test)

# tests/boxshape (#930): GROMACS dodecahedron / truncated octahedron cell.
add_executable(box_shape_test tests/boxshape/box_shape_test.C)
target_link_libraries(box_shape_test PRIVATE eccetdat ecceutil)
add_test(NAME box_shape COMMAND box_shape_test ${CMAKE_SOURCE_DIR}/tests/boxshape/fixtures)

# HOMO and LUMO of the MO table, also with a hole below the highest orbital.
add_executable(frontier_levels_test tests/frontier/frontier_levels_test.C)
add_test(NAME frontier_levels COMMAND frontier_levels_test)

# tests/dotcloud (#786): dots of an orbital cloud against 1s and 2p integrals.
add_executable(dot_cloud_test tests/dotcloud/dot_cloud_test.C)
target_link_libraries(dot_cloud_test PRIVATE eccetdat ecceutil)
add_test(NAME dot_cloud COMMAND dot_cloud_test)

# ecce-results: the converters' command line.  `write` reads a stored
# calculation, so it links the data-store libraries like the other CLIs.
if(ECCE_HAVE_RESULTSH5)
  add_executable(ecce-results src/tdat/resultsh5/ecce_results.C)
  target_include_directories(ecce-results PRIVATE ${XercesC_INCLUDE_DIRS})
  target_link_libraries(ecce-results PRIVATE
    eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
    ${XercesC_LIBRARIES} Threads::Threads)
  install(TARGETS ecce-results RUNTIME DESTINATION bin COMPONENT client)
  # Fragment-orbital analysis and OPDOS from results.h5 files (#201, #171).
  add_executable(ecce-fragorb src/tdat/resultsh5/ecce_fragorb.C)
  target_link_libraries(ecce-fragorb PRIVATE eccetdat ecceutil Threads::Threads)
  install(TARGETS ecce-fragorb RUNTIME DESTINATION bin COMPONENT client)
  # Natural population analysis from results.h5 (#1054).
  add_executable(ecce-npa src/tdat/resultsh5/ecce_npa.C)
  target_include_directories(ecce-npa PRIVATE ${XercesC_INCLUDE_DIRS})
  target_link_libraries(ecce-npa PRIVATE
    eccedsi eccedav eccecipc eccefaces eccexml eccetdat eccedsi eccexml ecceutil
    ${XercesC_LIBRARIES} Threads::Threads)
  install(TARGETS ecce-npa RUNTIME DESTINATION bin COMPONENT client)
  include(${CMAKE_SOURCE_DIR}/tests/npa/tests.cmake OPTIONAL)
  include(${CMAKE_SOURCE_DIR}/tests/fragorb_h5/tests.cmake OPTIONAL)
  include(${CMAKE_SOURCE_DIR}/tests/resultsh5/tests.cmake OPTIONAL)
endif()

# Windows: programs linked outside ecce_app's RESCAN group can name eccetdat
# before eccedsi pulls in eccercmd, whose RCommand needs AuthCache (eccetdat);
# GNU ld then misses it.  eccercmd cannot depend on eccetdat there (it is a
# group member), so such programs get eccercmd eccetdat ecceutil at the end.
if(WIN32)
  get_property(_ecce_targets DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY BUILDSYSTEM_TARGETS)
  foreach(_t IN LISTS _ecce_targets)
    get_target_property(_type ${_t} TYPE)
    if(NOT _type STREQUAL "EXECUTABLE")
      continue()
    endif()
    get_target_property(_libs ${_t} LINK_LIBRARIES)
    if(NOT _libs OR "${_libs}" MATCHES "LINK_GROUP")
      continue()
    endif()
    if("eccedsi" IN_LIST _libs OR "eccercmd" IN_LIST _libs)
      target_link_libraries(${_t} PRIVATE eccercmd eccetdat ecceutil)
    endif()
  endforeach()
endif()

# Public CLI names share the launcher's environment without starting services.
# Installed Python tools have already been renamed by install(PROGRAMS).
set(ECCE_COMMAND_WRAPPERS
  ecce-terminate=bin/ecce-terminate
  ecce-annotate=bin/ecce-annotate
  ecce-rerun=bin/ecce-rerun
  ecce-move=bin/ecce-move
  ecce-rename=bin/ecce-rename
  ecce-copy=bin/ecce-copy
  ecce-mkdir=bin/ecce-mkdir
  ecce-workflow=bin/ecce-workflow
  ecce-series=bin/ecce-series
  ecce-batch-smiles=bin/ecce-batch-smiles
  ecce-site-screen=bin/ecce-site-screen
  ecce-reconnect=bin/ecce-reconnect
  ecce-reparse=bin/ecce-reparse
  ecce-fetch=bin/ecce-fetch
  ecce-remote=bin/ecce-remote
  ecce-machine-put=bin/ecce-machine-put
  ecce-machine-run=bin/ecce-machine-run
  ecce-exclude-nodes=bin/ecce-exclude-nodes
  ecce-localdata=bin/ecce-localdata
  ecce-thermo=bin/ecce-thermo
  ecce-pdbqt=bin/ecce-pdbqt
  ecce-docksplit=bin/ecce-docksplit
  ecce-surface=bin/ecce-surface
  ecce-force-compare=bin/ecce-force-compare
  ecce-periodic=bin/ecce-periodic
  ecce-check-props=bin/ecce-check-props
  ecce-contacts=bin/ecce-contacts
  ecce-displacement=bin/ecce-displacement
  ecce-bandshift=bin/ecce-bandshift
  ecce-ensemble=bin/ecce-ensemble
  ecce-rate=bin/ecce-rate
  ecce-morse=bin/ecce-morse
  ecce-qsar=bin/ecce-qsar
  ecce-xrd=bin/ecce-xrd
  ecce-fetch-structure=bin/ecce-fetch-structure
  ecce-gmxanalysis=bin/ecce-gmxanalysis
  ecce-isotopes=bin/ecce-isotopes
  ecce-umbrella=bin/ecce-umbrella
  ecce-spectrum=bin/ecce-spectrum
  ecce-displace=bin/ecce-displace
  ecce-si-export=bin/ecce-si-export
  ecce-density-field=bin/ecce-density-field
  ecce-mlp=scripts/ecce-mlp
  ecce-confsearch=scripts/ecce-confsearch)
if(TARGET ecce-qm)
  list(APPEND ECCE_COMMAND_WRAPPERS ecce-qm=bin/ecce-qm)
endif()
if(TARGET ecce-md)
  list(APPEND ECCE_COMMAND_WRAPPERS ecce-md=bin/ecce-md)
endif()
if(TARGET ecce-ml)
  list(APPEND ECCE_COMMAND_WRAPPERS ecce-ml=bin/ecce-ml)
endif()
if(TARGET ecce-se AND ECCE_OFFER_SE)
  list(APPEND ECCE_COMMAND_WRAPPERS ecce-se=bin/ecce-se)
endif()
if(TARGET ecce-pw AND ECCE_OFFER_PW)  # installed only with that option
  list(APPEND ECCE_COMMAND_WRAPPERS ecce-pw=bin/ecce-pw)
endif()
if(TARGET ecce-results)
  list(APPEND ECCE_COMMAND_WRAPPERS ecce-results=bin/ecce-results)
endif()
if(TARGET ecce-fragorb)
  list(APPEND ECCE_COMMAND_WRAPPERS ecce-fragorb=bin/ecce-fragorb)
endif()
if(TARGET ecce-npa)
  list(APPEND ECCE_COMMAND_WRAPPERS ecce-npa=bin/ecce-npa)
endif()
file(READ ${_launch_wrapper} _command_template)
foreach(_command IN LISTS ECCE_COMMAND_WRAPPERS)
  string(REPLACE "=" ";" _command_parts "${_command}")
  list(GET _command_parts 0 _name)
  list(GET _command_parts 1 _program)
  string(REPLACE "bin/ecce-launch" "${_program}" _command_text "${_command_template}")
  set(_command_wrapper ${CMAKE_BINARY_DIR}/wrappers/${_name})
  file(WRITE ${_command_wrapper} "${_command_text}")
  install(PROGRAMS ${_command_wrapper} DESTINATION ${ECCE_WRAPPER_DESTINATION} COMPONENT client)
endforeach()

add_test(NAME packaging_command_wrappers
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/packaging/command_wrappers_test.py
                 --build ${CMAKE_BINARY_DIR}
                 --home ${CMAKE_INSTALL_PREFIX}
                 --wrappers ${ECCE_WRAPPER_DESTINATION})
set_tests_properties(packaging_command_wrappers PROPERTIES SKIP_RETURN_CODE 77)

add_test(NAME packaging_file_types
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/packaging/file_types_test.py)

add_test(NAME packaging_units_text
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/packaging/units_text_test.py)

# Signature inventory of the release packages (#1170), on fake images.
add_test(NAME sign_inventory
         COMMAND ${PYTHON3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/release/sign_inventory_test.py)

# FragGraft: SMILES building and fragment grafting geometry (#833).
add_executable(fraggraft_test tests/tdat/fraggraft_test.C)
target_link_libraries(fraggraft_test PRIVATE eccetdat ecceutil)
add_test(NAME fraggraft COMMAND fraggraft_test)
set_tests_properties(fraggraft PROPERTIES SKIP_RETURN_CODE 77)
# Own SMILES reader and 3-D builder (#867); Open Babel is only an oracle there.
# PDBQT preparation (#455).  Meeko is a test-only oracle and 1IEP is not in
# the tree, so both tests skip when what they need is absent.
add_test(NAME pdbqt_meeko COMMAND ${PYTHON3_EXECUTABLE}
  ${CMAKE_SOURCE_DIR}/tests/dock/meeko_compare.py $<TARGET_FILE:ecce-pdbqt>
  ${CMAKE_BINARY_DIR}/pdbqt_meeko)
set_tests_properties(pdbqt_meeko PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME pdbqt_redock_1iep COMMAND ${PYTHON3_EXECUTABLE}
  ${CMAKE_SOURCE_DIR}/tests/dock/redock_1iep.py $<TARGET_FILE:ecce-pdbqt>
  ${CMAKE_SOURCE_DIR}/tests/dock/fixtures/1iep.pdb
  ${CMAKE_BINARY_DIR}/pdbqt_redock)
set_tests_properties(pdbqt_redock_1iep PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 1800)
# A ligand with some hydrogens but no polar ones still gets its HD (#1360).
add_test(NAME pdbqt_partial_h COMMAND ${PYTHON3_EXECUTABLE}
  ${CMAKE_SOURCE_DIR}/tests/dock/pdbqt_partial_h_test.py $<TARGET_FILE:ecce-pdbqt>
  ${CMAKE_BINARY_DIR}/pdbqt_partial_h)
# --keep-residue adds to the protein instead of replacing it (#1363).
add_test(NAME pdbqt_keep_residue COMMAND ${PYTHON3_EXECUTABLE}
  ${CMAKE_SOURCE_DIR}/tests/dock/pdbqt_keep_residue_test.py $<TARGET_FILE:ecce-pdbqt>
  ${CMAKE_SOURCE_DIR}/tests/dock/fixtures/1iep.pdb
  ${CMAKE_BINARY_DIR}/pdbqt_keep_residue)
# An SDF and a fragment of the same charged ligand prepare to identical PDBQT (#1313).
add_test(NAME pdbqt_formal_charge COMMAND ${PYTHON3_EXECUTABLE}
  ${CMAKE_SOURCE_DIR}/tests/dock/pdbqt_formal_charge_test.py $<TARGET_FILE:ecce-pdbqt>
  ${CMAKE_SOURCE_DIR}/tests/dock/fixtures/benzoate.sdf
  ${CMAKE_SOURCE_DIR}/tests/dock/fixtures/benzoate.frag
  ${CMAKE_BINARY_DIR}/pdbqt_formal_charge)
set_tests_properties(pdbqt_formal_charge PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=dockcharge;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/pdbqt-charge-home")
# Automatic ligand choice in ai.vina and ecce-docksplit and the atom-list checks of
# verifyinput (#962, #963); Python checker, Perl ai.vina generator.
add_test(NAME dock_vina_boxmark COMMAND ${PYTHON3_EXECUTABLE}
  ${CMAKE_SOURCE_DIR}/tests/dock/vina_boxmark_test.py ${CMAKE_SOURCE_DIR} ${CMAKE_BINARY_DIR})
set_tests_properties(dock_vina_boxmark PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME vina_autoligand COMMAND ${PYTHON3_EXECUTABLE}
  ${CMAKE_SOURCE_DIR}/tests/dock/vina_autoligand_test.py ${CMAKE_SOURCE_DIR}
  $<TARGET_FILE:ecce-docksplit>)

# A repeated ECCE comment in a deck means the same to gensub as to the editor:
# the last line wins (#1446).
add_test(NAME dock_vina_deck_duplicate COMMAND ${PYTHON3_EXECUTABLE}
  ${CMAKE_SOURCE_DIR}/tests/dock/vina_deck_duplicate_test.py)
set_tests_properties(dock_vina_deck_duplicate PROPERTIES SKIP_RETURN_CODE 77)

# The shipped Docking examples keep the residues of their PDB complex (#1414):
# without them the Poses panel can name no contacting residue at all.
add_test(NAME dock_examples_residues COMMAND ${PYTHON3_EXECUTABLE}
  ${CMAKE_SOURCE_DIR}/tests/dock/examples_residues_test.py)

add_executable(smiles_test tests/tdat/smiles_test.C)
target_link_libraries(smiles_test PRIVATE eccetdat ecceutil)
add_test(NAME smiles COMMAND smiles_test ${CMAKE_SOURCE_DIR}/tests/tdat/smiles_corpus.txt)
# #1498: Clean keeps, and restores, the plane of a ring double bond.
add_executable(clean_double_bond_test tests/tdat/clean_double_bond_test.C)
target_link_libraries(clean_double_bond_test PRIVATE eccetdat ecceutil)
add_test(NAME clean_double_bond COMMAND clean_double_bond_test)
set_tests_properties(clean_double_bond PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")
# H2, Li2 and LiH get a bond; contacts, ions and crystals do not.
add_executable(covalent_bonds_test tests/tdat/covalent_bonds_test.C)
target_link_libraries(covalent_bonds_test PRIVATE eccetdat ecceutil)
add_test(NAME covalent_bonds
  COMMAND covalent_bonds_test ${CMAKE_SOURCE_DIR}/data/client/examples)
set_tests_properties(covalent_bonds PROPERTIES
  ENVIRONMENT "ECCE_HOME=${CMAKE_SOURCE_DIR};ECCE_REALUSER=fragreaders;ECCE_REALUSERHOME=${CMAKE_BINARY_DIR}/fragreaders-home")

# ------------------------------------------------------------------------
# Windows: every program (GUI apps via ecce.rc) gets the UTF-8 ANSI-code-page
# manifest, so getenv/fopen/CreateProcessA agree with the UTF-8 paths bash,
# Python and DirectTransportWin write (#922). Last, so all targets exist.
# ------------------------------------------------------------------------
if(WIN32)
  function(ecce_utf8_manifest_dir dir)
    get_property(_targets DIRECTORY ${dir} PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_t ${_targets})
      get_target_property(_type ${_t} TYPE)
      if(_type STREQUAL "EXECUTABLE")
        get_target_property(_srcs ${_t} SOURCES)
        string(FIND "${_srcs}" "ecce.rc" _has)
        if(_has EQUAL -1)
          target_sources(${_t} PRIVATE ${CMAKE_SOURCE_DIR}/packaging/windows/ecce-utf8.rc)
        endif()
      endif()
    endforeach()
    get_property(_subs DIRECTORY ${dir} PROPERTY SUBDIRECTORIES)
    foreach(_s ${_subs})
      ecce_utf8_manifest_dir(${_s})
    endforeach()
  endfunction()
  set_property(SOURCE ${CMAKE_SOURCE_DIR}/packaging/windows/ecce-utf8.rc APPEND
               PROPERTY COMPILE_OPTIONS "-I${CMAKE_SOURCE_DIR}/packaging/windows")
  ecce_utf8_manifest_dir(${CMAKE_SOURCE_DIR})
endif()

# #455: AutoDock Vina docking of ethanol in 18-crown-6 through Launch; the deck
# checks always run, the run is skipped (77) without vina and ecce-pdbqt.
if(PYTHON3_EXECUTABLE)
  add_test(NAME launch_vina
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/vina_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_vina PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # #455 stage 2: the same code through the Calculation Editor, then the
  # search box and the Poses panel in the Builder.  Needs the 1IEP entry
  # (not shipped), vina and Xvfb; skips (77) without them.
  add_test(NAME apps_vina_viewer
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/vina_viewer_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_vina_viewer PROPERTIES TIMEOUT 3600 SKIP_RETURN_CODE 77)
  # #1294: the same flow with the ligand moved out of a hand-set box: no reference.
  add_test(NAME apps_vina_viewer_displaced
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/vina_viewer_test.py
                   --build ${CMAKE_BINARY_DIR} --case displaced
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_vina_viewer_displaced PROPERTIES TIMEOUT 3600 SKIP_RETURN_CODE 77)

  # #1147: several IRC steps joined to one path in the panel
  add_test(NAME apps_irc_join
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/irc_join_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_irc_join PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77)

  # #1295: salt bridges from a ligand with hydrogens and bond orders (an SDF
  # added in the Builder), docked and read back through `poses contacts 1`.
  add_test(NAME apps_vina_saltbridge
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/vina_saltbridge_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_vina_saltbridge PROPERTIES TIMEOUT 3600 SKIP_RETURN_CODE 77)

  # #1297: a structure added to a Vina calculation is placed clear of the
  # receptor and becomes the ligand; another code's Add Structure is unchanged.
  add_test(NAME apps_vina_add_ligand
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/vina_add_ligand_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_vina_add_ligand PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
  # #1423: a search box placed around the parked ligand holds no receptor --
  # the Builder's warning and the editor's Verify finding.  Same prerequisites.
  add_test(NAME apps_vina_emptybox
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/vina_emptybox_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_vina_emptybox PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # #1421: the editor's Chemical System thumbnail for a docking calculation,
  # with a gateway in the session to start the renderer.  Same prerequisites.
  add_test(NAME apps_calced_thumbnail
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/calced_thumbnail_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_calced_thumbnail PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # #1320: binding pockets to the Vina search box (script hook); needs Xvfb
  # and the 1IEP fixture, skips (77) otherwise.
  add_test(NAME apps_pocket_box
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/pocket_box_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_pocket_box PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)

  # #1320: the pocket picker's hooks (list, select, use); same prerequisites.
  add_test(NAME apps_pocket_picker
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/pocket_picker_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_pocket_picker PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)

  # #1357: residue labels must be dark on the white background.
  add_test(NAME apps_residue_label_colour
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/residue_label_colour_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_residue_label_colour PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)

  # #1351: the receptor surface, compared as rendered pixels.
  add_test(NAME apps_receptor_surface
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/receptor_surface_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_receptor_surface PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)

  # #969: molecular and solvent-accessible surface: area, volume, controls, picture.
  add_test(NAME apps_mol_surface
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/mol_surface_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_mol_surface PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # #1555: the surface of part of the structure: the protein, the selected atoms, all but them.
  add_test(NAME apps_mol_surface_part
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/part_surface_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_mol_surface_part PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # Scene commands after `context`; `mo spin` without occupations.
  add_test(NAME apps_scene_context
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/scene_context_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_scene_context PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)

  # #1244: the Runtype Details list of ligand candidates.
  add_test(NAME apps_vina_molecules
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/vina_molecules_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_vina_molecules PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)

  # #964: a Save of the 4710-atom 1IEP structure, timed per step.
  add_test(NAME apps_vina_save_timing
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/vina_save_timing_test.py
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_vina_save_timing PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # #1083: a remote job's run folder is a marked copy of the calculation (test
  # sshd in podman); skips (77) without podman, Xvfb or the organizer.
  add_test(NAME launch_run_folder_copy
           COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch/run_folder_copy_test.sh
                   --build ${CMAKE_BINARY_DIR}
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/launch)
  set_tests_properties(launch_run_folder_copy PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
endif()

# Tests that no earlier block registered (#1217).  Each takes ~3x its usual
# run time as TIMEOUT; the GUI ones start their own Xvfb and SKIP (77) without
# an install or Xvfb.  tests/tools/tests_registered_test.py keeps this complete.
if(UNIX AND PYTHON3_EXECUTABLE)
  foreach(_t
    apps/atom_numbers
    apps/atom_opacity
    apps/mo_by_atom
    apps/nmode_edit
    apps/bond_cylinders
    apps/bond_dipoles
    apps/bond_order_numbers
    apps/bond_order_table
    apps/builder_click_camera
    apps/builder_edit
    apps/builder_hbonds
    apps/builder_turn_large
    apps/builder_import_formats
    apps/builder_log_fold
    apps/builder_log_home
    apps/builder_metal
    apps/builder_mode
    apps/builder_nub_ball
    apps/builder_nub_shape
    apps/builder_o2
    apps/builder_panes
    apps/builder_save_flash
    apps/builder_scan_script
    apps/builder_select_style
    apps/calced_basis_box
    apps/calced_constraints_line
    apps/calced_neb
    apps/calced_no_basis
    apps/calced_qst
    apps/calced_raman_carry
    apps/calced_theory_layout
    apps/calced_ts_reopen
    apps/calced_ts_warnings
    apps/clipplane
    apps/densityprofile_panel
    apps/densityprofile_pick
    apps/dipole_poles
    apps/display_panel
    apps/display_style
    apps/docked_panels
    apps/ecceqm_density
    apps/ecceqm_mo_large
    apps/ecceqm_motable
    apps/examples_topup
    apps/help
    apps/layout2
    apps/local_file
    apps/fetch_dialog
    apps/modiagram_aufbau
    apps/modiagram_core_pref
    apps/modiagram_degenerate_click
    apps/modiagram_fits_screen
    apps/modiagram_frontier
    apps/modiagram_ligand_field
    apps/modiagram_merged_label
    apps/modiagram_mopac
    apps/modiagram_one_match
    apps/modiagram_one_orbital_label
    apps/modiagram_panel
    apps/modiagram_sketch_zoom
    apps/modiagram_unrestricted
    apps/organizer_context_import
    apps/organizer_duplicate
    apps/organizer_hook_space
    apps/organizer_local_tree
    apps/organizer_thumbnail
    apps/organizer_tree_icons
    apps/pbc_edit
    apps/pbc_layers
    apps/pbc_sites
    apps/quiet_terminal
    apps/saveas
    apps/saveimage
    apps/spin_ao
    apps/spin_panel_walk
    apps/surface_bonds
    apps/surface_closed
    apps/surface_faces
    apps/surface_nuclei
    apps/surface_smooth
    apps/symmetry_find
    apps/vib_frame_builder
    apps/viewer_cell
    apps/viewer_first_open
    apps/viewer_md_rerun
    apps/workflow_gromacs
    apps/workflow_paste
    apps/xdisplay)

    string(REPLACE "/" "_" _name ${_t})
    if(TEST ${_name})
      set(_name ${_name}_file)
    endif()
    add_test(NAME ${_name}
             COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/${_t}_test.py
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
    set_tests_properties(${_name} PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  endforeach()
  foreach(_t
    apps/atom_table_cell
    apps/builder_coord_noise
    apps/builder_measure_label
    apps/builder_undo_labels
    apps/primitive_cell
    apps/diffraction_modes
    apps/ecceqm_point_orbitals
    apps/irc_panel
    apps/md_plots
    apps/md_summary
    apps/md_trace_click
    apps/md_trace_wrapped
    apps/nwchem_md_plots
    apps/orca_epr
    apps/orca_irc_orbitals
    apps/orca_scan_orbitals
    apps/polymer_panel
    apps/pull_panel
    apps/scan_panel_live
    apps/traj_playback_timing
    apps/vib_arrows_builder
    apps/vib_autoplay_builder
    apps/viewer_lab
    apps/vina_poses_large
    vibanalysis/mode_view)
    string(REPLACE "/" "_" _name ${_t})
    if(TEST ${_name})
      set(_name ${_name}_file)
    endif()
    add_test(NAME ${_name}
             COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/${_t}_test.py
                     --build ${CMAKE_BINARY_DIR}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
    set_tests_properties(${_name} PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
  endforeach()
  # These four take their own arguments, not --build.
  add_test(NAME apps_g16_esp
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/g16_esp_test.py
                   --builder ${CMAKE_BINARY_DIR}/builder
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  add_test(NAME apps_first_start_window
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/first_start_window_test.py
                   ${CMAKE_BINARY_DIR}/ecce-localdata ${CMAKE_BINARY_DIR}/first-start-window-scratch
                   $<TARGET_FILE:ecce-first-start>
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  add_test(NAME apps_sphere_quality
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/sphere_quality_test.py
                   --out ${CMAKE_BINARY_DIR}/sphere-quality
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  add_test(NAME apps_aufbau_layout
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/aufbau_layout_test.py
                   ${CMAKE_BINARY_DIR}/aufbau-layout
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_g16_esp apps_first_start_window apps_sphere_quality apps_aufbau_layout
                       PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # Every round imports the examples (2.5 to 4 min): one of each kind here; run
  # the test by hand for its 11 rounds.
  set_tests_properties(apps_viewer_first_open PROPERTIES TIMEOUT 2700 ENVIRONMENT
    "ECCE_FIRST_OPEN_ROUNDS=1;ECCE_FIRST_OPEN_PARSE_ROUNDS=1;ECCE_FIRST_OPEN_UPGRADE_ROUNDS=1;ECCE_FIRST_OPEN_UPGRADE_PARSE_ROUNDS=1")
  # A whole session: build CH3, run ECCE-QM UKS, open the Viewer (#1598).
  set_tests_properties(apps_spin_panel_walk PROPERTIES TIMEOUT 3600)
  add_test(NAME apps_monolith_campaign
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/monolith_campaign_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_monolith_campaign PROPERTIES TIMEOUT 3600 SKIP_RETURN_CODE 77)
  # An MD study's task panels shown and destroyed: no handlers left behind.
  add_test(NAME apps_mdtask_handlers
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/mdtask_handlers_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(apps_mdtask_handlers PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
  foreach(_t
    parsers/ecceqm_point_orbitals
    parsers/excited_oracle
    parsers/rotatory
    parsers/optrot
    parsers/optrot_codes
    parsers/g16_trace_frames
    parsers/g16_trace_port
    parsers/import_sibling
    parsers/orca_c_bytes
    parsers/orca_irc_orbitals
    parsers/orca_irc_run
    parsers/orca_mo_split
    parsers/orca_neb_run
    parsers/orca_scan_orbitals
    parsers/orca_tddft_te
    parsers/xtb_trace_ps
    parsers/mlp_md_results
    basis/gaussian_python_port dialogs/probe
    parsers/propinterp parsers/propsize
    gromacs_md/pull gromacs_md/umbrella)
    string(REPLACE "/" "_" _name ${_t})
    if(TEST ${_name})
      set(_name ${_name}_file)
    endif()
    add_test(NAME ${_name}
             COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/${_t}_test.py)
    set_tests_properties(${_name} PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  endforeach()
  # 25 windows of 100 ps, each mdrun on 4 threads: 43-53 min on an idle
  # machine. Beside other tests its mdrun threads lose their cores and it never
  # finishes inside the stretched limit, so the full run goes alone and with
  # the long tests; the suite runs the same pipeline with short windows.
  set_tests_properties(gromacs_md_umbrella PROPERTIES TIMEOUT 1800 PROCESSORS 4
                       RUN_SERIAL TRUE LABELS long)
  add_test(NAME gromacs_md_umbrella_quick
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/gromacs_md/umbrella_test.py --quick)
  set_tests_properties(gromacs_md_umbrella_quick PROPERTIES TIMEOUT 2400 PROCESSORS 4
                       SKIP_RETURN_CODE 77)
  add_test(NAME filedsi_localdata
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/filedsi/localdata_test.py ${CMAKE_BINARY_DIR})
  set_tests_properties(filedsi_localdata PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
  # Which test script of the Builder knows which command (#1304).
  add_test(NAME tools_script_commands
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/script_commands_test.py)
  set_tests_properties(tools_script_commands PROPERTIES TIMEOUT 60)
  add_test(NAME tools_tests_registered
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/tests_registered_test.py)
  set_tests_properties(tools_tests_registered PROPERTIES TIMEOUT 60)
  # A panel must not ask for the scene in its constructor; the text of src/ only.
  add_test(NAME tools_getfw_in_constructor
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/getfw_in_constructor_test.py)
  add_test(NAME tools_std_filesystem
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/tools/std_filesystem_test.py)
  # Every program and tool opens its window. The highest cost makes a parallel
  # ctest start it before all others: hours later its fault looks like many.
  # Not a fixture: the other GUI tests must still run when it fails.
  add_test(NAME smoke_windows
           COMMAND ${PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps/smoke_windows_test.py
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/apps)
  set_tests_properties(tools_getfw_in_constructor PROPERTIES TIMEOUT 300 COST 99999)
  set_tests_properties(smoke_windows PROPERTIES TIMEOUT 700 SKIP_RETURN_CODE 77 COST 100000)
endif()

# Tests that repeat what shorter ones cover, at a cost of 15-50 min each: run
# before a release, left out of the pre-merge run with `ctest -LE long`.
foreach(_t apps_clip_1920x1080 apps_clip_1366x768 apps_clip_1024x600
           apps_workflow dialogs_native_ged16runtype)
  if(TEST ${_t})
    set_property(TEST ${_t} APPEND PROPERTY LABELS long)
  endif()
endforeach()

# Pass alone, fail beside other tests in a parallel run (NerdEgg -j3, 11-16):
# run them on their own until the clash is found.
foreach(_t transport_openssh)
  if(TEST ${_t})
    set_property(TEST ${_t} PROPERTY RUN_SERIAL TRUE)
  endif()
endforeach()

# The helpers every suite uses for its limits and its skips.
add_test(NAME tests_patience COMMAND ${PYTHON3_EXECUTABLE}
         ${CMAKE_CURRENT_SOURCE_DIR}/tests/patience_test.py)
set_tests_properties(tests_patience PROPERTIES TIMEOUT 120)

# These measure how long the program takes: a neighbour would be measured too.
foreach(_t apps_traj_playback_timing apps_refresh_timing apps_builder_hbonds
           apps_organizer_stalls apps_large_result_stalls
           apps_import_cancel_organizer apps_import_cancel_builder apps_remote_stalls_slow apps_remote_stalls_silent
           apps_vina_save_timing apps_builder_large_open_stalls)
  if(TEST ${_t})
    set_property(TEST ${_t} PROPERTY RUN_SERIAL TRUE)
  endif()
endforeach()

# These give jobs to this machine's own Slurm; the job of one test would wait
# in the queue behind the job of another.
foreach(_t queues queues_slurm)
  if(TEST ${_t})
    set_property(TEST ${_t} APPEND PROPERTY RESOURCE_LOCK slurm)
  endif()
endforeach()

# A time limit is there to end a test that hangs. On a machine with a slow disk
# or other work a test took up to eleven times as long as usual and was called
# failed. Tests whose own limits stretch (tests/patience.py) must come first.
set(ECCE_TEST_TIMEOUT_FACTOR 4 CACHE STRING
    "The tests' time limits are multiplied by this whole number")
function(ecce_stretch_limits _dir)
  set(_in)
  if(NOT _dir STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    if(CMAKE_VERSION VERSION_LESS 3.28)   # no properties of tests elsewhere
      return()
    endif()
    set(_in DIRECTORY ${_dir})
  endif()
  get_property(_tests DIRECTORY ${_dir} PROPERTY TESTS)
  foreach(_t IN LISTS _tests)
    get_property(_limit TEST ${_t} ${_in} PROPERTY TIMEOUT)
    if(NOT _limit)
      set(_limit 1500)      # what ctest takes when a test names none
    endif()
    math(EXPR _long "${_limit} * ${ECCE_TEST_TIMEOUT_FACTOR}")
    if(_long GREATER 7200)
      set(_long 7200)
    endif()
    if(_long GREATER _limit)
      set_property(TEST ${_t} ${_in} PROPERTY TIMEOUT ${_long})
    endif()
  endforeach()
endfunction()
foreach(_d ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/src/qm
           ${CMAKE_CURRENT_SOURCE_DIR}/src/md ${CMAKE_CURRENT_SOURCE_DIR}/src/pw ${CMAKE_CURRENT_SOURCE_DIR}/src/xtb)
  get_property(_known DIRECTORY PROPERTY SUBDIRECTORIES)
  if(_d STREQUAL CMAKE_CURRENT_SOURCE_DIR OR _d IN_LIST _known)
    ecce_stretch_limits(${_d})
  endif()
endforeach()

# A test script that ran none of its checks must not pass (#1309): Python loads
# tests/guard before every test. It ends with 77 when a script says that it
# skips, so 77 means "skipped" for every test.
function(ecce_guard_checks _dir)
  set(_in)
  if(NOT _dir STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    if(CMAKE_VERSION VERSION_LESS 3.28)
      return()
    endif()
    set(_in DIRECTORY ${_dir})
  endif()
  get_property(_tests DIRECTORY ${_dir} PROPERTY TESTS)
  foreach(_t IN LISTS _tests)
    set_property(TEST ${_t} ${_in} APPEND PROPERTY ENVIRONMENT_MODIFICATION
                 "PYTHONPATH=path_list_prepend:${CMAKE_SOURCE_DIR}/tests/guard")
    get_property(_skip TEST ${_t} ${_in} PROPERTY SKIP_RETURN_CODE)
    if(NOT _skip)
      set_property(TEST ${_t} ${_in} PROPERTY SKIP_RETURN_CODE 77)
    endif()
  endforeach()
endfunction()
foreach(_d ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/src/qm
           ${CMAKE_CURRENT_SOURCE_DIR}/src/md ${CMAKE_CURRENT_SOURCE_DIR}/src/pw ${CMAKE_CURRENT_SOURCE_DIR}/src/xtb)
  get_property(_known DIRECTORY PROPERTY SUBDIRECTORIES)
  if(_d STREQUAL CMAKE_CURRENT_SOURCE_DIR OR _d IN_LIST _known)
    ecce_guard_checks(${_d})
  endif()
endforeach()

# ctest runs this after the last test: failed, skipped with the reason, slow.
file(WRITE ${CMAKE_BINARY_DIR}/CTestCustom.cmake
"set(CTEST_CUSTOM_POST_TEST \"\\\"${PYTHON3_EXECUTABLE}\\\" \\\"${CMAKE_SOURCE_DIR}/tests/summary.py\\\" \\\"${CMAKE_BINARY_DIR}\\\"\")\n")

# Code packs (#475): the source tree and the flag-ON install's built-in folders
# lack every packaged code, and many
# tests use one (MOPAC is the launch tests' fast code). A fixture installs
# every pack the build made into a folder of the build tree, and every test
# runs with that folder as its pack search path; a test of its own packs
# sets ECCE_PACK_DIRS itself.
if(ECCE_CODE_PACKS AND PYTHON3_EXECUTABLE)
  set(_testpacks ${CMAKE_BINARY_DIR}/test-packs)
  add_test(NAME packs_install_built
           COMMAND ${PYTHON3_EXECUTABLE}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/packs/install_built_packs.py
                   ${_testpacks} ${CMAKE_BINARY_DIR}/packs $<TARGET_FILE:ecce-dialog>)
  set_tests_properties(packs_install_built PROPERTIES TIMEOUT 300 LABELS packs
                       FIXTURES_SETUP built_packs)
  get_property(_alltests DIRECTORY PROPERTY TESTS)
  list(REMOVE_ITEM _alltests packs_install_built)
  set_property(TEST ${_alltests} APPEND PROPERTY ENVIRONMENT_MODIFICATION
               "ECCE_PACK_DIRS=set:${_testpacks}")
  set_property(TEST ${_alltests} APPEND PROPERTY FIXTURES_REQUIRED built_packs)
endif()

# The scripts under test run from the source tree, where ecce-numerics is not
# beside them.
if(TEST gromacs_own_wham)
  get_property(_alltests DIRECTORY PROPERTY TESTS)
  set_property(TEST ${_alltests} APPEND PROPERTY ENVIRONMENT_MODIFICATION
               "ECCE_NUMERICS=set:$<TARGET_FILE:ecce-numerics>")
endif()
# Nor is mdanalysis: these would take that of an ECCE installed on the computer.
foreach(_t gromacs_umbrella_cut gromacs_umbrella_windows_job gromacs_md_umbrella
           gromacs_md_umbrella_quick)
  if(TEST ${_t})
    set_property(TEST ${_t} APPEND PROPERTY ENVIRONMENT_MODIFICATION
                 "ECCE_MDANALYSIS=set:$<TARGET_FILE:mdanalysis>")
  endif()
endforeach()

# No input method in any test: without GTK_IM_MODULE, GTK3 picks uim for every
# locale ("*" in its module cache), and each GTK program a test starts leaves a
# uim-helper-server behind, outliving the test.  Many tests build their
# environment from os.environ rather than xdisplay.env(), so it is set here.
get_property(_alltests DIRECTORY PROPERTY TESTS)
if(_alltests)
  set_property(TEST ${_alltests} APPEND PROPERTY ENVIRONMENT_MODIFICATION
               "GTK_IM_MODULE=set:gtk-im-context-simple" "XMODIFIERS=unset:")
endif()
