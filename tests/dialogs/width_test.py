#!/usr/bin/env python3
"""No Details dialog is wider than a student laptop's screen.

Opens every .dlg in scripts/codereg and packs/*/codereg with
details_width_test on a private Xvfb, in every context its codes' .edml
give it (a Theory dialog in the first run type of each theory, a Runtype
dialog in each theory and run type), and fails when one wants more than
LIMIT px.  A long note laid out on one line made OpenMolcas Theory 1584 px.
"""
import glob
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "apps"))
import codes            # noqa: E402
import xdisplay         # noqa: E402

REPO = codes.REPO
LIMIT = 1000   # fails above this
WIDE = 900     # listed above this


def contexts(dlg):
    stem = os.path.splitext(os.path.basename(dlg))[0]
    found = []
    for code in codes.allCodes() + codes.packCodes():
        th = os.path.splitext(code.theoryDialog)[0] == stem
        if not th and os.path.splitext(code.runtypeDialog)[0] != stem:
            continue
        for category, theory, runtypes in code.theories:
            for rt in (runtypes[:1] if th else runtypes) or ["Energy"]:
                if (category, theory, rt) not in found:
                    found.append((category, theory, rt))
    return found or [("SCF", "RHF", "Energy")]


def main():
    binary = os.path.abspath(sys.argv[1])
    if not os.path.exists(binary):
        print("FAIL: %s is not built" % binary)
        return 1
    dlgs = sorted(glob.glob(os.path.join(REPO, "scripts", "codereg", "*.dlg")) +
                  glob.glob(os.path.join(REPO, "packs", "*", "codereg", "*.dlg")))
    try:
        display = xdisplay.Display()
        display.__enter__()
    except xdisplay.DisplayUnavailable as exc:
        print("skip: %s" % exc)
        return 77
    work = tempfile.mkdtemp(prefix="ecce-width-")
    failed, widths = 0, []
    try:
        restore = os.path.join(work, "restore.in")
        with open(restore, "w") as f:
            f.write("END_GUIValues\n")
        env = dict(os.environ, DISPLAY=display.name, GDK_BACKEND="x11",
                   ECCE_HOME=REPO, ECCE_REALUSERHOME=os.path.join(work, "none"))
        env.pop("WAYLAND_DISPLAY", None)
        env.pop("DBUS_SESSION_BUS_ADDRESS", None)
        for dlg in dlgs:
            cmd = [binary, restore, dlg]
            for c in contexts(dlg):
                cmd += list(c)
            name = os.path.relpath(dlg, REPO)
            try:
                r = subprocess.run(cmd, env=env, cwd=work, timeout=300,
                                   capture_output=True, text=True)
            except subprocess.TimeoutExpired:
                print("FAIL  %s: timed out" % name)
                failed += 1
                continue
            best = (0, "")
            for line in r.stdout.splitlines():
                w, _, where = line.partition(" ")
                if w.isdigit():
                    best = max(best, (int(w), where))
                else:
                    print("FAIL  %s: %s" % (name, line))
            if r.returncode != 0 or not best[1]:
                print("FAIL  %s: rc=%d %s" % (name, r.returncode, r.stderr[-300:]))
                failed += 1
                continue
            widths.append((best[0], name, best[1]))
    finally:
        display.__exit__(None, None, None)
        shutil.rmtree(work, ignore_errors=True)
    widths.sort(reverse=True)
    for w, name, where in widths:
        tag = "FAIL" if w > LIMIT else ("wide" if w > WIDE else "ok  ")
        failed += w > LIMIT
        print("%s  %4d px  %s  (%s)" % (tag, w, name, where))
    print("%d dialogs, widest %d px, limit %d" % (
        len(widths), widths[0][0] if widths else 0, LIMIT))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
