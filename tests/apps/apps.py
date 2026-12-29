"""
Launch one installed ECCE GUI app headlessly and report what happened.

This is the tier neither existing suite reaches.  `tests/parsers` stops at a
parser script's stdout and `tests/dialogs` at the codereg dialogs; the
wx3.2/GTK3 bugs that have cost this port the most time live in the C++ apps
and are invisible to both:

  * #78 -- `wxGrid::CreateGrid()` synchronously firing
    `wxEVT_GRID_SELECT_CELL` during construction, into a handler whose
    dependencies did not exist yet.  Segfaulted `builder` on opening any job
    with vibrational data.
  * the layout reentrancy class documented in CLAUDE.md, where
    `DoSetSize` -> `wxEVT_SIZE` -> `Layout()` recurses, sometimes crashing
    *after* `Show()` has already returned.

Both are "the app dies on startup or shortly after", which is exactly what
can be checked without a human: start it, wait for a window, then keep
watching for a while, because the asynchronous variant does not crash until
after the window is up.

Apps are launched through their `/usr/bin/ecce-<name>` wrapper rather than
the binary in `$ECCE_HOME/bin`, because the wrapper is what sets ECCE_HOME,
ECCE_REALUSER and the GDK_BACKEND workaround, and what starts the background
services.  Running the binary directly is explicitly not supported.
"""

import fcntl
import os
import re
import tempfile
import shutil
import select
import signal
import subprocess
import sys
import threading
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import patience  # noqa: E402

# Line-buffered so a run killed by a timeout keeps its last lines in the log;
# block buffering lost up to 8 KB and pointed at the wrong case.
try:
    sys.stdout.reconfigure(line_buffering=True)
except (AttributeError, ValueError):
    pass

# Where the installed ECCE being tested lives.  Overridable so a developer
# can test a build installed somewhere writable instead of /opt/ecce -- see
# ECCE_HOME_DIR / ECCE_WRAPPER_DESTINATION in CMakeLists.txt.  Without that,
# testing any C++ change needs root, which is a poor property for the one
# suite that exists to catch packaging and startup problems.
INSTALL = os.environ.get("ECCE_TEST_HOME", "/opt/ecce")
WRAPPERS = os.environ.get("ECCE_TEST_WRAPPERS", "/usr/bin")


def _readVersion(root):
    try:
        with open(os.path.join(root, "data", "client", "config",
                               "Version")) as f:
            return f.read().strip()
    except OSError:
        return None


def installedVersion():
    return _readVersion(INSTALL)


def treeVersion():
    return _readVersion(os.path.dirname(os.path.dirname(
        os.path.dirname(os.path.abspath(__file__)))))


def versionMismatch():
    """A SKIP message when the install under test is another version.

    Its failures would be reported as this tree's (an older /opt/ecce makes
    newly added examples "missing").  ECCE_TEST_ANY_VERSION=1 runs anyway.
    """
    if os.environ.get("ECCE_TEST_ANY_VERSION") == "1":
        return None
    installed, tree = installedVersion(), treeVersion()
    if installed == tree:
        return None
    return ("SKIP: installed ECCE under %s is %s, this tree is %s; install "
            "this tree (ECCE_TEST_HOME) or set ECCE_TEST_ANY_VERSION=1"
            % (INSTALL, installed or "unknown", tree))


def _readBuildId(path):
    try:
        with open(path) as f:
            return f.read().strip() or None
    except OSError:
        return None


def treeBuildId():
    """The commit of this source tree, or None without git."""
    repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    try:
        out = subprocess.run(["git", "-C", repo, "rev-parse", "HEAD"],
                             stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                             timeout=30)
    except (OSError, subprocess.SubprocessError):
        return None
    return out.stdout.decode().strip() if out.returncode == 0 else None


