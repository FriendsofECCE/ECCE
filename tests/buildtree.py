"""The build tree a test runs against, and what a missing build product means.

ctest hands each test its build directory: `--build DIR`, an argument, or
ECCE_TEST_BUILD.  Once one is given, a missing product is a FAILURE, because a
test that skips on a build host never runs, and ctest counts the skip as not
failed.  Only a run by hand on an unbuilt tree, which falls back to
<repo>/build-cmake, may skip.

    import buildtree
    buildtree.add_argument(ap)          # --build, default None
    build = buildtree.find(args.build)  # --build, else $ECCE_TEST_BUILD, else build-cmake
    if not os.path.exists(buildtree.exe(os.path.join(build, "mocomp"))):
        buildtree.missing("mocomp is not built in %s" % build)
"""

import os
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FALLBACK = os.path.join(REPO, "build-cmake")
SKIP = 77

_given = False
#  CMake's WIN32, as seen from native or MSYS2 Python: executables are
#  <target>.exe, and some targets are not built (if(NOT WIN32)).
WINDOWS = sys.platform in ("win32", "cygwin", "msys")
EXE = ".exe" if WINDOWS else ""


def add_argument(parser):
    parser.add_argument("--build", default=None,
                        help="the build tree (default: $ECCE_TEST_BUILD, "
                             "else <repo>/build-cmake)")


def find(arg=None):
    """The build tree: `arg`, else $ECCE_TEST_BUILD, else build-cmake."""
    global _given
    path = arg or os.environ.get("ECCE_TEST_BUILD")
    _given = bool(path)
    return os.path.abspath(path or FALLBACK)


def exe(path):
    """`path` with the platform's executable suffix."""
    return path if not EXE or path.endswith(EXE) else path + EXE


def given():
    """True when the tree came from the caller, not the build-cmake fallback."""
    return _given


def missing(what, given=None, status=SKIP):
    """Exit for a missing build product: 1 if the tree was given, else `status`."""
    if _given if given is None else given:
        print("FAIL: %s (a build tree was given, so this is not a skip)"
              % what, flush=True)
        sys.exit(1)
    print("SKIP: %s" % what, flush=True)
    sys.exit(status)
