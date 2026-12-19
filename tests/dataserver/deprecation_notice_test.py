#!/usr/bin/env python3
"""The per-user data server's deprecation notice (#1455).

ecce-dataserver-start warns on every start of a per-user data server and
leaves the Gateway a notice to show once; a central server's account
(~/.ECCE/mosquitto.server) gets neither. The start itself goes on: here it
stops only at the missing seed data of an empty ECCE_HOME.
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
START = os.path.join(HERE, "..", "..", "packaging", "dataserver", "ecce-dataserver-start")
failures = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok:
        failures.append(what)


def start(home, **extra):
    env = {k: v for k, v in os.environ.items() if k != "ECCE_NO_DATASERVER_NOTICE"}
    env.update({"ECCE_REALUSERHOME": home, "HOME": home,
                "ECCE_HOME": os.path.join(home, "no-install")}, **extra)
    r = subprocess.run(["bash", START], env=env, capture_output=True, text=True)
    return r.stderr


def main():
    root = tempfile.mkdtemp(prefix="ecce-dsnotice-")
    notice = lambda h: os.path.join(h, ".ECCE", "dataserver-notice")
    shown = lambda h: os.path.join(h, ".ECCE", "dataserver-notice-shown")

    user = os.path.join(root, "user")
    os.makedirs(user)
    err = start(user)
    check("per-user data server is deprecated" in err, "a per-user start logs the deprecation")
    check(os.path.exists(notice(user)) and "9.8" in open(notice(user)).read(),
          "the first start leaves the notice for the Gateway")
    check("no seed data" in err, "the start goes on after the warning")
    if os.path.exists(notice(user)):
        os.unlink(notice(user))   # what the Gateway does when it has shown it
    err = start(user)
    check("deprecated" in err, "every start logs it")
    check(not os.path.exists(notice(user)), "the notice is shown only once")

    central = os.path.join(root, "central")
    os.makedirs(os.path.join(central, ".ECCE"))
    open(os.path.join(central, ".ECCE", "mosquitto.server"), "w").close()
    err = start(central)
    check("deprecated" not in err and not os.path.exists(notice(central)),
          "a central server's account gets no notice")

    quiet = os.path.join(root, "quiet")
    os.makedirs(quiet)
    err = start(quiet, ECCE_NO_DATASERVER_NOTICE="1")
    check("deprecated" in err and not os.path.exists(notice(quiet))
          and not os.path.exists(shown(quiet)),
          "ECCE_NO_DATASERVER_NOTICE keeps the log line, leaves no notice")

    subprocess.run(["rm", "-rf", root])
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