def installMismatch():
    """Why the install under test is not this tree, or None.

    The Version string does not change between commits of a release, so
    the install's BuildId (the commit it was built from) is compared with
    this tree's (#1317).  Without git on either side nothing is claimed.
    ECCE_TEST_ANY_BUILD=1 runs anyway.
    """
    if os.environ.get("ECCE_TEST_ANY_BUILD") == "1":
        return None
    tree = treeBuildId()
    if not tree or not os.path.isdir(os.path.join(INSTALL, "bin")):
        return None
    built = _readBuildId(os.path.join(INSTALL, "data", "client", "config", "BuildId"))
    if built == "unknown" or built == tree:
        return None
    return ("SKIP: the ECCE installed under %s was built from %s, this tree is "
            "%s, so its failures would not be this tree's. Install this tree "
            "(ninja install with ECCE_TEST_HOME/ECCE_TEST_WRAPPERS, or "
            "tools/offload/run-offload.sh ... ctesti) or set "
            "ECCE_TEST_ANY_BUILD=1" % (INSTALL, built or "an older commit (no BuildId)",
                                        tree))


_installChecked = False


def checkInstall():
    """Say which install this test drives; exit 77 if it is not this tree.

    Called before anything is started from the install, so a stale
    /opt/ecce is refused by name instead of failing as if the code were at
    fault.  The skip is counted by ctest, not passed.
    """
    global _installChecked
    if _installChecked:
        return
    _installChecked = True
    why = installMismatch()
    if why:
        print(why, flush=True)
        sys.exit(77)
    if os.path.isdir(os.path.join(INSTALL, "bin")):
        print("install under test: %s, built from %s" % (
            INSTALL, _readBuildId(os.path.join(INSTALL, "data", "client", "config",
                                               "BuildId")) or "unknown"), flush=True)


class Result(object):
    def __init__(self, name):
        self.name = name
        self.windows = []
        self.log = ""
        self.returncode = None
        self.crashed = False
        self.sawWindow = False
        self.secondsToWindow = None
        self.exitedAfterWindow = False
        self.note = None
        self.inspected = None
        # Seconds run() watched after the window, and whether ready() was true.
        self.waited = None
        self.readyMet = None

    @property
    def signalName(self):
        if self.returncode is None or self.returncode >= 0:
            return None
        try:
            return signal.Signals(-self.returncode).name
        except ValueError:
            return "signal %d" % -self.returncode


def installed(name):
    return os.access(os.path.join(WRAPPERS, "ecce-" + name), os.X_OK)


def guiBinaries():
    """Installed binaries that link wxWidgets, i.e. the GUI apps.

    Discovered rather than listed so a newly added app is covered the moment
    it is packaged -- the same principle as tests/dialogs reading the .edml
    files instead of keeping its own code table.
    """
    checkInstall()
    found = []
    binDir = os.path.join(INSTALL, "bin")
    if not os.path.isdir(binDir):
        return found
    for entry in sorted(os.listdir(binDir)):
        path = os.path.join(binDir, entry)
        if not os.access(path, os.X_OK) or os.path.isdir(path):
            continue
        if not installed(entry):
            continue
        result = subprocess.run(["ldd", path], stdout=subprocess.PIPE,
                                stderr=subprocess.DEVNULL)
        if b"libwx_gtk3" in result.stdout:
            found.append(entry)
    return found


def startServices(display, log=None):
    """Bring up the gateway and data server once, before any app runs.

    Every wrapper does this itself on first launch, but doing it here keeps
    the ~10s of broker startup out of the first app's window timeout, where
    it would look like that app being slow.
    """
    checkInstall()
    for script in ("ecce-dataserver-start", "ecce-gateway-start"):
        # ECCE_GATEWAY_START / ECCE_DATASERVER_START point at an alternative
        # copy of the script.  This exists because /opt/ecce is root-owned:
        # a fix to a service script cannot be tried out without a packaging
        # round-trip otherwise, and bugs in these scripts are what this suite
        # most often finds.  Normal runs leave
        # these unset and use what is installed.
        override = os.environ.get(script.upper().replace("-", "_"))
        path = override or os.path.join(INSTALL, "bin", script)
        if not os.access(path, os.X_OK):
            continue
        result = subprocess.run([path], env=display.env(),
                                stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=180)
        if log is not None:
            log.append("%s: %s" % (script, result.stdout.decode(
                "utf-8", "replace").strip().replace("\n", " | ")))


