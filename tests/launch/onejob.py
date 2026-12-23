"""What the launch tests of ECCE-PW, ECCE-MD and prepared LAMMPS systems share.

One calculation created from a deck of its input generator, launched, followed
to its end by the real job monitor, and its stored properties read back.
"""
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "apps"))

import harness  # noqa: E402
from harness import say  # noqa: E402

failures = []


def check(ok, what, detail=None):
    say("  %s %s%s" % ("ok  " if ok else "FAIL", what, "" if ok or detail is None else ": %s" % (detail,)))
    if not ok:
        failures.append(what)
    return bool(ok)


def finish():
    say("%d failed: %s" % (len(failures), "; ".join(failures)) if failures else "all passed")
    return 1 if failures else 0


def offered(build, switch):
    """Whether the build tree was configured with this option on."""
    with open(os.path.join(build, "CMakeCache.txt"), errors="replace") as h:
        return re.search(r"^%s:\w+=(ON|TRUE|YES|1)$" % switch, h.read(), re.M | re.I) is not None


def dataFolder(s, added):
    """data/client of the test's install as links to the tree, and `added`:
    path below it -> file or folder that an install has there and the tree not."""
    client, tree = os.path.join(s.state, "tree-install", "data", "client"), os.path.join(REPO, "data", "client")
    os.unlink(client)            # the link harness.treeInstall made
    folders = {os.path.dirname(p) for p in added} - {""}
    for sub in [""] + sorted(folders):
        os.makedirs(os.path.join(client, sub), exist_ok=True)
        for n in os.listdir(os.path.join(tree, sub)):
            if os.path.join(sub, n) not in folders:
                os.symlink(os.path.join(tree, sub, n), os.path.join(client, sub, n))
    for path, source in added.items():
        os.symlink(source, os.path.join(client, path))


def bundled(build, tag, program, added, keep):
    """A session where `program`, a path in the build tree, is ECCE's own."""
    exe = harness.buildtree.exe(os.path.join(build, program))
    if not os.access(exe, os.X_OK):
        harness.buildtree.missing("%s is not built in %s" % (program, build))
    s = harness.Session(build, tag, {}, local=True, keep=keep)
    #  Found without a registration, as in a package.
    os.unlink(os.path.join(s.state, ".ECCE", "CONFIG.localhost"))
    harness.link(exe, os.path.join(s.home, "bin", os.path.basename(program)))
    dataFolder(s, added)
    return s


def folders(s):
    work, rundir = os.path.join(s.state, "decks"), os.path.join(s.state, "run")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    os.makedirs(rundir, exist_ok=True)
    return work, rundir


def calcDir(url):
    path = url.rstrip("/")
    return path[len("file://"):] if path.startswith("file://") else path


def run(s, name, structure, text, kind, code, deckName, outName, theory, runtype, work, rundir, seconds=600):
    """The url of the completed calculation, or None."""
    atoms, cell = structure
    path, xyz = os.path.join(work, name + ".deck"), os.path.join(work, name + ".xyz")
    with open(path, "w") as h:
        h.write(text)
    with open(xyz, "w") as h:
        #  The Lattice of an extended xyz becomes the cell of the calculation.
        h.write("%d\n%s\n" % (len(atoms), 'Lattice="%s"' % " ".join("%.8f" % x for v in cell for x in v)
                              if cell else name))
        for a, r in atoms:
            h.write("%s %.6f %.6f %.6f\n" % ((a,) + tuple(r)))
    url, out = s.create(name, kind, path, deckName, rundir,
                        extra=("procs=1", "code=" + code, "xyz=" + xyz, "theory=" + theory, "runtype=" + runtype))
    if not check(url is not None, name + " created", out):
        return None
    rc, out = s.launch(url)
    if not check(rc == 0, name + ": Launch ran to the end", out[-2000:]):
        return None
    state = s.waitState(url, seconds=seconds)
    if not check(state == "completed", "%s reached completed (last: %s)" % (name, state)):
        say(s.driver("reason", url)[1])
        return None
    time.sleep(2)
    check(os.path.exists(os.path.join(calcDir(url), "Outputs", outName)), name + ": the output was stored")
    return url


def output(url, outName):
    with open(os.path.join(calcDir(url), "Outputs", outName), errors="replace") as h:
        return h.read()


def stored(url, key):
    """The text of a stored property, '' when there is none."""
    path = os.path.join(calcDir(url), "Props", key)
    if not os.path.exists(path):
        return ""
    with open(path, errors="replace") as h:
        return h.read()


def numbers(url, key):
    return [float(v) for v in re.sub(r"<[^>]*>", " ", stored(url, key)).split()]


def same(a, b, limit):
    return len(a) == len(b) and len(a) > 0 and all(abs(x - y) <= limit for x, y in zip(a, b))


def haveProps(s, url, name, want):
    props = s.props("file://" + calcDir(url))
    say("  properties: " + " ".join(props))
    missing = [k for k in want if k not in props]
    return check(not missing, name + ": the properties are stored", "missing " + " ".join(missing))


def frames(url):
    return len(re.findall(r"<step ", stored(url, "GEOMTRACE")))


def results(s, build, url, command="show"):
    """What ecce-results says of the stored results.h5."""
    h5 = os.path.join(calcDir(url), "Outputs", "results.h5")
    if not check(os.path.exists(h5), "results.h5 is stored"):
        return ""
    return subprocess.run([os.path.join(build, "ecce-results"), command, h5], env=s.env(),
                          stdout=subprocess.PIPE, universal_newlines=True).stdout
