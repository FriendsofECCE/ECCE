"""Which build tree a test runs against, and what a missing artefact means.

Order: an explicit argument (ctest passes ${CMAKE_BINARY_DIR}), then
ECCE_TEST_BUILD, then build-cmake in the source tree.  Only the last is a
guess, so only there may a missing artefact skip.  When ctest named the
build, a missing artefact is a failure: a test that skips on every build
host never runs (#1368).
"""
import os


def resolve(arg, root):
    """(build directory, True if it was named rather than guessed)."""
    if arg:
        return arg, True
    env = os.environ.get("ECCE_TEST_BUILD")
    if env:
        return env, True
    return os.path.join(root, "build-cmake"), False


def missing(what, given, skip_code=0):
    """Report an absent artefact; the exit status the test should return."""
    print("%s  %s" % ("FAIL" if given else "SKIP", what))
    return 1 if given else skip_code