def serviceState(display=None):
    """Are the two services up?  ASK ABOUT THE RIGHT DISPLAY.

    The broker file and the credential file are per session (host and
    display), so `ecce-gateway-status` answers about whatever $DISPLAY it
    inherits -- with none passed that is the developer's own desktop, not
    the Xvfb this run started its session on.  stopServices() needs the
    same display, or it leaves this run's broker running.
    """
    states = {}
    env = display.env() if display is not None else None
    for script, key in (("ecce-gateway-status", "gateway"),
                        ("ecce-dataserver-status", "dataserver")):
        path = os.path.join(INSTALL, "bin", script)
        if not os.access(path, os.X_OK):
            continue
        result = subprocess.run([path], env=env, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=120)
        text = result.stdout.decode("utf-8", "replace")
        states[key] = "not running" not in text
    return states


def stopServices(display=None):
    """Stop what this run started -- on the display it started it on.

    See serviceState(): without the display, ecce-gateway-stop would remove
    the ambient display's session files, not this run's.
    """
    env = dict(display.env() if display is not None else os.environ)
    #  Let the reaper run for the shutdown, whatever the sweep set.
    #
    #  ecce-gateway-stop hands the broker to ecce-gateway-reap, which knows
    #  whether another display still needs it.  The suite sets ECCE_NO_REAP=1
    #  for the sweep (see run_tests.py); inherited here, the broker would
    #  never be stopped.
    env.pop("ECCE_NO_REAP", None)
    for script in ("ecce-gateway-stop", "ecce-dataserver-stop"):
        path = os.path.join(INSTALL, "bin", script)
        if os.access(path, os.X_OK):
            subprocess.run([path], env=env, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL, timeout=120)


_liveLog = [lambda: ""]


def log_so_far():
    """What the app run() is watching has written so far."""
    return _liveLog[0]()


def log_has(regex, count=1):
    """A `ready` function: true once `count` lines match `regex` (re.M).

    Use it with a generous `settle`: the run goes on at once when the lines
    are there and waits up to settle seconds on a busy machine.
    """
    pattern = re.compile(regex, re.M)

    def ready():
        return len(pattern.findall(log_so_far())) >= count
    return ready


def log_has_all(*conditions):
    """A `ready` function that is true when every (regex, count) is met."""
    parts = [log_has(*c) if isinstance(c, tuple) else log_has(c)
             for c in conditions]
    return lambda: all(p() for p in parts)


def organizer_done(script):
    """A `ready` function: the Organizer has answered the last command of
    its ECCE_TEST_ORGANIZER script (the commands run in order)."""
    lines = [l.strip() for l in open(script).read().splitlines() if l.strip()]
    # A command can occur several times: wait for all its answers.
    return log_has(r"^ECCE_TEST_ORGANIZER: %s: .*\n" % re.escape(lines[-1]),
                   lines.count(lines[-1]))


def tell(display, script, line, seconds=60, then=0.0):
    """Give the Organizer a hook command and wait for its answer, longer on a
    busy machine; for `inspect`. Returns the answer, None without one."""
    key = "ECCE_TEST_ORGANIZER: %s: " % line

    def said():
        return [l[len(key):] for l in display.appLog().split("\n")[:-1]
                if l.startswith(key)]
    before = len(said())
    with open(script, "a") as handle:
        handle.write(line + "\n")
    patience.waitFor(lambda: len(said()) > before, seconds, every=0.05)
    time.sleep(then)
    return said()[before] if len(said()) > before else None


def waited_note(result):
    """For a failure message: how long run() waited and whether it gave up."""
    if result.waited is None:
        return ""
    return " (waited %.0f s%s)" % (
        result.waited, "" if result.readyMet in (None, True)
        else ", gave up at the limit")


