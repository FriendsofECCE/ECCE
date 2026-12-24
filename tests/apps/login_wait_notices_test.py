#!/usr/bin/env python3
"""Notices that arrive while the Organizer waits for a machine that never
answers (#780).

UNFINISHED: only the helpers are here, the scenarios are not written. It skips.

    tests/apps/login_wait_notices_test.py [fetch|remote|quit|queued ...]

A job runs on a machine whose login gives no answer. During the wait of
ecce-fetch or ecce-remote the calculation is removed by another program (its
notice comes over the session's broker), or the session ends. "queued": a removal notice came just before the wait of Check Job on
Machine and was applied inside it.

Same installed tree and isolation as run_tests.py (ECCE_TEST_HOME). Exit 77
(skip) without an install, Xvfb or the mosquitto clients.
ECCE_TEST_SSH_TARGET=refused|blackhole takes a closed port or an address that
drops packets instead of the silent listener.
"""
import glob
import os
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import checks     # noqa: E402
import isolate    # noqa: E402
import organizer_stalls_test as stalls  # noqa: E402
import xdisplay   # noqa: E402

SKIP = 77
TARGET = os.environ.get("ECCE_TEST_SSH_TARGET", "silent")
SCENARIOS = ("fetch", "remote", "quit", "queued")
check = None     # checks.Checks(n, ...) once the scenarios exist


def target(work):
    """An ssh that reaches only the unanswering address; (listener, dir)."""
    listener = socket.socket()
    listener.bind(("127.0.0.1", 0))
    host, port = "127.0.0.1", listener.getsockname()[1]
    if TARGET == "blackhole":
        host, port = "192.0.2.1", 22
    elif TARGET != "refused":
        listener.listen(16)     # the kernel accepts; nobody writes a banner
    bindir = os.path.join(work, "sshbin")
    os.makedirs(bindir)
    config = os.path.join(work, "ssh_config")
    with open(config, "w") as h:
        h.write("Host *\n  HostName %s\n  Port %d\n  IdentityFile none\n"
                "  UserKnownHostsFile %s/known_hosts\n"
                "  StrictHostKeyChecking yes\n" % (host, port, work))
    with open(os.path.join(bindir, "ssh"), "w") as h:
        h.write('#!/bin/sh\ncase " $* " in *" -N "*) echo login >>"%s/logins";; esac\n'
                'exec /usr/bin/ssh -F "%s" "$@"\n' % (work, config))
    os.chmod(os.path.join(bindir, "ssh"), 0o755)
    return listener, bindir


def brokerArgs(state):
    """mosquitto_pub's arguments for the session's broker."""
    for path in glob.glob(os.path.join(state, ".ECCE", "**", "*"), recursive=True):
        if not os.path.isfile(path) or os.path.getsize(path) > 4096:
            continue
        values = dict(l.strip().split("=", 1) for l in open(path, errors="replace")
                      if "=" in l and not l.startswith("#"))
        if values.get("socket"):
            return ["--unix", values["socket"]]
        if values.get("port") and values.get("password"):
            return ["-h", values.get("host", "127.0.0.1"), "-p", values["port"],
                    "-u", values["user"], "-P", values["password"]]
    return None


def logins(work):
    path = os.path.join(work, "logins")
    return len(open(path).read().splitlines()) if os.path.exists(path) else 0


if __name__ == "__main__":
    print("SKIP: the scenarios are not written yet")
    sys.exit(SKIP)
