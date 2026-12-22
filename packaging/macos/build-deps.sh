#!/bin/bash
# build-deps.sh <prefix>: the libraries ECCE.app bundles, built from source
# for MACOSX_DEPLOYMENT_TARGET (default 11.0; CI uses 10.15 on Intel) and the machine's own
# architecture.  Homebrew bottles carry the runner's macOS version as their
# minimum, so they cannot give an app that runs on older systems (#133).
# All libraries are shared and install with absolute install names, which
# bundle_libs.py then rewrites.  CI caches <prefix> keyed on this file.
set -euo pipefail
P=$1
mkdir -p "$P"
P=$(cd "$P" && pwd)
export MACOSX_DEPLOYMENT_TARGET=${MACOSX_DEPLOYMENT_TARGET:-11.0}
JOBS=$(sysctl -n hw.ncpu)
ARCH=$(uname -m)
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
cd "$W"

fetch() { # url dir [strip-components]
  echo "== fetch $1"
  curl -fsSL --retry 3 "$1" -o src.tar
  mkdir -p "$2"
  tar -xf src.tar -C "$2" --strip-components="${3:-1}"
  rm -f src.tar
}
cm() { # srcdir extra cmake args...
  local s=$1; shift
  cmake -G Ninja -S "$s" -B "$s/build" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$P" -DCMAKE_PREFIX_PATH="$P" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET="$MACOSX_DEPLOYMENT_TARGET" \
    -DCMAKE_INSTALL_NAME_DIR="$P/lib" -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
    -DBUILD_SHARED_LIBS=ON "$@"
  cmake --build "$s/build" -j "$JOBS"
  cmake --install "$s/build"
}

# openssl: libssh and the broker
fetch https://github.com/openssl/openssl/releases/download/openssl-3.5.4/openssl-3.5.4.tar.gz openssl
( cd openssl
  ./Configure "darwin64-$( [ "$ARCH" = arm64 ] && echo arm64 || echo x86_64 )-cc" shared \
    --prefix="$P" --openssldir="$P/ssl" --libdir=lib no-tests no-docs \
    "-mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET"
  make -j "$JOBS" build_libs && make install_dev install_runtime_libs ) > openssl.log 2>&1 \
  || { tail -50 openssl.log; exit 1; }

fetch https://github.com/DaveGamble/cJSON/archive/refs/tags/v1.7.19.tar.gz cjson
cm cjson -DENABLE_CJSON_TEST=OFF -DENABLE_CJSON_UNINSTALL=OFF

fetch https://mosquitto.org/files/source/mosquitto-2.1.2.tar.gz mosquitto
cm mosquitto -DOPENSSL_ROOT_DIR="$P" -DWITH_TESTS=OFF -DWITH_WEBSOCKETS=OFF \
  -DWITH_CLIENTS=OFF -DWITH_PLUGINS=OFF -DWITH_DOCS=OFF -DWITH_LTO=OFF \
  -DWITH_CTRL_SHELL=OFF -DWITH_SRV=OFF \
  -DCMAKE_DISABLE_FIND_PACKAGE_argon2=ON

fetch https://www.libssh.org/files/0.11/libssh-0.11.3.tar.xz libssh
cm libssh -DOPENSSL_ROOT_DIR="$P" -DWITH_EXAMPLES=OFF \
  -DUNIT_TESTING=OFF -DCLIENT_TESTING=OFF -DWITH_GSSAPI=OFF

fetch https://archive.apache.org/dist/xerces/c/3/sources/xerces-c-3.3.0.tar.xz xerces
cm xerces -Dnetwork=OFF

# Built here, not from Homebrew, so the dylib honours the deployment target.
fetch https://github.com/HDFGroup/hdf5/releases/download/hdf5_1.14.6/hdf5-1.14.6.tar.gz hdf5 2  # tarball members start with ./
cm hdf5 -DBUILD_TESTING=OFF -DHDF5_BUILD_EXAMPLES=OFF -DHDF5_BUILD_TOOLS=OFF \
  -DHDF5_BUILD_CPP_LIB=OFF -DHDF5_ENABLE_SZIP_SUPPORT=OFF

fetch https://github.com/freetype/freetype/archive/refs/tags/VER-2-13-3.tar.gz freetype
cm freetype -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_PNG=ON -DFT_DISABLE_HARFBUZZ=ON \
  -DFT_DISABLE_BROTLI=ON

# OpenMP runtime for ecce-qm (#1200): Apple's compiler has none.  Static, so
# it ends up inside ecce-qm and not as one more library in the app.  Not older
# than the LLVM in the runners' Xcode: newer compilers call newer entry points.
omp=https://github.com/llvm/llvm-project/releases/download/llvmorg-21.1.8
fetch $omp/openmp-21.1.8.src.tar.xz openmp
fetch $omp/cmake-21.1.8.src.tar.xz cmake   # its build looks for ../cmake
cm openmp -DOPENMP_STANDALONE_BUILD=ON -DLIBOMP_ENABLE_SHARED=OFF \
  -DLIBOMP_INSTALL_ALIASES=OFF -DLIBOMP_OMPD_SUPPORT=OFF \
  -DLIBOMP_USE_HWLOC=OFF -DOPENMP_ENABLE_LIBOMPTARGET=OFF
# minos.py sees only the linked ecce-qm, not what an archive was built for.
otool -l "$P/lib/libomp.a" | awk -v t="$MACOSX_DEPLOYMENT_TARGET" '
  function n(v, a) { split(v, a, "."); return a[1] * 100 + a[2] }
  /LC_VERSION_MIN_MACOSX|LC_BUILD_VERSION/ { want = 1 }
  want && ($1 == "version" || $1 == "minos") { want = 0; seen = 1; if (n($2) > n(t)) bad = $2 }
  END { if (bad || !seen) { print "libomp.a: minimum macOS " bad ", wanted " t; exit 1 } }'

# ECCE links -ljpeg itself (texture images in the viewer)
fetch https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/3.1.2/libjpeg-turbo-3.1.2.tar.gz jpeg
cm jpeg -DENABLE_STATIC=OFF -DWITH_TURBOJPEG=OFF -DWITH_SIMD=OFF

fetch https://github.com/coin3d/coin/releases/download/v4.0.10/coin-4.0.10-src.tar.gz coin
cm coin -DCOIN_BUILD_SHARED_LIBS=ON -DCOIN_BUILD_TESTS=OFF -DHAVE_SOUND=OFF \
  -DCOIN_HAVE_JAVASCRIPT=OFF

# wxWidgets 3.3: 3.2 still links the AGL framework, gone from the macOS 26
# SDK.  The image libraries are wx's own copies.
fetch https://github.com/wxWidgets/wxWidgets/releases/download/v3.3.3/wxWidgets-3.3.3.tar.bz2 wx
( cd wx
  ./configure --prefix="$P" --enable-shared --with-cocoa \
    --with-opengl --with-macosx-version-min="$MACOSX_DEPLOYMENT_TARGET" \
    --with-libpng=builtin --with-libjpeg=builtin --with-libtiff=builtin \
    --with-zlib=builtin --with-expat=builtin --with-regex=builtin \
    --disable-webview --disable-mediactrl --without-libcurl --without-libwebp
  make -j "$JOBS" && make install ) > wx.log 2>&1 \
  || { tail -60 wx.log; exit 1; }
echo "deps installed in $P"