def run(display, name, args=(), windowTimeout=40, settle=8, env=None,
        inspect=None, ready=None):
    """Start ecce-<name>, wait for a window, watch it, then shut it down.

    `env` adds variables to the display's environment for this one app.
    `inspect(display)` runs once the settle period is over, while the app
    is still up; its return value is left in result.inspected.
    With `ready`, settle is a timeout: stop watching once ready() is true.
    """
    checkInstall()
    result = Result(name)
    before = set(wid for wid, _ in display.windows())

    command = [os.path.join(WRAPPERS, "ecce-" + name)] + list(args)
    environment = display.env()
    # The start-up and repair markers some checks read (ECCE_DIAG).
    environment.setdefault("ECCE_DIAG", "1")
    environment.update(env or {})
    if environment.get("ECCE_TEST_GDB") and shutil.which("gdb"):
        # A copy of the wrapper that runs the program under gdb and prints
        # a backtrace when it stops on a signal.
        text = open(command[0]).read().replace(
            '"$ECCE_HOME/bin/%s"' % name,
            'gdb -batch -return-child-result'
            ' -iex "set debuginfod enabled ${ECCE_GDB_DEBUGINFOD:-on}"'
            ' -iex "set pagination off"'
            # With ECCE_GDB_LOG the stacks also go to that file, whole,
            # where a log tail would cut them.
            ' ${ECCE_GDB_LOG:+-iex "set logging file $ECCE_GDB_LOG"'
            ' -iex "set logging overwrite on" -iex "set logging enabled on"}'
            # Signals GLib and threads use in normal running: not a stop.
            ' -ex "handle SIGPIPE SIGUSR1 SIGUSR2 SIG32 SIG33 SIG34 SIG35'
            ' nostop noprint pass"'
            ' -ex run -ex "bt 150" -ex "info threads"'
            ' -ex "thread apply all bt 60"'
            ' --args "$ECCE_HOME/bin/%s"' % name)
        patched = os.path.join(tempfile.mkdtemp(prefix="ecce-gdb-"),
                               "ecce-" + name)
        open(patched, "w").write(text)
        os.chmod(patched, 0o755)
        command[0] = patched
    logFile = subprocess.PIPE
    proc = subprocess.Popen(command, env=environment, stdout=logFile,
                            stderr=subprocess.STDOUT,
                            start_new_session=True)
    # Read while the app runs: a pipe nobody reads holds 64 KiB, after
    # which the app blocks in its next write to stderr and stops answering.
    chunks = []
    reader = threading.Thread(target=_drain, args=(proc, chunks), daemon=True)
    reader.start()

    def collected():
        reader.join(15)
        return b"".join(chunks).decode("utf-8", "replace")

    started = time.time()
    deadline = started + windowTimeout
    while time.time() < deadline:
        if proc.poll() is not None:
            # Exited before ever showing a window.
            result.returncode = proc.returncode
            result.log = collected()
            result.crashed = proc.returncode is not None and proc.returncode < 0
            return result
        now = display.windows()
        new = [(wid, title) for wid, title in now if wid not in before]
        #  An id that is gone can come back as this app's window.
        before &= set(wid for wid, _ in now)
        if new:
            result.sawWindow = True
            result.secondsToWindow = round(time.time() - started, 1)
            result.windows = new
            break
        time.sleep(0.5)

    # Keep watching: the layout-reentrancy class of bug crashes well after
    # the window is up, which a "did it start?" check alone would miss.
    _liveLog[0] = lambda: b"".join(chunks).decode("utf-8", "replace")
    settleStart = time.time()
    endSettle = settleStart + settle
    while time.time() < endSettle:
        if proc.poll() is not None:
            result.returncode = proc.returncode
            result.log = collected()
            #  A CRASH is dying on a signal.  Exiting of its own accord
            #  after showing a window is a different thing and belongs in
            #  a different sentence -- for a helper (msgdialog, run with
            #  no message to show) it is the expected behaviour, and
            #  calling it "CRASHED (status None)" was a false failure
            #  with a confusing report to go with it.
            result.exitedAfterWindow = True
            result.crashed = proc.returncode < 0
            result.note = ("exited %s after its window appeared"
                           % (result.signalName or
                              "with status %d" % proc.returncode))
            return result
        if ready is not None and ready():
            result.readyMet = True
            break
        time.sleep(0.5)
    else:
        if ready is not None:
            result.readyMet = bool(ready())
    result.waited = time.time() - settleStart
    if ready is not None:
        print("  watched %.0f s%s" % (result.waited, "" if result.readyMet
                                      else ", gave up at the limit"), flush=True)

    result.windows = [(wid, title) for wid, title in display.windows()
                      if wid not in before]
    if inspect is not None:
        # What the app has written so far, for an inspect that waits on the
        # replies to its own commands; it can end mid-line.
        display.appLog = lambda: b"".join(chunks).decode("utf-8", "replace")
        result.inspected = inspect(display)
    _terminate(proc)
    result.returncode = proc.returncode
    result.log = collected()
    return result


