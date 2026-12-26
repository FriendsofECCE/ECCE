"""
Headless driver for the ``scripts/codereg`` dialogs.

Each codereg dialog is a standalone process with a narrow, already-existing
contract (see ``scripts/codereg/globals.py``):

    argv:  <restoreFile> <udpPort> <GUIValues|NO_GUIValues> <Writable|...>
           <DebugOn|DebugOff> <category> <theory> <runtype> <calcName>
           <rxnFlag> <symmetry> <nElec> <mult> <nFrozen> <nOcc> <nVirt>
           <nModes> [chainedMetadynamics]
    stdin: nothing
    in:    the restore file, a GUIValues dump (name|value|unit|...)
    out:   one ``name|value|unit|enabled|export|type`` line per changed
           widget, over UDP to <udpPort>

That is a testable interface as it stands -- no new "test mode" and no
changes to shipped code are needed to drive it.  This module supplies the
argv, optionally a restore file, binds the UDP socket, and runs the dialog
under a headless display.

Headless display, in order of preference:

  * ``broadwayd`` -- GTK3's own displayless backend.  Needs no X server at
    all, and is present on a stock Debian desktop (``libgtk-3-bin``), so
    this suite has the same "runs on any dev box and in CI" property as
    tests/parsers.  Verified to run wxPython 4.2.3 / wxWidgets 3.2.7.
  * ``xvfb-run`` -- the conventional choice, if installed.
  * ``$DISPLAY`` -- last resort, and only when ECCE_DIALOG_TESTS_USE_DISPLAY
    is set, because it flashes real windows on a real desktop.

If none is available the runner skips rather than fails.
"""

import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
CODEREG = os.path.join(REPO, "scripts", "codereg")
SHIM = os.path.join(HERE, "_introspect.py")

# argv positions, from globals.py's Globals.__init__ -- named so a change
# there shows up here as a rename rather than a silent off-by-one.
ARGV_FIELDS = (
    "restoreFile", "port", "restoreFlag", "readOnlyFlag", "debugFlag",
    "category", "theory", "runType", "calculationName", "reactionStudyFlag",
    "symmetryGroup", "numElectrons", "spinMultiplicity", "numFrozenOrbs",
    "numOccupiedOrbs", "numVirtualOrbs", "numNormalModes",
)

DEFAULTS = {
    "restoreFlag": "NO_GUIValues",
    "readOnlyFlag": "Writable",
    "debugFlag": "DebugOff",
    "category": "SCF",
    "theory": "RHF",
    "runType": "Energy",
    "calculationName": "harness",
    "reactionStudyFlag": "0",
    "symmetryGroup": "C1",
    "numElectrons": "10",
    "spinMultiplicity": "1",
    "numFrozenOrbs": "1",
    "numOccupiedOrbs": "5",
    "numVirtualOrbs": "2",
    "numNormalModes": "3",
}


class HarnessUnavailable(Exception):
    """No headless display available; the caller should skip, not fail."""


class DialogError(Exception):
    pass


