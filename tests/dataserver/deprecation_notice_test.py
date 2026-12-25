#!/usr/bin/env python3
"""The per-user data server's deprecation notice (#1455, #1465).

ecce-dataserver-notice (run by ecce-dataserver-start with the server's
listen setting and TLS) warns on every start of a per-user data server and
leaves the Gateway a notice once.  A central server's account (mosquitto
mark, an 8.x activemq mark, listening beyond loopback, TLS) and a
shared-broker install get neither.  Eight starts at once write one whole
notice.  ecce-dataserver-start must call it after the prerequisites.
"""
import os
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
DS = os.path.join(HERE, "..", "..", "packaging", "dataserver")
NOTICE = os.path.join(DS, "ecce-dataserver-notice")
failures = []


def check(ok, what, detail=""):
    print(("ok    " if ok else "FAIL  ") + what + ("" if ok else "  " + str(detail)))
    if not ok:
        failures.append(what)


def run(home, listen="loopback", tls="0", ecce_home=None, **extra):
    env = {k: v for k, v in os.environ.items() if k != "ECCE_NO_DATASERVER_NOTICE"}
    env.update({"ECCE_REALUSERHOME": home, "HOME": home,
                "ECCE_HOME": ecce_home or os.path.join(home, "no-install")}, **extra)
    r = subprocess.run(["bash", NOTICE, listen, tls], env=env, capture_output=True, text=True)
    return r.returncode, r.stderr


def notice(h):
    return os.path.join(h, ".ECCE", "dataserver-notice")


def account(root, name, *marks):
    h = os.path.join(root, name)
    os.makedirs(os.path.join(h, ".ECCE"))
    for m in marks:
        os.makedirs(os.path.dirname(os.path.join(h, ".ECCE", m)), exist_ok=True)
        open(os.path.join(h, ".ECCE", m), "w").close()
    return h


def main():
    root = tempfile.mkdtemp(prefix="ecce-dsnotice-")
    try:
        user = account(root, "user")
        rc, err = run(user)
        check(rc == 0 and "per-user data server is deprecated" in err,
              "a per-user start logs the deprecation and goes on", (rc, err))
        check(os.path.exists(notice(user)) and "9.9" in open(notice(user)).read(),
              "the first start leaves the notice for the Gateway")
        os.unlink(notice(user))   # what the Gateway does when it has shown it
        rc, err = run(user)
        check("deprecated" in err and not os.path.exists(notice(user)),
              "every start logs it, the notice comes once")

        for name, marks, kw in (
                ("central", ["mosquitto.server"], {}),
                ("central-8x", ["activemq/server"], {}),
                ("listens-on-all", [], {"listen": "all"}),
                ("tls", [], {"tls": "1"})):
            h = account(root, name, *marks)
            rc, err = run(h, **kw)
            check(rc == 0 and "deprecated" not in err and not os.path.exists(notice(h)),
                  "no notice for a central server: " + name, (rc, err))
        site = os.path.join(root, "install")
        os.makedirs(os.path.join(site, "siteconfig"))
        open(os.path.join(site, "siteconfig", "SharedBroker"), "w").write("localhost:8088\n")
        h = account(root, "shared-broker")
        rc, err = run(h, ecce_home=site)
        check(rc == 0 and "deprecated" not in err and not os.path.exists(notice(h)),
              "no notice on a shared-broker install", (rc, err))

        quiet = account(root, "quiet")
        rc, err = run(quiet, ECCE_NO_DATASERVER_NOTICE="1")
        check(rc == 0 and "deprecated" in err and not os.listdir(os.path.join(quiet, ".ECCE")),
              "ECCE_NO_DATASERVER_NOTICE keeps the log line, leaves no file")

        race = account(root, "race")
        with ThreadPoolExecutor(8) as pool:
            list(pool.map(lambda _: run(race), range(8)))
        files = sorted(os.listdir(os.path.join(race, ".ECCE")))
        check(files == ["dataserver-notice", "dataserver-notice-shown"]
              and open(notice(race)).read().count("9.9") == 1,
              "eight starts at once write one whole notice", files)

        start = open(os.path.join(DS, "ecce-dataserver-start")).read()
        call = start.find("ecce-dataserver-notice")
        check(call > start.find("mod_dav.so") > 0 and call < start.find("if port_open"),
              "ecce-dataserver-start warns after its prerequisites, before 'already running'")
    finally:
        shutil.rmtree(root, ignore_errors=True)
    print("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
