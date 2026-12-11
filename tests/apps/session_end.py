Warning: truncated output (original token count: 37891)
Total output lines: 3392

#!/usr/bin/env python3
"""Does quitting the last app end an ECCE session? (#185)

With the Gateway window hidden (#93) there is no Quit button, so the
session has to end when its last app closes: `ecce` returns and the
gateway goes. The broker and the data server stay up; only an explicit Quit and Stop Server stops the broker.
This drives that through the real wrappers on a private Xvfb, closing
windows the way a window manager does (WM_DELETE_WINDOW):

  organizer   close the Organizer; `ecce` returns, the session's own broker
              (eccebroker, #1007) ends after its 10 s grace, the data
              server is still running
  builder     open a Builder first; closing the Organizer alone must not
              end the session, closing the Builder afterwards must
  jobstore    a stand-in for a running eccejobstore must not hold the
              session open, and must survive it, keeping its session's
              broker and files until it ends (#233, decision 6)
  stop        ecce-gateway-stop (Quit and Stop Server) ends the session
              and stops the broker
  quit-stop   the Organizer's Quit and Stop Server, clicked: all the
              teardown's output reaches `ecce`'s stream before it returns
  remote      #167's recipe (mode 2): with the server account marked
              (ecce-remote-setup --server) its mosquitto listens on TCP;
              a -remote client logs in to it with its data server account,
              and neither the server's own plain quit nor the client's quit
              stops it
  remote-refused  a login the (shared) message broker does not accept is
              reported in a dialog naming the account
  remote-down `ecce -remote` with nothing listening on the central
              server's ports: one message naming them, a non-zero exit,
              no gateway left to abort
  displays    one user on two displays: a broker and socket each, one
              ending with its session while the other stays
  same-display  two `ecce` on one display are two sessions (#233): each
              ends alone, and neither sweeps the other's files
  two-sessions  two sessions; the second's Quit and Stop Server is not
              offered and its scripts refuse, the first keeps browsing,
              opening a calculation and publishing (the alpha.6-rc2 report);
              -server and -shared: the same in modes 2 and 3
  services-killed  data server and broker killed under a running
              Organizer: it says so and keeps running
  join        an app started without a session id joins the newest live
              session; with none alive it is a session of its own
  display-changes  an app of the session started with another DISPLAY
              (:N.0 for :N, as after an ssh -X reconnect) still counts
  shared      mode 3: a stand-in for ecce-broker.service, run as the unit
              runs it (ecce-broker-run --shared) from its own state
              directory, with an account from ecce-broker-setup --user, used by two
              "users" (two state directories) through siteconfig/
              SharedBroker; no quit, reap or Quit and Stop Server stops it,
              and no per-user broker is ever started
  first-local the first-start window (#240): a fresh client-only user answers
              "Store data on this computer"; later starts ask with it preselected
  create-account  #203: a fresh user on this computer's own data server is
              offered an account with the name and password just typed; a
              third start sets a new password with "Forgot password..."
  create-account-central  a central server's login offers no account and
              no reset, and names the administrator's reset command
  first-server  the same answering "Connect to a server" (this run's data server),
              then Edit > Change Server back to this computer
  auth-uselocal  the login window's "Use this computer instead" (its test
              hook), connecting to this run's data server: the switch is
              made and the same start goes on in local mode, as the next
  markers     the reaper alone: a broker under a server marker survives
              --if-idle; a per-user one does not
  window      ECCE_GATEWAY_WINDOW=1 keeps the Gateway window's behaviour
  bug         `ecce --bug`: a folder with session.log, service logs and
              ecce-diagnose output, and an archive, once the session ends

ECCE_SESSION_LIVENESS=lease (or =proc) in the environment runs every case
with that evidence of liveness alone (#233, SessionLease.H).

Different Unix users cannot be run without root, so a second "user" is
a second ECCE_REALUSERHOME of the same account; the scripts key all
their state and liveness by it.

Every process of this user on the test displays running an ECCE binary
is killed, and checked gone, between cases, so one case's leftover
window cannot hold the next one's session open.

Isolated exactly as run_tests.py is (isolate.py). `--tree <build-dir>`
tests an uninstalled change: bin/ becomes symlinks to the install with
gateway, organizer and builder taken from the build and the gateway and
broker scripts (and ecce-remote-setup) from packaging/.

    tests/apps/session_end.py [--tree build-cmake] [case ...]
"""

import argparse
import getpass
import os
import re
import shutil
import socket
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))


def treeHome(state, install, build):
    """An install whose gateway binary and gateway scripts are the tree's."""
    home = os.path.join(state, "tree-home")
    shutil.rmtree(home, ignore_errors=True)
    os.makedirs(os.path.join(home, "bin"))
    for entry in os.listdir(install):
        if entry != "bin":
            os.symlink(os.path.join(install, entry), os.path.join(home, entry))
    overrides = {"gateway": os.path.join(build, "gateway"),
                 "organizer": os.path.join(build, "organizer"),
                 "builder": os.path.join(build, "builder")}
    gwdir = os.path.join(REPO, "packaging", "gateway")
    for script in os.listdir(gwdir):
        if script.startswith("ecce-") and (script.endswith(".sh") or os.access(
                os.path.join(gwdir, script), os.X_OK)):
            overrides[script] = os.path.join(gwdir, script)
    overrides["ecce-remote-setup"] = os.path.join(
        REPO, "packaging", "dataserver", "ecce-remote-setup")
    overrides["ecce-dataserver-start"] = os.path.join(
        REPO, "packaging", "dataserver", "ecce-dataserver-start")
    overrides["ecce-dataserver-stop"] = os.path.join(
        REPO, "packaging", "dataserver", "ecce-dataserver-stop")
    overrides["ecce-dataserver-adduser"] = os.path.join(
        REPO, "packaging", "dataserver", "ecce-dataserver-adduser")
    overrides["ecce-diagnose"] = os.path.join(REPO, "packaging",
                                              "ecce-diagnose")
    #  The access rules the broker scripts read from server/ are installed;
    #  scripts this change adds are not in the install at all yet.
    entries = set(os.listdir(os.path.join(install, "bin"))) | set(overrides)
    for entry in entries:
        source = overrides.get(entry, os.path.join(install, "bin", entry))
        os.symlink(source, os.path.join(home, "bin", entry))
    return home


