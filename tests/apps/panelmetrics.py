"""Start the Builder and wait for its ECCE_PANEL_METRICS file.

The file is written 12 s after the calculation's property panels exist, and a
first start on a busy machine (software OpenGL, cold disk) can take longer than
any fixed settle time (#1097).  How long it took is printed for every start.
If the file does not come, what the Builder was doing is printed before it is
stopped: its stacks, or without gdb its state and processor time.
"""
import os
import shutil
import subprocess
import time

import apps

TIMEOUT = 180
AFTER = 3        # kept running after the file, to catch a late crash


def complete(path):
    try:
        with open(path) as handle:
            return any(line.startswith("client ") for line in handle)   # its last line
    except OSError:
        return False


def processes(path):
    """Pids of the programs started with this metrics file, not the wrapper."""
    wanted = ("ECCE_PANEL_METRICS=" + path).encode()
    found = []
    for pid in filter(str.isdigit, os.listdir("/proc")):
        try:
            with open("/proc/%s/environ" % pid, "rb") as handle:
                if wanted not in handle.read().split(b"\0"):
                    continue
            if os.path.basename(os.readlink("/proc/%s/exe" % pid)) == "builder":
                found.append(pid)
        except OSError:
            pass
    return found


def describe(path):
    out = ["load %s" % " ".join("%.1f" % v for v in os.getloadavg())]
    for pid in processes(path):
        with open("/proc/%s/stat" % pid) as handle:
            f = handle.read().rsplit(")", 1)[1].split()
        try:
            with open("/proc/%s/wchan" % pid) as handle:
                where = handle.read()
        except OSError:
            where = "?"
        out.append("builder %s: state %s, waits in %s, %.1f s of processor time"
                   % (pid, f[0], where or "0", (int(f[11]) + int(f[12])) / float(os.sysconf("SC_CLK_TCK"))))
        tool = (["gdb", "-p", pid, "-batch", "-ex", "thread apply all bt 40"] if shutil.which("gdb")
                else ["eu-stack", "-p", pid] if shutil.which("eu-stack") else None)
        if tool:
            try:
                r = subprocess.run(tool, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                   stderr=subprocess.STDOUT, timeout=120)
                out.append(r.stdout.decode("utf-8", "replace")[-12000:])
            except (OSError, subprocess.TimeoutExpired) as why:
                out.append("no stack: %s" % why)
    if len(out) == 1:
        out.append("no builder process is running")
    return "\n".join(out)


def run(display, label, args, metrics, env, windowTimeout=60):
    """apps.run() of the Builder, ending once `metrics` is complete."""
    start, took = time.time(), []

    def ready():
        if complete(metrics) and not took:
            took.append(time.time() - start)
        return bool(took) and time.time() - start - took[0] >= AFTER

    def inspect(_display):
        if not took:
            print("      %s: no metrics file after %d s\n%s" % (label, TIMEOUT, describe(metrics)), flush=True)

    result = apps.run(display, "builder", args=args, windowTimeout=windowTimeout, settle=TIMEOUT,
                      env=dict(env, ECCE_PANEL_METRICS=metrics), ready=ready, inspect=inspect)
    print("      %s: window after %s s, metrics after %s" % (
        label, result.secondsToWindow, "%.1f s" % took[0] if took else "never"), flush=True)
    return result
