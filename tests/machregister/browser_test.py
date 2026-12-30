#!/usr/bin/env python3
"""
The Machine Browser's "Machine settings..." button (#234).

    browser_test.py --build <build dir> [--png <file>]

The browser's ECCE_MACHBROWSER_SHOT hook selects the first machine, clicks the
button, saves the window to a PNG and exits; with the hook set the browser
neither subscribes nor publishes, and the button prints the request it would
send to the gateway.  Checks that the button is enabled with a machine
selected and asks for Register Machines on that machine.
SKIPs (77) without Xvfb or the binary.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gui_test as g   # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", required=True)
    ap.add_argument("--png")
    a = ap.parse_args()
    build = os.path.abspath(a.build)
    if not os.access(os.path.join(build, "machbrowser"), os.X_OK):
        print("SKIP  no machbrowser in " + build)
        return 77
    try:
        from xdisplay import Display
        disp = Display()
        disp.__enter__()
    except Exception as exc:
        print("SKIP  " + str(exc))
        return 77
    tmp = tempfile.mkdtemp(prefix="ecce-machbrowser-")
    try:
        e = g.Env(tmp, "browser")
        png = os.path.abspath(a.png) if a.png else os.path.join(tmp, "b.png")
        env = e.env(disp)
        env.pop("ECCE_MACHREG_SCRIPT", None)
        env["ECCE_REALUSER"] = "eccetest"
        env["ECCE_MACHBROWSER_SHOT"] = png
        p = subprocess.run([os.path.join(build, "machbrowser")], env=env,
                           cwd=e.root, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True, timeout=120)
        m = re.search(r"\[MACHBROWSER\] request: appname=MachineRegister "
                      r"initmachine=(\S+)", p.stdout)
        g.check(m is not None,
                "the button asks for Register Machines on the selected "
                "machine" + ("" if m else "\n" + p.stdout[-1500:]))
        g.check("FAIL" not in p.stdout, "the button is enabled")
        g.check(os.path.isfile(png) and os.path.getsize(png) > 2000,
                "the window was photographed")
        #  The Allocation query (#494): the queue manager's command, none for
        #  a machine without one, and the machine's own CONFIG key over both.
        def alloc(machine):
            env["ECCE_MACHBROWSER_MACHINE"] = machine
            q = subprocess.run([os.path.join(build, "machbrowser")], env=env,
                               cwd=e.root, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True, timeout=120)
            m = re.search(r"\[MACHBROWSER\] allocation: enabled=(\d) "
                          r"command=(.*)", q.stdout)
            return (m.group(1), m.group(2)) if m else (None, q.stdout[-800:])
        g.check(alloc("cluster")[1] == "sshare -l -U -u $USER",
                "a Slurm machine defaults to sshare: %r" % (alloc("cluster"),))
        g.check(alloc("mine")[1] == "" and alloc("mine")[0] == "0",
                "a machine without a command has the mode greyed out: %r"
                % (alloc("mine"),))
        with open(os.path.join(e.ue, "CONFIG.cluster"), "w") as f:
            f.write("allocationCommand: projinfo\n")
        g.check(alloc("cluster")[1] == "projinfo",
                "the machine's allocationCommand replaces the default: %r"
                % (alloc("cluster"),))

        #  #1491: the mark says that a login worked, not that settings are
        #  stored.
        def login(machine):
            env["ECCE_MACHBROWSER_MACHINE"] = machine
            q = subprocess.run([os.path.join(build, "machbrowser")], env=env,
                               cwd=e.root, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True, timeout=120)
            m = re.search(r"\[MACHBROWSER\] login: mark=(\d) text=(.*)", q.stdout)
            return (m.group(1), m.group(2)) if m else (None, q.stdout[-400:])

        logins = os.path.join(e.ue, "logins")
        with open(os.path.join(e.ue, "MyMachines"), "a") as f:
            f.write("farhost\tfar.invalid\tGeneric\tUnspecified\tUnspecified"
                    "\t4:1\tssh\t:ORCA\tUN:RD:SD\n")
        host = "far.invalid"
        with open(os.path.join(e.ue, "MachPrefs"), "w") as f:
            f.write("farhost: tester|ssh|||/tmp|/tmp|1|1|0|0|0|0\n")
        os.makedirs(logins, exist_ok=True)
        open(os.path.join(logins, "started"), "w").close()

        def record(text):
            for u in ("tester", "eccetest"):
                with open(os.path.join(logins, "%s@%s" % (u, host.lower())), "w") as f:
                    f.write(text)
        got = login("farhost")
        g.check(got == ("0", "Settings saved, not tested yet"),
                "settings without a login: no mark (%r)" % (got,))
        record("worked\n1766570000\n1766570000\n\n")
        got = login("farhost")
        g.check(got[0] == "1" and got[1].startswith("Login worked (2025-12-24"),
                "a login that worked: mark and date (%r)" % (got,))
        record("failed\n1766570000\n0\nPermission denied\n")
        got = login("farhost")
        g.check(got[0] == "0" and got[1].startswith("Last login failed (")
                and got[1].endswith("Permission denied"),
                "a failed one: no mark, the reason (%r)" % (got,))
        shutil.rmtree(logins)
        got = login("farhost")
        g.check(got[0] == "0" and "no login recorded yet" in got[1],
                "machines set up before the record was kept say so (%r)" % (got,))

        #  #1511: this computer needs no login, so nothing is "not set up"
        #  and there is no remote access to set up.
        env["ECCE_MACHBROWSER_MACHINE"] = "localhost"
        q = subprocess.run([os.path.join(build, "machbrowser")], env=env,
                           cwd=e.root, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True, timeout=120)
        m = re.search(r"\[MACHBROWSER\] login: mark=(\d) text=(.*)", q.stdout)
        got = (m.group(1), m.group(2)) if m else (None, q.stdout[-400:])
        g.check(got == ("1", "This computer: no login needed"),
                "localhost says it needs no login (%r)" % (got,))
        m = re.search(r"\[MACHBROWSER\] access: label=(.*) configure=(\d) "
                      r"query=(\d)", q.stdout)
        got = m.groups() if m else (None, q.stdout[-400:])
        g.check(m is not None and "Not Setup" not in got[0],
                "localhost is not shown as not set up (%r)" % (got,))
        g.check(m is not None and got[1] == "0",
                "Setup Remote Access... is grey for localhost (%r)" % (got,))
        g.check(m is not None and got[2] == "1",
                "Machine Status can ask localhost (%r)" % (got,))
    finally:
        disp.__exit__(None, None, None)
        shutil.rmtree(tmp, ignore_errors=True)
    print("%d passed, %d failed" % (g.passed, g.failed))
    return 1 if g.failed else 0


if __name__ == "__main__":
    sys.exit(main())