def parse():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("cases", nargs="*",
                        default=["organizer", "builder", "jobstore", "stop",
                                 "quit-stop",
                                 "remote", "remote-refused", "remote-down", "displays",
                                 "same-display", "two-sessions",
                                 "two-sessions-server", "two-sessions-shared",
                                 "services-killed",
                                 "display-changes", "join",
                                 "shared", "markers",
                                 "window", "bug"])
    parser.add_argument("--tree", help="build directory to take gateway from")
    parser.add_argument("--wrappers", help="directory holding the ecce "
                        "wrappers (default: <tree>/wrappers, else "
                        "ECCE_TEST_WRAPPERS or /usr/bin)")
    parser.add_argument("--one-process", action="store_true",
                        help="run every session with ECCE_ONE_PROCESS=1 (the default "
                        "since #1067)")
    parser.add_argument("--separate-processes", action="store_true",
                        help="run every session with ECCE_ONE_PROCESS=0, "
                        "one program per tool")
    return parser.parse_args()


args = parse()
install = os.environ.get("ECCE_TEST_HOME", "/opt/ecce")
sys.path.insert(0, HERE)
import isolate  # noqa: E402

state = isolate.resolveStateDir(isolate.runState("apps-session"))
os.makedirs(state, exist_ok=True)
if args.tree:
    build = os.path.abspath(args.tree)
    install = treeHome(state, install, build)
    # The build writes its wrappers without the execute bit (install()
    # adds it), so run executable copies of them.
    wrappers = os.path.join(state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(args.wrappers or os.path.join(build, "wrappers"),
                    wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
else:
    build = None
    wrappers = (args.wrappers or os.environ.get("ECCE_TEST_WRAPPERS")
                or "/usr/bin")
os.environ["ECCE_TEST_HOME"] = install
if args.separate_processes:
    os.environ["ECCE_ONE_PROCESS"] = "0"
elif args.one_process:
    os.environ["ECCE_ONE_PROCESS"] = "1"
os.environ.pop("ECCE_NO_REAP", None)     # the reaper is under test
# A local session runs ECCE's own broker, one per session (#1007); the
# mode-1 cases check that.  Server accounts and modes 2 and 3 keep mosquitto.
# ECCE_BROKER=mosquitto in the environment runs the old per-user route.

import apps      # noqa: E402  (reads ECCE_TEST_HOME at import)
import fixture   # noqa: E402
import resource_helper  # noqa: E402
import sessionkey  # noqa: E402
import xdisplay  # noqa: E402

try:
    from Xlib import X, display as xlibdisplay, protocol
except ImportError:
    X = None


def say(text):
    print(text, flush=True)


# --- the process table ---------------------------------------------------

SESSION_ID = re.compile(r"^[0-9a-f]{16}$")


def procs(where):
    """{pid: exe} of this user's processes in a session or on a display.

    where is a session id (16 lower-case hex characters, #233), which is
    what a session's liveness is decided by, or a display name, which
    is what clears a test display of everything on it.
    """
    var = "ECCE_SESSION_ID=" if SESSION_ID.match(where) else "DISPLAY="
    found = {}
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            if os.stat("/proc/" + entry).st_uid != os.getuid():
                continue
            exe = os.readlink("/proc/%s/exe" % entry)
            with open("/proc/%s/environ" % entry, "rb") as handle:
                env = handle.read().split(b"\0")
        except OSError:
            continue
        if (var + where).encode() in env:
            found[int(entry)] = exe
    return found


def ancestry(pid):
    """pid and its ancestors, up to init."""
    chain = []
    while pid > 1:
        chain.append(pid)
        try:
            with open("/proc/%d/stat" % pid) as handle:
                pid = int(handle.read().rsplit(")", 1)[1].split()[1])
        except (OSError, ValueError, IndexError):
            break
    return chain


def environOf(pid):
    try:
        with open("/proc/%d/environ" % pid, "rb") as handle:
            pairs = handle.read().split(b"\0")
    except OSError:
        return {}
    return dict(p.decode(errors="replace").split("=", 1)
                for p in pairs if b"=" in p)


def named(displayName, name):
    return [pid for pid, exe in procs(displayName).items()
            if os.path.basename(exe).split(" ")[0] == name]


def sessionProcs(displayName, keep=("eccejobstore",)):
    """{pid: name} of the session's apps still running."""
    found = {}
    for pid, exe in procs(displayName).items():
        exe = exe.replace(" (deleted)", "")
        name = os.path.basename(exe)
        link = os.path.join(install, "bin", name)
        if (name not in keep and os.path.exists(link)
                and os.path.realpath(link) == exe):
            found[pid] = name
    return found


def eccePids(displayName):
    """{pid: exe} of this user's ECCE binaries on displayName.

    An exe counts if $ECCE_HOME/bin/<name> resolves to it, which also
    catches apps the gateway or the dispatcher spawned outside the
    `ecce` process group -- the ones killpg cannot reach.
    """
    bindir = os.path.join(os.environ.get("ECCE_HOME", install), "bin")
    found = {}
    for pid, exe in procs(displayName).items():
        exe = exe.replace(" (deleted)", "")
        link = os.path.join(bindir, os.path.basename(exe))
        if os.path.lexists(link) and os.path.realpath(link) == exe:
            found[pid] = exe
    return found


def clearDisplay(displayName, statedirs=None):
    """Kill every ECCE process on displayName; True once none is.

    Verified by re-reading the process table, not by sleeping: SIGTERM,
    then SIGKILL for whatever is left after 10s.
    """
    def victims():
        pids = dict(eccePids(displayName))
        for pid, name in sessionProcs(displayName, keep=()).items():
            pids.setdefault(pid, name)
        return {pid: exe for pid, exe in pids.items() if alive(pid)}

    for sig, wait in ((15, 10), (9, 10)):
        for pid in victims():
            try:
                os.kill(pid, sig)
            except OSError:
                pass
        deadline = time.time() + wait
        while victims() and time.time() < deadline:
            time.sleep(0.2)
        if not victims():
            break
    left = victims()
    if left:
        say("    (still running on %s: %s)" % (displayName, left))
        return False
    return True


def alive(pid):
    try:
        os.kill(pid, 0)
        with open("/proc/%d/stat" % pid) as handle:
            return handle.read().rsplit(")", 1)[1].split()[0] != "Z"
    except OSError:
        return False


def pidfile(path):
    try:
        with open(path) as handle:
            return int(handle.read().strip())
    except (OSError, ValueError):
        return None


def statedir():
    return os.path.join(os.environ["ECCE_REALUSERHOME"], ".ECCE")


def builtin():
    """Does a local session of this run use ECCE's own broker (#1007)?"""
    return (os.environ.get("ECCE_BROKER") != "mosquitto"
            and not os.path.exists(os.path.join(statedir(),
                                                "mosquitto.server")))


def ownBrokers():
    """Pids of this state directory's eccebroker processes, by session id."""
    found = {}
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            exe = os.readlink("/proc/%s/exe" % entry)
            env = environOf(int(entry))
        except OSError:
            continue
        if (os.path.basename(exe) == "eccebroker"
                and env.get("ECCE_REALUSERHOME") ==
                os.environ["ECCE_REALUSERHOME"]):
            found[env.get("ECCE_SESSION_ID")] = int(entry)
    return found


def broker(session=None):
    """Pid of the broker a local session uses: its own eccebroker, or this
    user's mosquitto; None if there is none."""
    if builtin() and session is not None:
        return ownBrokers().get(session.sid(timeout=0))
    return pidfile(os.path.join(statedir(), "mosquitto.pid"))


def brokerSocket(session):
    """The socket in a session's broker file, or None."""
    try:
        with open(sessionkey.brokerFile(statedir(), session.sid(timeout=0))
                  ) as handle:
            for line in handle:
                if line.startswith("socket="):
                    return line.strip()[len("socket="):]
    except OSError:
        pass
    return None


def waitGone(pid, timeout):
    deadline = time.time() + timeout
    while alive(pid) and time.time() < deadline:
        time.sleep(0.3)
    return not alive(pid)


def portOpen(port):
    with socket.socket() as sock:
        sock.settimeout(0.5)
        return sock.connect_ex(("127.0.0.1", port)) == 0


def brokerPort():
    return int(os.environ["ECCE_BROKER_PORT"])


def holders(pid):
    """`name:pid` of the programs holding a connection to broker `pid`:
    the peer inode of each of its sockets is the client's own socket."""
    out = subprocess.run(["ss", "-xpnH"], stdout=subprocess.PIPE,
                         stderr=subprocess.DEVNULL).stdout.decode()
    rows = []
    for line in out.splitlines():
        f = line.split()
        if len(f) >= 8:
            rows.append((f[5], f[7], re.findall(r'\("([^"]+)",pid=(\d+)',
                                                line)))
    peers = set(peer for local, peer, who in rows
                if ("%d" % pid) in [w[1] for w in who])
    return ["%s:%s" % w for local, peer, who in rows if local in peers
            for w in who]


def brokerStopped(checks, amq, why, sock=None):
    if builtin():
        #  It ends ECCE_BROKER_LINGER s (10) after its last client left.
        if amq is not None and not waitGone(amq, 30):
            say("    broker %s still up; connections held by: %s"
                % (amq, holders(amq)))
        checks.check(amq is not None and waitGone(amq, 30),
                     "the session's broker %s ended on its own: %s"
                     % (amq, why))
        checks.check(sock is None or not os.path.exists(sock),
                     "and removed its socket")
        return
    checks.check(amq is not None and not alive(amq),
                 "the per-user broker %s was stopped: %s" % (amq, why))
    checks.check(broker() is None, "and its pidfile removed")


def brokersOf(statedirs):
    """Pids of mosquitto brokers started from one of statedirs."""
    found = []
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            with open("/proc/%s/cmdline" % entry, "rb") as handle:
                argv = handle.read().split(b"\0")
        except OSError:
            continue
        for base in statedirs:
            want = os.path.join(base, ".ECCE", "mosquitto.conf").encode()
            if want in argv:
                found.append(int(entry))
    return found


def connectedTo(port):
    """Pids with an established TCP connection to localhost:port."""
    out = subprocess.run(["ss", "-Htnp", "state", "established",
                          "( dport = :%d )" % port],
                         stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    return set(int(p) for p in re.findall(r"pid=(\d+)",
                                          out.stdout.decode()))


def run(script, env, *argv):
    return subprocess.run([os.path.join(install, "bin", script)] + list(argv),
                          env=env, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, timeout=180)


def stopOwnBroker(env):
    """Stop this state's per-user broker, as Quit and Stop Server would."""
    run("ecce-gateway-reap", env, "--stop")


# --- windows ---------------------------------------------------------------

def waitWindow(display, pattern, timeout=60, gone=False):
    deadline = time.time() + timeout
    while time.time() < deadline:
        match = [w for w in display.windows() if pattern in w[1]]
        if bool(match) != gone:
            return match[0] if match else True
        time.sleep(0.5)
    return None


def closeWindow(display, wid):
    """What a window manager's close button does: WM_DELETE_WINDOW."""
    conn = xlibdisplay.Display(display.name)
    window = conn.create_resource_object("window", int(wid, 16))
    protocols = conn.intern_atom("WM_PROTOCOLS")
    delete = conn.intern_atom("WM_DELETE_WINDOW")
    event = protocol.event.ClientMessage(
        window=window, client_type=protocols,
        data=(32, [delete, X.CurrentTime, 0, 0, 0]))
    window.send_event(event, event_mask=X.NoEventMask)
    conn.flush()
    conn.close()


def windowPid(display, wid):
    """The _NET_WM_PID GTK sets on a top-level window, or None."""
    try:
        conn = xlibdisplay.Display(display.name)
    except Exception:
        return None
    try:
        window = conn.create_resource_object("window", int(wid, 16))
        prop = window.get_full_property(conn.intern_atom("_NET_WM_PID"),
                                        X.AnyPropertyType)
        return int(prop.value[0]) if prop is not None and len(prop.value) \
            else None
    except Exception:
        return None
    finally:
        conn.close()


def pressReturn(display, wid):
    env = display.env()
    subprocess.run(["xdotool", "windowfocus", str(int(wid, 16))],
                   env=env, timeout=10, stderr=subprocess.DEVNULL)
    time.sleep(0.3)
    subprocess.run(["xdotool", "key", "Return"], env=env, timeout=10)


# Modal dialogs a user would answer on the way out: while one is up, wx
# ignores the frame's close.
ACCEPT = ("Quit ECCE",)


def quitVia(display, frame):
    """Close a frame and accept its 'Quit ECCE' confirmation, if any.

    Retried: without a window manager a dialog can be listed before it
    is viewable, and a focus request on it then fails silently.
    """
    time.sleep(3)          # nobody closes a window the instant it maps
    deadline = time.time() + 40
    lastClose = 0
    while time.time() < deadline:
        windows = display.windows()
        if frame[0] not in [w for w, _ in windows]:
            return True
        dialog = next((w for w in windows if w[1] in ACCEPT), None)
        if dialog:
            time.sleep(0.5)
            pressReturn(display, dialog[0])
        elif time.time() - lastClose > 8:
            closeWindow(display, frame[0])
            lastClose = time.time()
        time.sleep(1)
    say("    (%s did not close; windows: %s)"
        % (frame[1], [t for _, t in display.windows() if t]))
    for pid, exe in procs(display.name).items():
        try:
            with open("/proc/%d/wchan" % pid) as handle:
                wchan = handle.read()
            with open("/proc/%d/stat" % pid) as handle:
                st = handle.read().rsplit(")", 1)[1].split()[0]
        except OSError:
            continue
        say("    (  %d %s %s %s)" % (pid, os.path.basename(exe), st, wchan))
    return False


# --- one session -------------------------------------------------------

class Session(object):
    def __init__(self, display, log, argv=(), extra=None, pipe=False,
                 prefix=()):
        self.display = display
        self.extra = extra or {}
        self.log = open(log, "w")
        self._sid = None
        self.proc = subprocess.Popen(
            list(prefix) + [os.path.join(wrappers, "ecce")] + list(argv),
            env=self.env(),
            stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE if pipe else self.log,
            stderr=subprocess.STDOUT, start_new_session=True)

    def gateway(self):
        """Pid of the gateway this `ecce` started, or None."""
        for pid, exe in procs(self._sid or self.display.name).items():
            if (os.path.basename(exe).split(" ")[0] == "gateway"
                    and self.proc.pid in ancestry(pid)):
                return pid
        return None

    def sid(self, timeout=60):
        """The session id `ecce` made (#233), read from its gateway.

        `ecce` always makes a fresh one, so the id passed in by the
        display's environment is not it.
        """
        deadline = time.…25891 tokens truncated…hutil.rmtree(user, ignore_errors=True)
    os.makedirs(os.path.join(user, ".ECCE"))
    return user


def firstStartRun(checks, display, logdir, tag, extra, shot):
    """One `ecce` start; returns (session, frame) with the Organizer up."""
    if shot and os.path.exists(shot):
        os.unlink(shot)
    env = dict(extra)
    if shot:
        env["ECCE_FIRST_START_SHOT"] = shot
    session = Session(display, os.path.join(logdir, "first-%s.log" % tag), extra=env)
    return session, session.organizer()


def seedChoice(display, extra, answer):
    """A server chosen before the start, as an earlier version's window or
    `ecce-first-start --apply` leaves it; the plain start no longer asks (#767)."""
    r = subprocess.run([os.path.join(extra["ECCE_HOME"], "bin", "ecce-first-start"),
                        "--apply", answer], env=dict(display.env(), **extra),
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=90)
    if r.returncode:
        print("seedChoice %s failed: %s" % (answer, r.stdout.decode(errors="replace")))


def preselected(logdir, tag):
    """What the first-start window of start `tag` preselected, from its log."""
    try:
        text = open(os.path.join(logdir, "first-%s.log" % tag), errors="replace").read()
    except OSError:
        return None
    m = re.search(r"ecce-first-start: preselected (\w+)", text)
    return m.group(1) if m else None


def firstStartEnd(checks, display, session, frame):
    gw = session.gateway() or -1
    t0 = time.time()
    quitVia(display, frame)
    endsCleanly(checks, session, display.name, gw, t0)


def caseFirstLocal(checks, display, logdir):
    """#240: a fresh client answers "Store data on this computer", then is not asked."""
    home = clientOnlyHome("local")
    user = firstStartUser("local")
    pngdir = os.environ.get("ECCE_FIRST_START_PNGS", logdir)
    os.makedirs(pngdir, exist_ok=True)
    shot = os.path.join(pngdir, "first-start-welcome.png")
    extra = {"ECCE_REALUSERHOME": user, "ECCE_HOME": home,
             "ECCE_NO_FIRST_START": ""}
    session, frame = firstStartRun(checks, display, logdir, "local", extra, None)
    try:
        if not checks.check(frame, "the Organizer opened after the answer"):
            return
        checks.check("Welcome to ECCE" not in " ".join(t for _, t in display.windows()),
                     "no question was shown")
        checks.check(os.path.isdir(os.path.join(user, ".ECCE-local")),
                     "~/.ECCE-local was made")
        env = dict(display.env(), **extra)
        pref = run("ecce-localdata", env, "pref-state").stdout.decode().strip()
        checks.check(pref == "on", "the preference is on (%s)" % pref)
        checks.check(not os.path.exists(os.path.join(user, ".ECCE", "RemoteServer")),
                     "no server chosen")
        checks.check(not os.path.exists(os.path.join(user, ".ECCE", "dataserver")),
                     "no data server was started")
        orgs = named(display.name, "organizer")
        got = procEnv(orgs[0]).get("ECCE_LOCAL_DATA") if orgs else None
        checks.check(got == os.path.join(user, ".ECCE-local"),
                     "the Organizer works in the local data folder (%s)" % got)
        firstStartEnd(checks, display, session, frame)
    finally:
        session.kill()
    # The next start is local too.
    session, frame = firstStartRun(checks, display, logdir, "local2", dict(extra), None)
    try:
        checks.check(frame, "the second start opened the Organizer")
        orgs = named(display.name, "organizer")
        got = procEnv(orgs[0]).get("ECCE_LOCAL_DATA") if orgs else None
        checks.check(got == os.path.join(user, ".ECCE-local"),
                     "the second start is in local mode too")
        if frame:
            firstStartEnd(checks, display, session, frame)
    finally:
        session.kill()


def caseFirstServer(checks, display, logdir):
    """#240: "Connect to a server" with this run's data server, then Change Server."""
    serverEnv = display.env()
    stopOwnBroker(serverEnv)
    marker = os.path.join(statedir(), "mosquitto.server")
    mark = run("ecce-remote-setup", serverEnv, "--server")
    if not checks.check(mark.returncode == 0 and os.path.exists(marker),
                        "the server account marked"):
        return
    run("ecce-gateway-start", serverEnv)
    amq = broker()
    dport = fixture.dataserverPort()
    bport = int(os.environ["ECCE_BROKER_PORT"])
    if not checks.check(amq and alive(amq) and portOpen(bport),
                        "the server's broker answers on TCP port %d" % bport):
        return
    home = clientOnlyHome("server")
    user = firstStartUser("server")
    pngdir = os.environ.get("ECCE_FIRST_START_PNGS", logdir)
    os.makedirs(pngdir, exist_ok=True)
    shot = os.path.join(pngdir, "first-start-server.png")
    extra = {"ECCE_REALUSERHOME": user, "ECCE_HOME": home,
             "ECCE_NO_FIRST_START": ""}
    seedChoice(display, extra, "server:localhost:%d" % dport)
    accessLog = os.path.join(statedir(), "dataserver", "logs", "access_log")
    logStart = os.path.getsize(accessLog) if os.path.exists(accessLog) else 0
    session, frame = firstStartRun(checks, display, logdir, "server", extra, shot)
    try:
        if not checks.check(frame, "the Organizer opened after the server was typed"):
            return
        ds = os.path.join(user, ".ECCE", "RemoteServer", "DataServers")
        try:
            text = open(ds).read()
        except OSError:
            text = ""
        checks.check("http://localhost:%d/Ecce" % dport in text,
                     "~/.ECCE/RemoteServer/DataServers names the server")
        checks.check(waitWindow(display, " on localhost", 10),
                     "the Organizer names its server in the title")
        with open(accessLog, errors="replace") as f:
            f.seek(logStart)
            served = [l for l in f if "PROPFIND" in l and " 207 " in l]
        checks.check(served, "the server answered this client (%d PROPFIND 207)"
                     % len(served))
        checks.check(not os.path.exists(os.path.join(user, ".ECCE", "mosquitto.pid")),
                     "no broker of the client's own")
        gw = session.gateway()
        checks.check(gw in connectedTo(bport),
                     "the client's gateway is logged in to the server's broker")
        orgs = named(display.name, "organizer")
        env = procEnv(orgs[0]) if orgs else {}
        checks.check(env.get("ECCE_REMOTE_SERVER") and env.get("ECCE_REMOTE_DIR")
                     == os.path.join(user, ".ECCE", "RemoteServer"),
                     "the session is a -remote one using the user's own server file")
        firstStartEnd(checks, display, session, frame)
        checks.check(alive(amq) and portOpen(dport) and portOpen(bport),
                     "the server's services are still up")
    finally:
        session.kill()
    # The recorded server keeps working at the next start.
    session, frame = firstStartRun(checks, display, logdir, "server2", dict(extra), None)
    try:
        checks.check(frame, "the second start opened the Organizer")
        orgs = named(display.name, "organizer")
        env = procEnv(orgs[0]) if orgs else {}
        checks.check(env.get("ECCE_REMOTE_SERVER") == "1",
                     "the second start is a server session too")
        if frame:
            firstStartEnd(checks, display, session, frame)
    finally:
        session.kill()
    # Edit > Change Server...: the same window, switching to this computer.
    change = dict(display.env(), **extra)
    change["ECCE_FIRST_START_ANSWER"] = "local"
    shot2 = os.path.join(pngdir, "first-start-change.png")
    change["ECCE_FIRST_START_SHOT"] = shot2
    if os.path.exists(shot2):
        os.unlink(shot2)
    r = subprocess.run([os.path.join(home, "bin", "ecce-first-start"), "--change"],
                       env=change, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       timeout=90)
    checks.check(r.returncode == 0 and os.path.exists(shot2),
                 "Change Server drew its window and finished")
    checks.check(not os.path.exists(os.path.join(user, ".ECCE", "RemoteServer"))
                 and os.path.exists(os.path.join(user, ".ECCE", "RemoteServer.off")),
                 "changing to this computer set the server aside")
    pref = run("ecce-localdata", change, "pref-state").stdout.decode().strip()
    checks.check(pref == "on", "and turned local data on (%s)" % pref)
    try:
        os.unlink(marker)
    except OSError:
        pass
    stopOwnBroker(serverEnv)


def caseCreateAccount(checks, display, logdir):
    """#203: a fresh user's first login to this computer's own (per-user)
    data server, which has no accounts, offers to create one and logs in;
    the second start logs in with no offer; the third presses "Forgot
    password...", sets a new one and logs in with it."""
    stopOwnBroker(display.env())          # nothing answers on the broker port
    run("ecce-dataserver-stop", display.env())   # the user's own takes its port
    user = firstStartUser("create")
    extra = {"ECCE_REALUSERHOME": user, "ECCE_HOME": os.environ["ECCE_HOME"],
             "ECCE_NO_FIRST_START": "",
             "ECCE_TEST_AUTH_ANSWER": "login:newstud:Sup3rSecret"}
    seedChoice(display, extra, "server:localhost")
    users = os.path.join(user, ".ECCE", "dataserver", "users")

    def entries():
        try:
            return [l.split(":")[0] for l in open(users) if ":" in l]
        except OSError:
            return None

    try:
        for n, what in ((1, "first"), (2, "second")):
            if n == 2:
                extra["ECCE_FIRST_START_ANSWER"] = "continue"
            log = os.path.join(logdir, "create-account-%d.log" % n)
            session = Session(display, log, extra=dict(extra))
            try:
                frame = session.organizer()
                if not checks.check(frame, "%s start: the Organizer opened" % what):
                    return
                text = open(log, errors="replace").read()
                asked = "create-account asked" in text
                checks.check(asked == (n == 1),
                             "%s start: the offer was %smade" %
                             (what, "" if n == 1 else "not "))
                checks.check(entries() == ["newstud"],
                             "%s start: the account file holds newstud (%s)" %
                             (what, entries()))
                checks.check(os.path.isdir(os.path.join(
                    user, ".ECCE", "dataserver", "htdocs", "Ecce", "users",
                    "newstud")), "%s start: the account's folder exists" % what)
                checks.check("Authentication Failure" not in text and
                             "no account" not in text,
                             "%s start: no failure message" % what)
                firstStartEnd(checks, display, session, frame)
            finally:
                session.kill()

        extra["ECCE_TEST_AUTH_ANSWER"] = "reset:newstud:N3wSecret"
        log = os.path.join(logdir, "create-account-3.log")
        session = Session(display, log, extra=dict(extra))
        try:
            frame = session.organizer()
            checks.check(frame, "reset start: the Organizer opened")
            text = open(log, errors="replace").read()
            checks.check("reset offered" in text, "reset: offered on this "
                         "computer's own server")
            checks.check("new password asked" in text and
                         "password reset" in text,
                         "reset: the new password was asked and set")
            verify = subprocess.run(["htpasswd", "-vb", users, "newstud",
                                     "N3wSecret"], capture_output=True)
            checks.check(verify.returncode == 0,
                         "reset: the account file holds the new password")
            checks.check(entries() == ["newstud"],
                         "reset: still one account (%s)" % entries())
            if frame:
                firstStartEnd(checks, display, session, frame)
        finally:
            session.kill()
    finally:
        env = dict(display.env(), **extra)
        run("ecce-dataserver-stop", env)
        stopOwnBroker(env)
        run("ecce-dataserver-start", display.env())


def caseCreateAccountCentral(checks, display, logdir):
    """#203: against a central server (a broker answering) an unknown user
    gets no offer to create an account; the server's administrator does."""
    serverEnv = display.env()
    stopOwnBroker(serverEnv)
    mark = run("ecce-remote-setup", serverEnv, "--server")
    if not checks.check(mark.returncode == 0, "the server account marked"):
        return
    try:
        run("ecce-gateway-start", serverEnv)
        dport = fixture.dataserverPort()
        user = firstStartUser("create-central")
        extra = {"ECCE_REALUSERHOME": user, "ECCE_HOME": os.environ["ECCE_HOME"],
                 "ECCE_NO_FIRST_START": "",
                 "ECCE_TEST_AUTH_ANSWER": "login:nobodyhere:Whatever1",
                 "ECCE_TEST_DIALOG_CLOSE": "4"}
        seedChoice(display, extra, "server:localhost:%d" % dport)
        log = os.path.join(logdir, "create-account-central.log")
        session = Session(display, log, extra=extra)
        try:
            # The hook logs in as the unknown user over and over; give it time.
            time.sleep(30)
            text = open(log, errors="replace").read()
            checks.check("ECCE_TEST_AUTH_ANSWER: login nobodyhere" in text,
                         "the login window was answered with an unknown user")
            checks.check(not waitWindow(display, "Create account", 0),
                         "no Create account window")
            checks.check("create-account asked" not in text,
                         "no offer to create an account")
            checks.check("reset not offered" in text and
                         "reset offered" not in text,
                         "no Forgot password... on a central server")
            checks.check("ask your server administrator" in text.lower() and
                         "ecce-dataserver-adduser --passwd nobodyhere" in text,
                         "the refused login names the administrator's reset "
                         "command")
            checks.check(not os.path.exists(os.path.join(
                user, ".ECCE", "dataserver", "users")),
                "the client made no account file of its own")
        finally:
            session.kill()
    finally:
        stopOwnBroker(serverEnv)


def caseAuthUseLocal(checks, display, logdir):
    """The login window's "Use this computer instead": pressed through its
    test hook (ECCE_TEST_AUTH_ANSWER) when a client connects to this run's
    data server; the choice is made as Change Server makes it, the start
    goes on in local mode in a new session, as the next start does."""
    serverEnv = display.env()
    stopOwnBroker(serverEnv)
    marker = os.path.join(statedir(), "mosquitto.server")
    mark = run("ecce-remote-setup", serverEnv, "--server")
    if not checks.check(mark.returncode == 0 and os.path.exists(marker),
                        "the server account marked"):
        return
    try:
        run("ecce-gateway-start", serverEnv)
        dport = fixture.dataserverPort()
        home = clientOnlyHome("uselocal")
        user = firstStartUser("uselocal")
        pngdir = os.environ.get("ECCE_FIRST_START_PNGS", logdir)
        os.makedirs(pngdir, exist_ok=True)
        shot = os.path.join(pngdir, "login-use-this-computer.png")
        if os.path.exists(shot):
            os.unlink(shot)
        extra = {"ECCE_REALUSERHOME": user, "ECCE_HOME": home,
                 "ECCE_NO_FIRST_START": "",
                 "ECCE_TEST_AUTH_ANSWER": "uselocal:10",
                 "ECCE_TEST_DIALOG_CLOSE": "4"}
        seedChoice(display, extra, "server:localhost:%d" % dport)
        log = os.path.join(logdir, "auth-uselocal.log")
        session = Session(display, log, extra=extra)
        try:
            wid = None
            deadline = time.time() + 90
            while wid is None and time.time() < deadline:
                wid = next((w for w, t in display.windows()
                            if t == "ECCE Authentication"), None)
                time.sleep(0.5)
            if not checks.check(wid, "the login window opened"):
                return
            time.sleep(2)
            # The photo is for a reader; without ImageMagick the case still runs.
            if shutil.which("import"):
                subprocess.run(["import", "-display", display.name, "-window", wid,
                                shot], stdout=subprocess.DEVNULL,
                               stderr=subprocess.DEVNULL)
                checks.check(os.path.exists(shot), "the login window photographed (%s)" % shot)
            first = session.gateway()
            sid1 = session.sid(timeout=10)
            deadline = time.time() + 60
            while first and alive(first) and time.time() < deadline:
                time.sleep(0.5)
            checks.check(first and not alive(first),
                         "the first gateway ended after the switch")
            # The same `ecce` goes on in a new session, in local mode.
            session._sid = None
            frame = session.organizer()
            checks.check(frame, "the same start opened the Organizer")
            sid2 = session.sid(timeout=0)
            checks.check(sid2 and sid2 != sid1,
                         "in a session of its own (%s, was %s)" % (sid2, sid1))
            orgs = named(sid2 or display.name, "organizer")
            got = procEnv(orgs[0]).get("ECCE_LOCAL_DATA") if orgs else None
            checks.check(got == os.path.join(user, ".ECCE-local"),
                         "the Organizer works on this computer (%s)" % got)
            text = open(log, errors="replace").read()
            checks.check("ECCE_TEST_AUTH_ANSWER: uselocal" in text,
                         "the button was pressed")
            checks.check("ecce-first-start: preselected" not in text,
                         "no question was asked after the switch")
            checks.check("From the next start" not in text and
                         "Authentication Failure" not in text and
                         "ended by SIG" not in text,
                         "no message, no error")
            if frame:
                firstStartEnd(checks, display, session, frame)
        finally:
            session.kill()
        checks.check(os.path.isdir(os.path.join(user, ".ECCE-local")),
                     "~/.ECCE-local was made")
        env = dict(display.env(), **extra)
        pref = run("ecce-localdata", env, "pref-state").stdout.decode().strip()
        checks.check(pref == "on", "the preference is on (%s)" % pref)
        checks.check(not os.path.exists(os.path.join(user, ".ECCE", "RemoteServer"))
                     and os.path.exists(os.path.join(user, ".ECCE", "RemoteServer.off")),
                     "the server was set aside")
        try:
            answer = open(os.path.join(user, ".ECCE", "first-start-answer")).read().strip()
        except OSError:
            answer = ""
        checks.check(answer == "local", "the answer is recorded (%s)" % answer)
        # The next start: this computer preselected, no login, local mode.
        again = {"ECCE_REALUSERHOME": user, "ECCE_HOME": home,
                 "ECCE_NO_FIRST_START": ""}
        session, frame = firstStartRun(checks, display, logdir, "uselocal2", again, None)
        try:
            checks.check(frame, "the next start opened the Organizer")
            orgs = named(display.name, "organizer")
            got = procEnv(orgs[0]).get("ECCE_LOCAL_DATA") if orgs else None
            checks.check(got == os.path.join(user, ".ECCE-local"),
                         "the next start works on this computer (%s)" % got)
            if frame:
                firstStartEnd(checks, display, session, frame)
        finally:
            session.kill()
    finally:
        try:
            os.unlink(marker)
        except OSError:
            pass
        stopOwnBroker(serverEnv)


CASES = {"first-local": caseFirstLocal, "first-server": caseFirstServer,
         "auth-uselocal": caseAuthUseLocal,
         "create-account": caseCreateAccount,
         "create-account-central": caseCreateAccountCentral,
         "local": caseLocal, "local-usesym": caseLocalUseSymmetry, "local-pref": caseLocalPref, "local-save": caseLocalSave, "bug": caseBug, "window": caseWindow, "stop": caseStop, "remote": caseRemote,
         "remote-down": caseRemoteDown, "remote-refused": caseRemoteRefused,
         "quit-stop": caseQuitStop,
         "displays": caseDisplays, "same-display": caseSameDisplay,
         "display-changes": caseDisplayChanges, "join": caseJoin,
         "shared": caseShared,
         "markers": caseMarkers,
         "organizer": caseOrganizer, "builder": caseBuilder,
         "jobstore": caseJobstore,
         "two-sessions": caseTwoSessionsStop,
         "two-sessions-server": caseTwoSessionsStopServer,
         "two-sessions-shared": caseTwoSessionsStopShared,
         "services-killed": caseServicesKilled}


def main():
    #  local-usesym closes no window, so it runs without python3-xlib.
    if X is None and set(args.cases) - {"local-usesym"}:
        say("SKIP: python3-xlib is needed to close a window as a WM would")
        return 0
    settings = isolate.apply(apps.INSTALL, state)
    say(isolate.describe(settings))
    note = isolate.killLeftovers(state)
    if note:
        say("  " + note)
    logdir = os.path.join(state, "logs")
    os.makedirs(logdir, exist_ok=True)
    checks = Checks()
    try:
        display = xdisplay.Display().__enter__()
    except xdisplay.DisplayUnavailable as exc:
        say("SKIP: %s" % exc)
        return 0
    try:
        for name in args.cases:
            say("%s:" % name)
            if not checks.check(clearDisplay(display.name),
                                "nothing of an earlier case left on %s"
                                % display.name):
                continue
            #  Cases share one broker and data server, as sessions do;
            #  the stop case takes both down, the next session restarts
            #  the broker and this restarts the data server.
            if name in ("local", "local-save", "local-pref", "first-local", "local-usesym"):   # no data server
                subprocess.run([os.path.join(install, "bin",
                                             "ecce-dataserver-stop")],
                               env=display.env(), stdout=subprocess.DEVNULL,
                               stderr=subprocess.STDOUT, timeout=120)
                CASES[name](checks, display, logdir)
                continue
            subprocess.run([os.path.join(install, "bin",
                                         "ecce-dataserver-start")],
                           env=display.env(), stdout=subprocess.DEVNULL,
                           stderr=subprocess.STDOUT, timeout=120)
            fixture.ensureRealUserAccount()
            CASES[name](checks, display, logdir)
        checks.check(clearDisplay(display.name),
                     "nothing of the last case left on %s" % display.name)
    finally:
        apps.stopServices(display)
        display.__exit__(None, None, None)
    deadline = time.time() + 30
    while ownBrokers() and time.time() < deadline:
        time.sleep(0.5)
    checks.check(broker() is None and not ownBrokers() and not portOpen(
                     int(os.environ["ECCE_BROKER_PORT"])),
                 "the run's brokers are stopped at the end")
    say("%d failure(s); logs in %s" % (len(checks.failed), logdir))
    return 1 if checks.failed else 0


if __name__ == "__main__":
    sys.exit(main())
