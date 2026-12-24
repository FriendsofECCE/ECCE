#!/bin/bash
# bundle-python.sh <dest>: a relocatable CPython in <dest>
# (ECCE.app/Contents/Resources/python), for the machine's own architecture.
# The parsers, input generators and other Python helpers run on it, so a Mac
# needs no Python of its own (#133).  No wxPython: no window needs it (#1157).
# python-build-standalone x86_64 builds target macOS 10.9 only up to release
# 20241206; later ones need 10.15, so a deployment target below 10.15 pins
# that release. Apple silicon is 11.0 (minos.py checks
# the result).
set -euo pipefail
DEST=$1
PBS_TAG=20261003
PY_VERSION=3.13.16
case "$(uname -m):${MACOSX_DEPLOYMENT_TARGET:-}" in
  x86_64:10.[0-9]|x86_64:10.1[0-4]|x86_64:10.[0-9].*|x86_64:10.1[0-4].*)
    PBS_TAG=20241206; PY_VERSION=3.13.1 ;;
esac
case "$(uname -m)" in
  arm64) triple=aarch64-apple-darwin ;;
  x86_64) triple=x86_64-apple-darwin ;;
  *) echo "bundle-python: unknown architecture $(uname -m)" >&2; exit 1 ;;
esac
name="cpython-$PY_VERSION+$PBS_TAG-$triple-install_only_stripped.tar.gz"
url=https://github.com/astral-sh/python-build-standalone/releases/download/$PBS_TAG

W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
curl -fsSL --retry 3 "$url/${name//+/%2B}" -o "$W/py.tgz"
curl -fsSL --retry 3 "$url/SHA256SUMS" -o "$W/sums"
want=$(grep -F " $name" "$W/sums" | awk '{print $1}')
got=$(shasum -a 256 "$W/py.tgz" | awk '{print $1}')
[ -n "$want" ] && [ "$want" = "$got" ] || { echo "bundle-python: checksum mismatch for $name" >&2; exit 1; }
tar -xzf "$W/py.tgz" -C "$W"
rm -rf "$DEST"
mkdir -p "$(dirname "$DEST")"
mv "$W/python" "$DEST"

# numpy for the mineral topologies (minff_topology.py). The platform is pinned because pip
# would otherwise take the runner's newest wheel (arm64: macOS 14 only).
case "$(uname -m)" in
  arm64) np_plat=macosx_11_0_arm64 ;;
  x86_64) np_plat=macosx_10_13_x86_64 ;;
esac
"$DEST/bin/python3" -m pip install \
  --disable-pip-version-check --no-deps --no-compile --only-binary=:all: \
  --platform "$np_plat" --target "$DEST/lib/python3.13/site-packages" --upgrade \
  "numpy==2.2.6"
# numpy's command-line tools are not used, and its build record names the
# machine numpy was built on; the release check rejects build paths.
rm -rf "$DEST/lib/python3.13/site-packages/bin"
sed -i '' 's|/Users/runner/work/numpy/numpy|numpy-build|g' \
  "$DEST/lib/python3.13/site-packages/numpy/__config__.py"

# Not needed to run the scripts: the package tools, Tk, docs, tests, headers.
P=$DEST/lib/python3.13
rm -rf "$DEST/include" "$DEST/share" "$DEST/lib/pkgconfig" \
  "$DEST"/lib/tcl* "$DEST"/lib/tk* "$DEST"/lib/itcl* "$DEST"/lib/thread* "$DEST"/lib/libtcl* \
  "$DEST"/bin/pip* "$DEST"/bin/idle* "$DEST"/bin/pydoc* "$DEST"/bin/*-config \
  "$P/ensurepip" "$P/idlelib" "$P/tkinter" "$P/turtledemo" "$P/pydoc_data" "$P/test" \
  "$P"/lib-dynload/_tkinter* \
  "$P"/site-packages/pip "$P"/site-packages/pip-* "$P"/site-packages/setuptools*
# Console scripts carry the build machine's path in their #! line.
find "$DEST/bin" -type f ! -name 'python*' -delete
find "$DEST" -name __pycache__ -type d -prune -exec rm -rf {} +

# What the scripts need, in the state they will run in.
env -i PATH=/usr/bin:/bin "$DEST/bin/python3" -c 'import numpy, sys; print("bundled", sys.version.split()[0], "numpy", numpy.__version__)'
du -sh "$DEST"
