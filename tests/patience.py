"""Time limits for tests on a machine that is busy with something else.

A limit in a test only says "this hangs".  How long a step may take depends on
who else uses the processors and the disk, so a limit is stretched by how busy
the machine is, and by nothing on an idle machine.

    patience.install()      every subprocess limit of 5 s and more stretches
    patience.limit(60)      60 s, stretched as the machine is now
    patience.waitFor(f, 60) the first true value of f(), or its last value

Never use these for a time that is itself under test.
ECCE_TEST_PATIENCE=N sets the smallest factor by hand.
"""

import os
import subprocess
import sys
import time

MOST = 12.0          # a hang must still end
SHORTEST = 5         # below this a caller means "give it a moment"


def _stalled(what):
    """Share of the last 10 s and 60 s in which all work waited for `what`."""
    try:
        with open("/proc/pressure/" + what) as f:
            for line in f:
                if line.startswith("full"):
                    word = dict(w.split("=") for w in line.split()[1:])
                    return max(float(word["avg10"]), float(word["avg60"])) / 100
    except (OSError, ValueError, KeyError):
        pass
    return 0.0


def factor():
    """1 on an idle machine; larger when processors or disk are shared."""
    try:
        busy = os.getloadavg()[0] / (os.cpu_count() or 1)
    except (OSError, AttributeError):
        busy = 1.0
    stalled = min(0.95, max(_stalled("io"), _stalled("memory")))
    try:
        least = float(os.environ.get("ECCE_TEST_PATIENCE") or 1)
    except ValueError:
        least = 1.0
    return min(MOST, max(1.0, least, busy / (1 - stalled) if busy > 1
                         else 1 / (1 - stalled)))


def limit(seconds):
    return seconds * factor()


def waitFor(what, seconds, every=0.2):
    """Ask `what` until it is true; the limit grows if the machine gets busy."""
    start, most = time.monotonic(), limit(seconds)
    while True:
        value = what()
        if value:
            return value
        most = max(most, limit(seconds))
        if time.monotonic() - start >= most:
            return value
        time.sleep(every)


def _stretched(original, clears_input):
    def call(self, *args, **kw):
        names = ("input", "timeout") if clears_input else ("timeout",)
        kw.update(zip(names, args))
        seconds = kw.get("timeout")
        if seconds is None or seconds < SHORTEST:
            return original(self, **kw)
        start, most = time.monotonic(), seconds
        while True:
            try:
                result = original(self, **kw)
            except subprocess.TimeoutExpired as late:
                #  Asked again here: the machine may have become busy meanwhile.
                most = max(most, limit(seconds))
                left = most - (time.monotonic() - start)
                if left <= 0.01:
                    late.timeout = round(most, 1)
                    raise
                kw["timeout"] = left
                if clears_input:
                    kw["input"] = None      # already on its way
                continue
            took = time.monotonic() - start
            if took > seconds:
                sys.stderr.write("patience: %.0f s instead of the usual limit of "
                                 "%g s (busy machine)\n" % (took, seconds))
            return result
    call.patience = True
    return call


def install():
    """Stretch the limits of subprocess.run, check_output, wait, communicate."""
    if not getattr(subprocess.Popen.wait, "patience", False):
        subprocess.Popen.wait = _stretched(subprocess.Popen.wait, False)
        subprocess.Popen.communicate = _stretched(subprocess.Popen.communicate, True)