class Display(object):
    """A headless display for the lifetime of a test run."""

    def __init__(self, debug=False):
        # When set, every dialog is launched with DebugOn, which makes
        # globals.py/templates.py emit their [ecce-dialog] troubleshooting
        # lines on stderr -- including why a restored value was skipped.
        self.debug = debug
        #  Not on the user's session bus, as tests/apps/xdisplay.py (#1097).
        os.environ.update(NO_AT_BRIDGE="1", GTK_USE_PORTAL="0",
                          DBUS_SESSION_BUS_ADDRESS="unix:path=/nonexistent")
        self.env = {}
        self.wrapper = []
        self.kind = None
        self._proc = None
        #  Snapshot before anything starts, so __exit__ can tell this
        #  run's shared-memory surfaces from a developer's own broadway
        #  session that happens to be open.
        self._shmBefore = self._broadwaySegments()

    def __enter__(self):
        if shutil.which("broadwayd"):
            try:
                self._startBroadway()
            except HarnessUnavailable:
                # Ubuntu 24.04's wxPython cannot use GDK's broadway
                # backend; an X server stand-in still works.
                if not shutil.which("xvfb-run"):
                    raise
                if self._proc is not None:
                    self._proc.kill()
                    self._proc = None
                self.env = {}
                self._startXvfb()
        elif shutil.which("xvfb-run"):
            self._startXvfb()
        elif (os.environ.get("DISPLAY")
              and os.environ.get("ECCE_DIALOG_TESTS_USE_DISPLAY")):
            self.kind = "DISPLAY=%s" % os.environ["DISPLAY"]
        else:
            raise HarnessUnavailable(
                "no headless display: install broadwayd (libgtk-3-bin) or "
                "xvfb, or set ECCE_DIALOG_TESTS_USE_DISPLAY=1 to use $DISPLAY "
                "(opens real windows on your desktop)")
        return self

    def _startXvfb(self):
        # One X server for the whole run: xvfb-run -a per dialog raced on
        # display numbers and crashed about one dialog in 300 in CI.
        if shutil.which("Xvfb"):
            self._proc = subprocess.Popen(
                # Without -noreset the server restarts when its last client
                # leaves, and refuses a dialog that connects just then.
                ["Xvfb", "-noreset", "-displayfd", "1", "-nolisten", "tcp",
                 "-screen", "0", "1280x1024x24"],
                stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
            number = self._proc.stdout.readline().strip()
            if number:
                self.kind = "Xvfb :%s" % number.decode()
                self.env = {"DISPLAY": ":%s" % number.decode(),
                            "GDK_BACKEND": "x11"}
                return
            self._proc.kill()
            self._proc = None
        self.kind = "xvfb-run"
        self.wrapper = ["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24 -noreset"]

    def _startBroadway(self):
        # Pick a display number nobody is using; broadwayd listens on
        # 8080+N, so probe that rather than guessing.
        for number in range(30, 60):
            if _portFree(8080 + number):
                break
        else:
            raise HarnessUnavailable("no free broadway display number")
        self._proc = subprocess.Popen(
            ["broadwayd", ":%d" % number],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        deadline = time.time() + 10
        while time.time() < deadline:
            if _portFree(8080 + number):
                if self._proc.poll() is not None:
                    raise HarnessUnavailable("broadwayd exited immediately")
                time.sleep(0.1)
                continue
            break
        else:
            raise HarnessUnavailable("broadwayd did not start")
        self.kind = "broadwayd :%d" % number
        self.env = {
            "GDK_BACKEND": "broadway",
            "BROADWAY_DISPLAY": ":%d" % number,
            "DISPLAY": "",
        }
        self._waitUntilUsable()

    def _waitUntilUsable(self):
        """Wait until a GTK client can actually connect, not just until the
        port is bound.

        broadwayd binds its port before it is ready to serve, and on a slow
        machine the gap is big enough to matter: the first CI run of this
        suite failed the first two codes alphabetically with "Unable to
        access the X Display" and then succeeded for all the rest. Probing
        with a real wx client is the only check that means anything here.
        """
        environment = dict(os.environ)
        environment.update(self.env)
        probe = "import wx; wx.App(); raise SystemExit(0)"
        deadline = time.time() + 30
        lastError = ""
        while time.time() < deadline:
            result = subprocess.run([sys.executable, "-c", probe],
                                    env=environment,
                                    stdout=subprocess.DEVNULL,
                                    stderr=subprocess.PIPE)
            if result.returncode == 0:
                return
            lastError = result.stderr.decode("utf-8", "replace").strip()
            time.sleep(0.5)
        raise HarnessUnavailable(
            "broadwayd is listening but no wx client can connect: %s"
            % lastError[-300:])

    @staticmethod
    def _broadwaySegments():
        """The /dev/shm surfaces broadwayd and its clients create.

        Each GTK client maps its window surface as a POSIX shared memory
        object named bdw-<random>.  broadwayd does not unlink them when
        it is terminated, and neither do the clients, so every run of
        this suite leaves one behind per dialog it opened -- about
        seventy.  They are 3 MB each and /dev/shm is RAM, so this is a
        real leak, not a tidiness question: repeated runs on one machine
        accumulated 1963 of them, 5.8 GB, until the desktop started
        killing processes for want of memory.
        """
        try:
            return set(name for name in os.listdir("/dev/shm")
                       if name.startswith("bdw-"))
        except OSError:
            return set()

    def __exit__(self, *exc):
        if self._proc is not None:
            self._proc.terminate()
            try:
                self._proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self._proc.kill()

        #  Remove only the segments THIS run created.  Deleting every
        #  bdw-* would be wrong: a developer may have a real broadway
        #  session of their own open, and pulling its surfaces out from
        #  under it is not this suite's business.
        for name in self._broadwaySegments() - self._shmBefore:
            try:
                os.unlink(os.path.join("/dev/shm", name))
            except OSError:
                pass
        return False


def _portFree(port):
    probe = socket.socket()
    try:
        probe.connect(("127.0.0.1", port))
    except OSError:
        return True
    finally:
        probe.close()
    return False


def buildArgv(**overrides):
    unknown = set(overrides) - set(ARGV_FIELDS)
    if unknown:
        raise ValueError("unknown dialog argument(s): %s"
                         % ", ".join(sorted(unknown)))
    values = dict(DEFAULTS)
    values.update({k: str(v) for k, v in overrides.items()})
    return [values.get(field, "") for field in ARGV_FIELDS]


#  What GTK and wx say when no X server answered them.  The same dialog started
#  again tells a busy machine from a fault (#474).
NO_DISPLAY = ("initialize GTK", "Unable to access the X Display",
              "without a display connection")


def runDialog(display, script, restore=None, timeout=90, environ=None,
              **overrides):
    """_runDialog(), started up to three times when it found no X server."""
    for attempt in range(1, 4):
        try:
            return _runDialog(display, script, restore, timeout, environ,
                              **overrides)
        except DialogError as exc:
            if attempt == 3 or not any(m in str(exc) for m in NO_DISPLAY):
                raise
            print("start %d of %s: no X display"
                  % (attempt, os.path.basename(script)))


def _runDialog(display, script, restore=None, timeout=90, environ=None,
               **overrides):
    """Run one codereg dialog headlessly and return what it built.

    ``script`` is a bare name (``ged16theory.py``) or a path.  ``restore`` is
    an optional list of GUIValues dump lines; passing it switches the dialog
    into ``GUIValues`` restore mode automatically.  ``environ`` adds
    environment variables a dialog reads its defaults from.

    Returns the parsed inventory dict: every widget the dialog constructed,
    with its GUIValues ``name``, its live choice list, default and value,
    plus every line the dialog sent back over the socket.
    """
    if display.debug:
        overrides.setdefault("debugFlag", "DebugOn")
    path = script if os.path.isabs(script) else os.path.join(CODEREG, script)
    if not os.path.exists(path):
        raise DialogError("no such dialog script: %s" % path)

    workdir = tempfile.mkdtemp(prefix="ecce-dialog-")
    try:
        restorePath = os.path.join(workdir, "restore.in")
        if restore is not None:
            overrides.setdefault("restoreFlag", "GUIValues")
            with open(restorePath, "w") as handle:
                for line in restore:
                    handle.write(line.rstrip("\n") + "\n")
                handle.write("END_GUIValues\n")
        else:
            open(restorePath, "w").close()
        overrides["restoreFile"] = restorePath

        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.bind(("127.0.0.1", 0))
        sock.settimeout(0)
        overrides["port"] = sock.getsockname()[1]

        outPath = os.path.join(workdir, "inventory.json")
        env = dict(os.environ)
        env.update(display.env)
        env.update(environ or {})
        # Font preferences must not make inventories depend on the user's home.
        env["HOME"] = workdir
        env["ECCE_REALUSERHOME"] = workdir
        env["ECCE_HARNESS_SCRIPT"] = path
        env["ECCE_HARNESS_OUT"] = outPath
        env["PYTHONPATH"] = CODEREG + os.pathsep + env.get("PYTHONPATH", "")
        env["PYTHONDONTWRITEBYTECODE"] = "1"

        argv = [sys.executable, SHIM] + buildArgv(**overrides)
        try:
            proc = subprocess.run(
                display.wrapper + argv, env=env, cwd=CODEREG,
                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                timeout=timeout)
        except subprocess.TimeoutExpired:
            raise DialogError("%s did not exit within %ds -- a dialog that "
                              "blocks here is a real bug (Finalize() is "
                              "already neutered by the shim)"
                              % (os.path.basename(path), timeout))

        if not os.path.exists(outPath):
            raise DialogError(
                "%s produced no inventory (exit %d)\n--- stderr ---\n%s"
                % (os.path.basename(path), proc.returncode,
                   proc.stderr.decode("utf-8", "replace").strip()))
        with open(outPath) as handle:
            inventory = json.load(handle)

        inventory["stdout"] = proc.stdout.decode("utf-8", "replace")
        inventory["stderr"] = proc.stderr.decode("utf-8", "replace")
        inventory["returncode"] = proc.returncode
        inventory["emitted"] = _drain(sock)
        sock.close()
        return inventory
    finally:
        shutil.rmtree(workdir, ignore_errors=True)


def nativeProgram():
    """The ecce-dialog of this build, "" without one."""
    path = (os.environ.get("ECCE_DIALOG") or
            os.path.join(REPO, "build-cmake", "bin", "ecce-dialog"))
    return path if os.path.exists(path) else ""


def runNative(path, **overrides):
    """The inventory of a dialog that exists only as a .dlg, from ecce-dialog,
    in the shape runDialog() returns. Needs no display."""
    values = buildArgv(restoreFile=os.devnull, port=0,
                       restoreFlag="NO_GUIValues", **overrides)
    try:
        proc = subprocess.run([nativeProgram(), "--inventory", path] + values,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                              timeout=60)
    except (OSError, subprocess.TimeoutExpired) as exc:
        raise DialogError("ecce-dialog --inventory: %s" % exc)
    if proc.returncode != 0:
        raise DialogError("ecce-dialog --inventory failed: %s"
                          % proc.stderr.decode("utf-8", "replace").strip())
    widgets = []
    for w in json.loads(proc.stdout.decode("utf-8"))["widgets"]:
        live = {k: w.get(k) for k in ("name", "choices", "default", "value")}
        if w["choices"]:
            live["selection"] = (w["choices"].index(w["value"])
                                 if w["value"] in w["choices"] else -1)
        widgets.append({"widget": w["kind"], "live": live,
                        "args": {"name": w["name"], "label": w["label"]}})
    return {"widgets": widgets}


def _drain(sock):
    lines = []
    while True:
        try:
            chunk = sock.recv(65536)
        except OSError:
            break
        for line in chunk.decode("utf-8", "replace").splitlines():
            if line:
                lines.append(line)
    return lines


def choiceWidgets(inventory):
    """Every widget in an inventory that offers a fixed list of strings."""
    found = []
    for rec in inventory["widgets"]:
        live = rec.get("live") or {}
        choices = live.get("choices")
        if not choices:
            continue
        found.append({
            "name": live.get("name") or rec["args"].get("name"),
            "choices": choices,
            "default": live.get("default"),
            "selection": live.get("selection"),
            "label": rec["args"].get("label", ""),
            "line": rec.get("line"),
            "widget": rec["widget"],
        })
    return found
