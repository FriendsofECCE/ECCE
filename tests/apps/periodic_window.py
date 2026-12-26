"""The Builder on stored periodic calculations, headless, for the tests of #704:
own services, own data and own display."""
import argparse
import contextlib
import os
import shutil

import builder_overlay_test as bo
import harness
from harness import say

EXAMPLES = os.path.join(bo.REPO, "data", "client", "examples", "genchem")


def table(name, units, columns, rows):
    return ('<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
            '<table columnLabel="Component" columnLabels="%s" columns="%d" name="%s" rowLabel="Path Point" '
            'rowLabels="%s" rows="%d" units="%s">%s</table>\n'
            % (" ".join(columns), len(columns), name, " ".join(["-"] * len(rows)), len(rows), units,
               "\n".join(" ".join("%.8f" % v for v in row) for row in rows)))


def vector(name, units, values):
    return ('<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
            '<vector name="%s" rowLabel="Atom" rows="%d" units="%s">%s</vector>\n'
            % (name, len(values), units, " ".join("%.6f" % v for v in values)))


def store(calc, name, text):
    """A property file and its line in the folder's list."""
    props = os.path.join(calc, "Props")
    new = not os.path.exists(os.path.join(props, name))
    with open(os.path.join(props, name), "w") as f:
        f.write(text)
    if new:
        with open(os.path.join(props, ".ecce-meta"), "a") as f:
            f.write("%s\thttp://www.emsl.pnl.gov/ecce:mime-type\t\ttext/xml\n" % name)


class Window:
    def __init__(self, session, display, env, wrappers, project, png):
        self.session, self.display, self.env = session, display, env
        self.wrappers, self.project, self.png = wrappers, project, png

    def copy(self, stored, name):
        calc = os.path.join(self.project, name)
        shutil.copytree(os.path.join(EXAMPLES, stored), calc)
        return calc

    def run(self, calc, lines, prefix, extra=None, scene=False):
        return bo.runScript(self.session, self.display, self.env, self.wrappers, ["-context", "file://" + calc + "/"],
                            lines, self.png, prefix, dict({"ECCE_PANEL_MODE": "detail"}, **(extra or {})), scene=scene)


@contextlib.contextmanager
def window(name, words):
    ap = argparse.ArgumentParser(description=words.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(bo.REPO, "build-cmake"))
    ap.add_argument("--png", help="folder for the pictures (default: periodic-png in the build folder)")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    for tool in ("Xvfb", "import", "convert"):
        if not shutil.which(tool, path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
            harness.skip("%s is not installed" % tool)
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    png = args.png or os.path.join(build, "periodic-png")
    os.makedirs(png, exist_ok=True)
    s = harness.Session(build, name, {}, local=True, keep=args.keep)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    say("binaries: %s; pictures: %s" % (os.path.realpath(os.path.join(s.home, "bin", "builder")), png))
    display = None
    try:
        if not s.services(True):
            bo.check(False, "services came up")
            return
        xdisplay.SCREEN = "1500x950x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita", "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        env.setdefault("ECCE_PACK_DIRS", os.path.join(build, "test-packs"))
        project = os.path.join(s.localData(), "users", "local", "solids")
        os.makedirs(project, exist_ok=True)
        shutil.copy(bo.PROJECT_META, os.path.join(project, ".ecce-meta"))
        yield Window(s, display, env, wrappers, project, png)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()


def result():
    say("FAILED: " + "; ".join(bo.failures) if bo.failures else "PASSED")
    return 1 if bo.failures else 0
