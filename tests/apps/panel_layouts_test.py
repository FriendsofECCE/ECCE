#!/usr/bin/env python3
"""
The Builder on a calculation with its MOs panel open, in every panel layout
(View > Panel layout), on a laptop-sized screen.

For each layout the Builder opens the water fixture with ECCE_PANEL_MODE,
ECCE_OPEN_PANEL=MOs and ECCE_PANEL_METRICS, and the metrics must show the
viewer and the MOs pane on screen, inside the window, at a usable size, and
every pane still a child of the frame, and the MOs pane at least as wide
as its own controls (the MO list and the Compute and Cutoff rows were cut
off at the right).  "default" sets no ECCE_PANEL_MODE,
so it is the layout a new install gets (list + detail).

The case this was written for: fitting the window to the screen (#189)
moved the AUI frame's panes into a scrolled window, after which the viewer
was laid out ~6800 px tall with the molecule off screen and the MOs panel
below the window's edge.

Then which tools are open on the Structure tab (#1358): in a fresh profile
Build and Selection are open and the Atom Table and Symmetry are caption bars,
a protein adds a folded Residue Table, a table opened by the user is open in
the next session, and a layout saved before folds were keeps its tools open.

Same installed tree, isolation and services as run_tests.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS).  Exit 77 (skip) without an install, Xvfb or fixture.
"""

import os
import re
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import panelmetrics  # noqa: E402
import fixture    # noqa: E402
import pbc_ux_test  # noqa: E402
import run_tests  # noqa: E402
import xdisplay   # noqa: E402

LAYOUTS = [("classic", "classic"), ("stacked", "stacked"),
           ("accordion", "accordion"), ("detail", "detail"),
           ("default", "detail")]
SCREEN = os.environ.get("ECCE_LAYOUT_SCREEN", "1366x764x24")
#  ECCE_LAYOUT_MODES="detail,default": only these layouts, without the tools.
MODES = [m for m in os.environ.get("ECCE_LAYOUT_MODES", "").split(",") if m]
MIN_ROWS = 8          # MO table rows in the list + detail layouts
MIN_LIST = 4          # rows the Properties list keeps above them
PANEL = "MOs"
MIN_VIEWER = 200      # px, each way
MIN_PANEL = 80        # px high: the MOs pane's own minimum

failures = []


def readMetrics(path):
    """{'mode': str, 'client': (w, h), 'panes': {name: (x, y, w, h, on, docked)}}"""
    out = {"mode": None, "client": None, "panes": {}}
    if not os.path.exists(path):
        return out
    with open(path) as handle:
        for line in handle:
            m = re.match(r'pane "([^"]+)" (-?\d+) (-?\d+) (\d+) (\d+) (\w+) (\w+)'
                         r'(?: need (\d+) have (\d+))?', line)
            if m:
                out["panes"][m.group(1)] = (
                    int(m.group(2)), int(m.group(3)), int(m.group(4)),
                    int(m.group(5)), m.group(6) == "onscreen",
                    m.group(7) == "docked")
                if m.group(8):
                    out.setdefault("width", {})[m.group(1)] = (
                        int(m.group(8)), int(m.group(9)))
            elif line.startswith("list "):
                out["list"] = int(line.split()[1])
            elif line.startswith("rows "):
                m2 = re.match(r'rows "([^"]+)" (-?\d+)', line)
                out.setdefault("rows", {})[m2.group(1)] = int(m2.group(2))
                out.setdefault("grid", {})[m2.group(1)] = line.split("grid", 1)[1].strip()
            elif line.startswith("client "):
                out["client"] = tuple(int(v) for v in line.split()[1:3])
            elif line.startswith("mode "):
                out["mode"] = line.split()[1]
    return out


def paneProblem(metrics, name, minW, minH):
    pane = metrics["panes"].get(name)
    if pane is None:
        return "%s pane not shown" % name
    x, y, w, h, onscreen, docked = pane
    cw, ch = metrics["client"]
    if not docked:
        return "%s pane moved out of the frame" % name
    if not onscreen:
        return "%s pane is not on screen" % name
    if x < 0 or y < 0 or x + w > cw or y + h > ch:
        return ("%s pane at %dx%d+%d+%d is outside the %dx%d window"
                % (name, w, h, x, y, cw, ch))
    if w < minW or h < minH:
        return "%s pane is only %dx%d" % (name, w, h)
    return None


def clipProblem(metrics, name):
    """The pane narrower than its own controls: the ends of rows are cut."""
    need, have = metrics.get("width", {}).get(name, (0, 0))
    if need == 0:
        return "%s pane: no content width reported" % name
    if have < need:
        return ("%s pane is %d px wide but its controls need %d: the right "
                "end of its rows is clipped" % (name, have, need))
    return None


