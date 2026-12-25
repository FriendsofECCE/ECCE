#!/usr/bin/env python3
"""The tests' X servers must outlive their last window (#474).

An X server restarts when its last client leaves, and refuses a program that
connects just then; -noreset stops that.  The refusal is chance, the restart
is not: a restarted server has forgotten the names (atoms) clients gave it.
Checks the dialog suite's own server that way, and that every line in the
source tree that starts an X server passes -noreset.

  display_reset_test.py          the checks; no wx, no build, a few seconds
  display_reset_test.py --loop   counts refused connections with and without

Exit 77 (skip) without Xvfb, after the source check.
"""
import os
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import harness    # noqa: E402

STARTS = re.compile(r"""\[\s*["'](Xvfb|xvfb-run)["']\s*,"""
                    r"""|\bXvfb\s+["']?:[\d$]\w*["']?\s+-|\bxvfb-run\s+-[as]\b"""
                    r"""|\$\{XVFB_RUN\w*\}\s+-""")
SOURCES = (".py", ".sh", ".yml", ".txt", ".cmake")


def startersWithoutNoreset():
    found, bad = 0, []
    paths = [os.path.join(ROOT, "CMakeLists.txt")]
    for top in ("tests", "tools", "packaging", "cmake", ".github"):
        for folder, _, names in os.walk(os.path.join(ROOT, top)):
            paths += [os.path.join(folder, n) for n in names
                      if n.endswith(SOURCES)]
    for path in paths:
        if os.path.abspath(path) == os.path.abspath(__file__):
            continue
        with open(path, encoding="utf-8", errors="replace") as handle:
            lines = handle.read().split("\n")
        for i, line in enumerate(lines):
            if line.lstrip().startswith("#") or not STARTS.search(line):
                continue
            found += 1
            if "-noreset" not in " ".join(lines[i:i + 3]):
                bad.append("%s:%d" % (os.path.relpath(path, ROOT), i + 1))
    return found, bad


def connect(number):
    """A bare X11 connection, or None when the server refuses it."""
    link = socket.socket(socket.AF_UNIX)
    link.settimeout(10)
    try:
        link.connect("/tmp/.X11-unix/X%d" % number)
        link.sendall(struct.pack("<BxHHHHxx", ord("l"), 11, 0, 0, 0))
        head = _read(link, 8)
        if head[0] == 1:
            _read(link, 4 * struct.unpack("<H", head[6:8])[0])
            return link
    except OSError:
        pass
    link.close()
    return None


def _read(link, size):
    data = b""
    while len(data) < size:
        part = link.recv(size - len(data))
        if not part:
            raise OSError("connection closed")
        data += part
    return data


def atom(link, name, create):
    pad = (4 - len(name) % 4) % 4
    link.sendall(struct.pack("<BBHHxx", 16, 0 if create else 1,
                             2 + (len(name) + pad) // 4, len(name))
                 + name + b"\0" * pad)
    return struct.unpack("<I", _read(link, 32)[8:12])[0]


def restarts(number):
    """Whether the server starts afresh once its only client has left."""
    link = connect(number)
    if link is None or not atom(link, b"ECCE_STILL_HERE", True):
        raise RuntimeError("no connection to display :%d" % number)
    link.close()
    deadline = time.time() + 20
    time.sleep(1)       # the restart follows the disconnection at once
    while time.time() < deadline:
        link = connect(number)
        if link is not None:
            known = atom(link, b"ECCE_STILL_HERE", False)
            link.close()
            return not known
        time.sleep(0.2)
    return True


def freeNumber():
    for number in range(100, 1000):
        if not (os.path.exists("/tmp/.X11-unix/X%d" % number)
                or os.path.exists("/tmp/.X%d-lock" % number)):
            return number
    raise RuntimeError("no free X display number")


class Server(object):
    def __init__(self, *options):
        self.options = options

    def __enter__(self):
        self.number = freeNumber()
        self.proc = subprocess.Popen(
            ["Xvfb", ":%d" % self.number] + list(self.options)     # -noreset
            + ["-displayfd", "1", "-nolisten", "tcp"],
            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        if not self.proc.stdout.readline().strip():
            self.proc.wait()
            raise RuntimeError("Xvfb did not start")
        return self.number

    def __exit__(self, *exc):
        self.proc.terminate()
        self.proc.wait()
        self.proc.stdout.close()


def harnessRestarts():
    """The dialog suite's server; a stand-in Xvfb on PATH gives it a display
    number well away from a desktop's."""
    real = shutil.which("Xvfb")
    path = os.environ["PATH"]
    with tempfile.TemporaryDirectory() as folder:
        fake = os.path.join(folder, "Xvfb")
        number = freeNumber()
        with open(fake, "w") as handle:
            handle.write('#!/bin/sh\nexec "%s" :%d "$@"\n' % (real, number))
        os.chmod(fake, 0o755)
        os.environ["PATH"] = folder + os.pathsep + path
        display = harness.Display()
        try:
            display._startXvfb()
            if display.env.get("DISPLAY") != ":%d" % number:
                raise RuntimeError("the harness started no Xvfb of its own")
            return restarts(number)
        finally:
            os.environ["PATH"] = path
            display.__exit__(None, None, None)
            if display._proc is not None:
                display._proc.stdout.close()


def loop(count=500):
    for options in ((), ("-noreset",)):
        with Server(*options) as number:
            refused = 0
            for _ in range(count):
                link = connect(number)
                if link is None:
                    refused += 1
                else:
                    link.close()
        print("%-9s %d of %d connections refused"
              % (" ".join(options) or "default", refused, count))


def main():
    if "--loop" in sys.argv[1:]:
        loop()
        return 0
    failed = 0

    def check(name, good, why=""):
        nonlocal failed
        failed += not good
        print("%s  %s%s" % ("ok  " if good else "FAIL", name,
                            "" if good else ": " + why))

    found, bad = startersWithoutNoreset()
    check("the source check finds the servers", found >= 10, "only %d" % found)
    check("every X server the tree starts passes -noreset", not bad,
          ", ".join(bad))
    if not shutil.which("Xvfb"):
        print("skip: the rest needs Xvfb")
        return 1 if failed else 77
    with Server() as number:
        check("a plain server restarts (the check can see it)",
              restarts(number), "it did not; the next check proves nothing")
    check("the dialog suite's server does not restart", not harnessRestarts(),
          "it forgot its clients when the last one left")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