def picture(displayName, path, wid=None):
    """A PNG of the root window of `displayName`, or of the part window `wid`
    covers, whatever lies over it included.  By Pillow, not by ImageMagick's
    import, which a test machine need not have.  False, with the reason
    printed, if there is no picture."""
    try:
        from PIL import ImageGrab
        box = None
        if wid is not None:
            out = subprocess.run(["xwininfo", "-display", displayName, "-id",
                                  str(wid)], capture_output=True, text=True).stdout
            x, y, w, h = [int(re.search(re.escape(key) + r":\s*(-?\d+)", out).group(1))
                          for key in ("Absolute upper-left X",
                                      "Absolute upper-left Y", "Width", "Height")]
            box = (x, y, x + w, y + h)
        image = ImageGrab.grab(xdisplay=displayName)
        (image.crop(box) if box else image).convert("RGB").save(path)
        return True
    except (ImportError, OSError, AttributeError) as err:
        print("      no picture %s: %s" % (os.path.basename(path), err))
        return False


def _terminate(proc):
    group = None
    try:
        group = os.getpgid(proc.pid)
        os.killpg(group, signal.SIGTERM)
    except (ProcessLookupError, PermissionError):
        pass
    _stop(proc)
    #  proc is the wrapper; the program can die a moment later.  X gives a dead
    #  program's window ids to the next one, which run() would then take for a
    #  window that was there before ("no window", #1097).
    end = time.time() + 5
    while group is not None and time.time() < end:
        try:
            os.killpg(group, 0)
        except (ProcessLookupError, PermissionError):
            break
        time.sleep(0.05)


def _stop(proc):
    try:
        proc.wait(timeout=15)
    except subprocess.TimeoutExpired:
        try:
            os.killpg(os.getpgid(proc.pid), signal.SIGKILL)
        except (ProcessLookupError, PermissionError):
            pass
        try:
            proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            pass


def _drain(proc, chunks=None):
    """Read whatever the app wrote, WITHOUT waiting forever for EOF.

    This used to be a bare proc.stdout.read(), which blocks until every
    writer closes the pipe.  _terminate() kills the app's process group,
    but the per-user services the wrapper starts -- apache2 for the data
    server, Xvfb, the JMS dispatcher -- can outlive it and still hold the
    inherited write end, so there is no EOF to wait for.

    That hung the whole suite for 26 minutes on one app in CI, until the
    job's wall-clock limit killed it (orphaned apache2 processes were
    listed in the runner's cleanup).  It never reproduced on a developer
    box, where the data server is usually already running and the wrapper
    therefore starts nothing that could inherit the pipe.

    A bounded read means a stuck app costs its own timeout and is
    reported, instead of taking the run with it.
    """
    #  Without a list (callers outside run()), return what was read.
    if chunks is None:
        got = []
        _drain(proc, got)
        return b"".join(got).decode("utf-8", "replace")
    if proc.stdout is None:
        return
    fd = proc.stdout.fileno()
    try:
        flags = fcntl.fcntl(fd, fcntl.F_GETFL)
        fcntl.fcntl(fd, fcntl.F_SETFL, flags | os.O_NONBLOCK)
    except OSError:
        return

    while True:
        try:
            ready, _, _ = select.select([fd], [], [], 0.5)
        except (OSError, ValueError):
            break
        if not ready:
            # Nothing pending.  If the app itself is gone, anything still
            # holding the pipe is a service we do not want to wait on.
            if proc.poll() is not None:
                break
            continue
        try:
            data = proc.stdout.read()
        except (OSError, ValueError):
            break
        if data is None:          # non-blocking read with nothing ready
            continue
        if data == b"":           # real EOF
            break
        chunks.append(data)


def skipUnlessRunnable():
    """Exit 77 (ctest SKIP) unless an install and Xvfb are here."""
    import shutil
    if not os.path.isdir(WRAPPERS) or not installed("builder"):
        print("SKIP: no ecce-builder under %s" % WRAPPERS)
        sys.exit(77)
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        sys.exit(77)