def rowsProblem(metrics, mode):
    if mode not in ("detail", "default"):
        return None
    rows = metrics.get("rows", {}).get(PANEL, -1)
    if rows < MIN_ROWS:
        return "the %s table shows %d rows, fewer than %d" % (PANEL, rows, MIN_ROWS)
    if metrics.get("list", 0) < MIN_LIST:
        return "the Properties list keeps %d rows, fewer than %d" % (
            metrics.get("list", 0), MIN_LIST)
    return None


def installCalc():
    """The water fixture in the logged-in user's own home: in the fixture
    account the Builder stops at an "ECCE Authentication" dialog."""
    user = fixture.realUser()
    fixture.ensureRealUserAccount()
    target = os.path.join(fixture.stateDir(), "htdocs", "Ecce", "users",
                          user, "panel-layouts-water")
    shutil.rmtree(target, ignore_errors=True)
    shutil.copytree(os.path.join(fixture.FIXTURES, "calc-water-vib"), target,
                    symlinks=True)
    return "http://localhost:%d/Ecce/users/%s/panel-layouts-water" % (
        fixture.dataserverPort(), user)


def check(display, url, label, mode, expected):
    metricsPath = tempfile.mktemp(prefix="ecce-panels-", suffix=".txt")
    env = {"ECCE_OPEN_PANEL": PANEL}
    #  #1594: the crash's own stack, from gdb (apps.run's hook).
    gdbLog = metricsPath + ".gdb"
    env.update({"ECCE_TEST_GDB": os.environ.get("ECCE_TEST_GDB", "1"),
                "ECCE_GDB_DEBUGINFOD": "off", "ECCE_GDB_LOG": gdbLog,
                "G_DEBUG": "fatal-criticals"})
    if mode != "default":
        env["ECCE_PANEL_MODE"] = mode
    authPath = fixture.authFile(
        os.path.join(fixture.stateHome(), ".ECCE", "auth.pipe"),
        user=fixture.realUser())
    result = panelmetrics.run(display, label, ("-pipe", authPath, "-context", url),
                              metricsPath, env)
    metrics = readMetrics(metricsPath)
    try:
        os.unlink(metricsPath)
    except OSError:
        pass
    log = result.log or ""
    problem = None
    if result.crashed:
        problem = "CRASHED (%s)" % result.signalName
    elif not result.sawWindow:
        problem = "no window"
    elif metrics["client"] is None:
        problem = "no layout metrics written"
    elif metrics["mode"] != expected:
        problem = "layout %s, expected %s" % (metrics["mode"], expected)
    else:
        moved = [n for n, p in metrics["panes"].items() if not p[5]]
        problem = ("panes moved out of the frame: " + ", ".join(moved)
                   if moved else
                   paneProblem(metrics, "Viewer", MIN_VIEWER, MIN_VIEWER) or
                   paneProblem(metrics, PANEL, 1, MIN_PANEL) or
                   clipProblem(metrics, PANEL) or rowsProblem(metrics, mode))
    if problem is None:
        need, have = metrics.get("width", {}).get(PANEL, (0, 0))
        print("ok    %s (%d px, controls need %d, %d table rows, %d list rows)"
              % (label, have, need, metrics.get("rows", {}).get(PANEL, -1),
                 metrics.get("list", -1)))
        return
    failures.append(label)
    print("FAIL  %s: %s\n%s" % (label, problem, run_tests._tail(log, 15)))
    print("      panes: %s  rows: %s  client: %s" % (
        {n: p[:4] for n, p in metrics["panes"].items()}, metrics.get("grid"),
        metrics["client"]))
    if os.path.exists(gdbLog):
        print("      gdb (%s):" % gdbLog)
        for line in open(gdbLog, errors="replace").read().splitlines()[:1500]:
            print("      | " + line)


TOOLS = "Build Selection Atom_Table Residue_Table Symmetry"
PROTEIN = os.path.join(fixture.FIXTURES, "select-protein-ligand.pdb")
CAPTION = 40          # px: a folded pane is its caption bar
DEFAULT = {"Build": "open", "Selection": "open", "Atom Table": "bar",
           "Residue Table": "hidden", "Symmetry": "bar"}


def installUnrun():
    """The water fixture not yet run, which opens in the editing layout."""
    user = fixture.realUser()
    target = os.path.join(fixture.stateDir(), "htdocs", "Ecce", "users",
                          user, "panel-layouts-unrun")
    shutil.rmtree(target, ignore_errors=True)
    shutil.copytree(pbc_ux_test.BASE, target, symlinks=True)
    pbc_ux_test.notRun(target)
    return "http://localhost:%d/Ecce/users/%s/panel-layouts-unrun" % (
        fixture.dataserverPort(), user)


