#!/usr/bin/env python3
"""A Details window grows when a setting or a note appears in it (#411).

Runs details_grow_test (the native panel) on a private Xvfb, for the MLP
dialog's licence note and for a dialog taller than the screen, and the same
MLP choice in the wxPython dialog.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "apps"))
import harness          # noqa: E402
import xdisplay         # noqa: E402

CODEREG = harness.CODEREG
MODEL, ASL = "ES.Theory.MLP.Model", "medium-omat-0 (ASL)"
D3 = "ES.Theory.MLP.Dispersion"

# The Python dialog runs its main loop while it is imported, so the check is a
# timer set before that.
PYTHON_CHECK = '''
import os, runpy, sys
import wx, templates
def check():
    model = wx.FindWindowByName(%r)
    d3 = wx.FindWindowByName(%r)
    frame = wx.GetTopLevelParent(d3)
    before = frame.GetClientSize()
    model.SetStringSelection(%r)
    event = wx.CommandEvent(wx.wxEVT_CHOICE, model.GetId())
    event.SetEventObject(model)
    model.GetEventHandler().ProcessEvent(event)
    wx.CallLater(500, done, frame, d3, before)
def done(frame, d3, before):
    view = d3.GetParent()
    r = d3.GetScreenRect()
    v = wx.Rect(view.GetScreenPosition(), view.GetClientSize())
    ok = frame.GetClientSize().y > before.y and v.Contains(r)
    print("ok" if ok else "FAIL", before, frame.GetClientSize(), v, r, flush=True)
    os._exit(0 if ok else 1)
wx.CallLater(1500, check)
runpy.run_path(sys.argv[0], run_name="__main__")
''' % (MODEL, D3, ASL)


def main():
    binary = os.path.abspath(sys.argv[1])
    if not os.path.exists(binary):
        print("FAIL: %s is not built" % binary)
        return 1
    try:
        display = xdisplay.Display()
        display.__enter__()
    except xdisplay.DisplayUnavailable as exc:
        print("skip: %s" % exc)
        return 77
    work = tempfile.mkdtemp(prefix="ecce-grow-")
    failed = 0
    try:
        restore = os.path.join(work, "restore.in")
        with open(restore, "w") as f:
            f.write("END_GUIValues\n")
        tall = os.path.join(work, "tall.dlg")
        with open(tall, "w") as f:
            f.write('dialog title="Tall"\nbox label="Many" cols=1\n'
                    'check name=T.More label="More" default=0 export=1\n')
            for i in range(60):
                f.write('note label="Line %d" show_if="T.More"\n' % i)
            f.write('check name=T.Last label="Last" default=0 export=1\n')
        env = dict(os.environ, DISPLAY=display.name, GDK_BACKEND="x11",
                   PYTHONPATH=CODEREG, PYTHONDONTWRITEBYTECODE="1",
                   ECCE_REALUSERHOME=os.path.join(work, "none"))
        env.pop("WAYLAND_DISPLAY", None)
        args = harness.buildArgv(restoreFile=restore, port=0,
                                 restoreFlag="GUIValues")
        mlp = os.path.join(CODEREG, "mlptheory.dlg")
        runs = [("native, MLP licence note",
                 [binary, "frame", MODEL, ASL, D3, mlp] + args),
                ("native, taller than the screen",
                 [binary, "frame", "T.More", "1", "T.Last", tall] + args),
                ("native, embedded in a tab",
                 [binary, "embedded", MODEL, ASL, D3, mlp] + args)]
        if subprocess.run([sys.executable, "-c", "import wx"],
                          capture_output=True).returncode == 0:
            driver = os.path.join(work, "driver.py")
            with open(driver, "w") as f:
                f.write("import sys\nsys.argv = sys.argv[1:]\n" + PYTHON_CHECK)
            runs.append(("Python, MLP licence note",
                         [sys.executable, driver,
                          os.path.join(CODEREG, "mlptheory.py")] + args))
        for title, cmd in runs:
            try:
                r = subprocess.run(cmd, env=env, cwd=CODEREG, timeout=60,
                                   capture_output=True, text=True)
                ok, out = r.returncode == 0, r.stdout + r.stderr[-400:] * (
                    r.returncode != 0)
            except subprocess.TimeoutExpired:
                ok, out = False, "timed out"
            failed += not ok
            print("%s  %s" % ("ok  " if ok else "FAIL", title))
            print("".join("      %s\n" % l for l in out.splitlines()), end="")
    finally:
        display.__exit__(None, None, None)
        shutil.rmtree(work, ignore_errors=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