def toolStates(state):
    """{tool: open, bar or hidden}, a pane in the wrong size as its size."""
    out = {}
    for name, t in state["tools"].items():
        if not t["shown"]:
            out[name] = "hidden"
        elif t["folded"]:
            out[name] = "bar" if t["h"] < CAPTION else "bar %d px" % t["h"]
        else:
            out[name] = "open" if t["h"] >= CAPTION else "open %d px" % t["h"]
    return out


def checkTools(display, url, label, script, want):
    """Runs `script`; `want` is {panestate name: {tool: state}}."""
    auth = fixture.authFile(
        os.path.join(fixture.stateHome(), ".ECCE", "auth.pipe"),
        user=fixture.realUser())
    work, problems, log = pbc_ux_test.runScene(
        display, "layouts-" + label.replace(" ", "-"),
        ["columntab 0"] + script, url, ("-pipe", auth, "-context", url),
        env={"ECCE_PANEL_MODE": "detail", "ECCE_REALUSER": fixture.realUser()})
    for name, expected in want.items():
        state = pbc_ux_test.readState(os.path.join(work, name + ".txt"))
        if state is None:
            problems.append("no state %s" % name)
            continue
        got = toolStates(state)
        for tool, how in expected.items():
            if got.get(tool) != how:
                problems.append("%s: %s is %s, expected %s"
                                % (name, tool, got.get(tool), how))
    if problems:
        failures.append(label)
        print("FAIL  %s: %s\n%s" % (label, "; ".join(problems),
                                    run_tests._tail(log, 15)))
    else:
        print("ok    %s" % label)


def checkDefaults(display):
    """Two sessions on one wxbuilder.ini, then one without the fold list."""
    url = installUnrun()
    ini = os.path.join(fixture.stateHome(), ".ECCE", "wxbuilder.ini")

    def settled(text):
        #  As in a second session: this version seen, no reset pending.
        keep = [l for l in text.splitlines()
                if not l.startswith(("Version=", "ResetPerspective="))]
        with open(ini, "w") as handle:
            handle.write("\n".join(["ResetPerspective=0", "Version=%s"
                                    % fixture.installedVersion()] + keep) + "\n")

    settled("")
    checkTools(display, url, "fresh profile", ["panestate fresh " + TOOLS],
               {"fresh": DEFAULT})
    settled("")
    checkTools(display, url, "protein",
               #  Added to the water, which has no residues, the protein
               #  would lose its own; and an unsaved edit asks at the close.
               ["cmd clear", "importfile " + PROTEIN,
                "panestate protein " + TOOLS, "toolmenu Residue_Table on",
                "panestate asked " + TOOLS, "pbcpress discard"],
               {"protein": dict(DEFAULT, **{"Residue Table": "bar"}),
                "asked": {"Residue Table": "open"}})
    settled("")
    checkTools(display, url, "opened by the user",
               ["panefold Atom_Table", "panestate opened " + TOOLS],
               {"opened": dict(DEFAULT, **{"Atom Table": "open"})})
    with open(ini) as handle:
        saved = handle.read()
    if "FoldedTools=" not in saved:
        failures.append("saved layout")
        print("FAIL  saved layout: no FoldedTools in wxbuilder.ini")
        return
    settled(saved)
    checkTools(display, url, "saved profile", ["panestate saved " + TOOLS],
               {"saved": dict(DEFAULT, **{"Atom Table": "open"})})
    settled("\n".join(l for l in saved.splitlines()
                      if not l.startswith("FoldedTools=")))
    checkTools(display, url, "profile from before the folds",
               ["panestate old " + TOOLS],
               {"old": dict(DEFAULT, **{"Atom Table": "open",
                                        "Symmetry": "open"})})


def main():
    xdisplay.SCREEN = SCREEN

    def checkApp(display, name, results, verbose=False):
        if not fixture.available():
            results.notes.append("no calculation fixture checked in; skipped")
            return
        url = installCalc()
        restorePrefs = fixture.settleUpgradeNotices()
        try:
            for mode, expected in LAYOUTS:
                if MODES and mode not in MODES:
                    continue
                check(display, url, "%s layout, %s panel" % (mode, PANEL),
                      mode, expected)
            if not MODES:
                checkDefaults(display)
        finally:
            restorePrefs()
        if failures:
            results.fail("panels", "%d checks wrong: %s"
                         % (len(failures), ", ".join(failures)))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
