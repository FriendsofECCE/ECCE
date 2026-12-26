#!/usr/bin/env python3
"""Oracle for the native ecce-dialog: it must send what the wxPython dialog
sends and must describe the same widgets.

    tests/dialogs/native_test.py --dialog build-cmake/bin/ecce-dialog
        [--py scripts/codereg/X.py --dlg scripts/codereg/X.dlg] [-v]
        [--case TEXT] [--jobs N] [--no-layout]

Without --py/--dlg the ECCE-QM Theory pilot is checked.  For a pair, the
contexts come from data/client/cap/*.edml (every category/theory/runtype of
the codes that name the dialog, via codes.py) and are crossed with spin
multiplicity, reaction-study flag and nFrozen=-1.  In each one both programs
run on a private Xvfb with the real argv contract, the restore files are
built from the native inventory (defaults, a non-default choice, a stored
disabled flag, a stale unit, an unknown key) in GUIValues and NO_GUIValues
mode, and the UDP lines are compared byte for byte (the pid in #STARTED
aside).  The widget inventory of `ecce-dialog --inventory` is diffed against
_introspect.py's.

Needs python3 + wxPython, Xvfb, and the built ecce-dialog.  Skips (exit 77)
when one is missing.
"""
import argparse
import concurrent.futures
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
CODEREG = os.path.join(os.path.dirname(os.path.dirname(HERE)), "scripts", "codereg")

import codes      # noqa: E402
import harness    # noqa: E402

sys.path.insert(0, os.path.join(HERE, "..", "apps"))
import xdisplay   # noqa: E402
import patience   # noqa: E402

FN = "ES.Theory.DFT.XCFunctionals"
UR = "ES.Theory.ECCEQM.Unrestricted"
BS = "ES.Theory.ECCEQM.BrokenSymmetry"
LW, CH, MK = ("ES.Theory.ECCEQM." + n for n in ("Loewdin", "CHELPG", "MK"))
CANDIDATES = ("opt1\tfile:///proj/opt1\toptimised\n"
              "in1\tfile:///proj/in1\tinput\n")


def menu(name, value, enabled=1):
    return "%s|%s||%d|1|menu_input" % (name, value, enabled)


def tog(name, value, enabled=1):
    return "%s|%d||%d|1|toggle_input" % (name, value, enabled)


# The ECCE-QM pilot's hand-picked cases: (title, argv overrides, restore).
PILOT_CASES = []
for _category in ("DFT", "SCF"):
    for _mult in (1, 3):
        _base = {"category": _category, "spinMultiplicity": _mult}
        PILOT_CASES.append(("pilot %s mult %d defaults" % (_category, _mult),
                            _base, []))
        if _category == "DFT":
            for _f in ("SVWN", "PBE", "B3LYP", "PBE0"):
                PILOT_CASES.append(("pilot %s mult %d functional %s"
                                    % (_category, _mult, _f), _base,
                                    [menu(FN, _f)]))
        PILOT_CASES.append(("pilot %s mult %d unrestricted" % (_category, _mult),
                            _base, [tog(UR, 1)]))
        # The box is for singlets only: shown and enabled at mult 1, hidden at 3.
        PILOT_CASES.append(("pilot %s mult %d broken symmetry" % (_category, _mult),
                            _base, [tog(BS, 1)]))
        PILOT_CASES.append(("pilot %s mult %d all charges" % (_category, _mult),
                            _base, [tog(LW, 1), tog(CH, 1), tog(MK, 1)]))
        PILOT_CASES.append(("pilot %s mult %d PBE0, unrestricted, charges"
                            % (_category, _mult), _base,
                            [menu(FN, "PBE0"), tog(UR, 1), tog(LW, 1), tog(MK, 1)]))
        PILOT_CASES.append(("pilot %s mult %d stored disabled flags"
                            % (_category, _mult), _base,
                            [menu(FN, "PBE", 0), tog(UR, 1, 0), tog(CH, 1, 0)]))
PILOT_CASES.append(("pilot unknown key and a bad choice",
                    {"category": "DFT", "spinMultiplicity": 2},
                    ["ES.Theory.Nothing|7||1|1|integer_input", menu(FN, "NOPE")]))


def argv(ov, restore, port, flag):
    kw = {k: v for k, v in ov.items() if k != "env"}
    kw.update(restoreFile=restore, port=port, restoreFlag=flag)
    return harness.buildArgv(**kw)


def run(cmd, env, cwd, restoreLines, ov, flag="GUIValues", timeout=40, shot=None):
    """Run one dialog; return (udp lines, stderr, finished).  A start-up
    failure to reach the shared Xvfb under load is retried, not reported."""
    for attempt in range(3):
        r = run1(cmd, env, cwd, restoreLines, ov, flag, timeout, shot)
        #  A dialog that lost the display may also end without a word (#474).
        #  One that fails for its own reason fails all three times.
        silent = not r[0] and not r[1].strip()
        if r[2] or not (silent or any(m in r[1] for m in (
                "initialize GTK", "Unable to access the X Display",
                "without a display connection"))):
            break
        print("start %d of %s: %s" % (attempt + 1, os.path.basename(cmd[-1]),
                                      "no answer, no message" if silent else "no X display"))
    return r


def settledShot(env, shot):
    """A picture of the finished window: the first that two looks in a row,
    a second and a half apart, agree on."""
    last = None

    def same():
        nonlocal last
        time.sleep(1.5)
        subprocess.run(["import", "-window", "root", shot], env=env,
                       capture_output=True)
        r = subprocess.run(["convert", shot, "rgb:-"], capture_output=True)
        now = r.stdout if r.returncode == 0 and len(set(r.stdout[::7])) > 1 else None
        still, last = now is not None and now == last, now
        return still
    patience.waitFor(same, 20)


def run1(cmd, env, cwd, restoreLines, ov, flag, timeout, shot):
    env = dict(env, **ov.get("env", {}))
    work = tempfile.mkdtemp(prefix="ecce-native-")
    try:
        restore = os.path.join(work, "restore.in")
        with open(restore, "w") as f:
            for l in restoreLines:
                f.write(l + "\n")
            f.write("END_GUIValues\n")
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.bind(("127.0.0.1", 0))
        sock.settimeout(0.2)
        proc = subprocess.Popen(
            cmd + argv(ov, restore, sock.getsockname()[1], flag),
            env=env, cwd=cwd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        lines, done, start = [], False, time.time()
        while time.time() - start < patience.limit(timeout) and not done:
            try:
                data = sock.recv(65536).decode()
            except socket.timeout:
                if proc.poll() is not None:
                    break
                continue
            for l in data.splitlines():
                if l.startswith("#STARTED"):
                    l = "#STARTED"
                if l:
                    lines.append(l)
            if flag == "NO_GUIValues":
                done = "#CLOSING" in lines
            else:
                done = "#INITIALIZED" in lines
        if done and shot:
            settledShot(env, shot)
        proc.kill()
        try:
            err = proc.communicate(timeout=10)[1].decode(errors="replace")
        except subprocess.TimeoutExpired:
            err = "(stderr still held open after kill)"
        return lines, err, done
    finally:
        shutil.rmtree(work, ignore_errors=True)


# ---- contexts and restore cases --------------------------------------------

# A Theory dialog is opened in the first run type of each theory, and in these
# as well where the dialog itself depends on the run type.
# For ged16theory Vibration, Polarizability and Magnetic have their own CC/CI
# default; Geometry stands for the run types without one.
EXTRA_RUNTYPES = {"cresttheory.py": ("Solvation Shell",),
                  "nedtheory.py": ("ESP",),
                  "ged16theory.py": ("Geometry", "Vibration", "Polarizability",
                                     "Magnetic")}

def contexts(py):
    """(category, theory, runtype) the codes using this dialog can open it in."""
    base = os.path.basename(py)
    found = []
    for code in codes.allCodes():
        theoryDlg = base == code.theoryDialog
        if base not in (code.theoryDialog, code.runtypeDialog):
            continue
        for category, theory, runtypes in code.theories:
            if theoryDlg:
                extra = EXTRA_RUNTYPES.get(base, ())
                rts = runtypes[:1] + [r for r in runtypes[1:] if r in extra]
            else:
                rts = runtypes
            rts = rts or ["Energy"]
            for rt in rts:
                c = (category, theory, rt)
                if c not in found:
                    found.append(c)
    return found or [("SCF", "RHF", "Energy")]


VARIANTS = (("mult1", dict(spinMultiplicity=1, reactionStudyFlag=0, numFrozenOrbs=1)),
            ("mult3", dict(spinMultiplicity=3, reactionStudyFlag=0, numFrozenOrbs=1)),
            ("rxn nfrozen-1", dict(spinMultiplicity=2, reactionStudyFlag=1,
                                   numFrozenOrbs=-1)))


# Argv and environment ("env") a dialog branches on that VARIANTS leave alone.
B3LYP = "ECCE_NWCHEM_DFT_USE_B3LYP"
FRAGMENTS = ("two fragments", dict(env={"ECCE_FRAGMENTS": "2"}))
EXTRA_VARIANTS = {
    "orcatheory.py": (FRAGMENTS,),
    "ged16theory.py": (FRAGMENTS,),
    "nedruntype.py": (
    ("ts step of a reaction", dict(spinMultiplicity=1, reactionStudyFlag=1,
                                   numFrozenOrbs=1,
                                   calculationName="Transition-State")),),
    "nedtheory.py": (
        ("symmetry", dict(symmetryGroup="C2v")),
        ("lower-case c1", dict(symmetryGroup="c1")),
        ("site B3LYP", dict(env={B3LYP: "true"})),
        ("site B3LYP off", dict(env={B3LYP: "false"})),
        ("site B3LYP, reaction", dict(reactionStudyFlag=1,
                                      env={B3LYP: "true"})))}


def nativeInventory(binary, dlg, ov, env):
    a = argv(ov, "/nonexistent", 0, "NO_GUIValues")
    r = subprocess.run([binary, "--inventory", dlg] + a,
                       env=dict(env, **ov.get("env", {})),
                       capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError("ecce-dialog --inventory failed: " + r.stderr)
    return json.loads(r.stdout)


def line(w, value=None, enabled=None, unit=None):
    return "%s|%s|%s|%d|1|%s" % (
        w["name"], w["value"] if value is None else value,
        w["unit"] if unit is None else unit,
        w["enabled"] if enabled is None else enabled, w["type"])


def flipped(w):
    if w["kind"] in ("check", "radiopair"):
        return "0" if w["value"] == "1" else "1"
    if w["kind"] == "combo" and len(w["choices"]) > 1:
        c = w["choices"]
        return c[-1] if c[-1] != w["value"] else c[0]
    if w["kind"] == "int":
        return str(int(float(w["value"] or 0)) + 1)
    return None


def grammarCases(dlg, ws):
    """Cases a dialog's own widgets do not suggest: a setting with an onedit
    rule stored the other way (a restore must not trigger the rule), and a
    key another dialog stored that this one only reads (restored)."""
    byName = {w["name"]: w for w in ws}
    lines = [dict(re.findall(r'(\w+)=("[^"]*"|\S+)', l), cmd=l.split(None, 1)[0])
             for l in open(dlg) if re.match(r"(onedit|restored|force)\s", l)]
    cases = []
    for name in sorted({l["name"] for l in lines if l["cmd"] == "onedit"}):
        if name in byName and flipped(byName[name]) is not None:
            cases.append(("onedit restored " + name,
                          [line(byName[name], flipped(byName[name]))]))
    for r in (l for l in lines if l["cmd"] == "restored"):
        targets = [byName[f["name"]] for f in lines if f["cmd"] == "force"
                   and f.get("value") == "$" + r["name"] and f["name"] in byName]
        value = (targets and flipped(targets[0])) or "1"
        cases.append(("restored key " + r["key"], [menu(r["key"], value)]))
    return cases


# A dialog that describes a folder: its default folder, stored lines for each
# value that greys or enables others, and folder contents (None = no folder)
# with what the note must say.  The two dialogs are copied with the default
# replaced, so the result does not depend on what this machine has installed.
QE = "ES.Theory.PW."
FOLDERS = {"qetheory.py": (
    "/usr/share/espresso/pseudo",
    [("defaults", []),
     ("density cutoff", [tog(QE + "UseEcutRho", 1)]),
     ("gamma", [menu(QE + "KPointScheme", "Gamma point only")]),
     ("smearing", [menu(QE + "Occupations", "Smearing (metal)")]),
     ("tetrahedra", [menu(QE + "Occupations", "Tetrahedra")]),
     ("unrestricted", [menu(QE + "SpinType", "Unrestricted")]),
     ("magnetization row", [menu(QE + "SpinType", "Unrestricted"),
                            QE + "MagnetizationAtoms1|Fe||1|1|text_input"]),
     ("Hubbard element 1", [QE + "HubbardElement1|Fe||1|1|text_input"]),
     ("Hubbard element 3", [QE + "HubbardElement3|Ni||1|1|text_input"]),
     ("Hubbard blank element", [QE + "HubbardElement2|  ||1|1|text_input"]),
     ("prefer PAW", [menu(QE + "PseudoType", "Prefer PAW")]),
     ("other folder", [QE + "PseudoDir|/nonexistent||1|1|text_input"]),
     ("empty folder name", [QE + "PseudoDir|||1|1|text_input"])],
    {"missing": (None, "No .UPF files found"),
     "empty": ([], "No .UPF files found"),
     "no match": (["README", "14.upf", "Si.txt", "Si2.pbe.upf"],
                  "No .UPF files found"),
     "PAW only": (["Si.pbe-n-kjpaw_psl.1.0.0.UPF"], " 1 pseudopotential files "
                  "covering 1 elements"),
     "all types": (["Si.pbe-n-rrkjus_psl.1.UPF", "si_oncv_paw.upf", "Al.upf",
                    "be_pbe_v1.uspp.F.UPF", "O.pbe-n-kjpaw.UPF",
                    "Ac.us.z_11.upf"], " 6 pseudopotential files covering 5 "
                   "elements"),
     "no type in the name": (["Si.pbe.upf", "Fe_v1.upf"],
                             " 2 pseudopotential files covering 2 elements")})}


def folderSets(py, dlg, work):
    """(title, .py copy, .dlg copy, stored cases, note) per folder content."""
    default, cases, contents = FOLDERS.get(os.path.basename(py), ("", [], {}))
    out = []
    for i, (title, (names, note)) in enumerate(contents.items()):
        folder = os.path.join(work, "folder%d" % i)
        copies = os.path.join(work, "copy%d" % i)
        os.mkdir(copies)
        if names is not None:
            os.mkdir(folder)
            for n in names:
                open(os.path.join(folder, n), "w").close()
        paths = []
        for src in (py, dlg):
            with open(src) as f:
                text = f.read()
            assert default in text, "%s: no %s" % (src, default)
            paths.append(os.path.join(copies, os.path.basename(src)))
            with open(paths[-1], "w") as f:
                f.write(text.replace(default, folder))
        out.append((title, paths[0], paths[1], cases, note))
    return out


def restoreCases(inv, dlg):
    ws = inv["widgets"]
    cases = [("defaults", [])] + grammarCases(dlg, ws)
    ch = [w for w in ws if flipped(w) is not None]
    if ch:
        cases.append(("one non-default", [line(ch[0], flipped(ch[0]))]))
        cases.append(("all non-default",
                      [line(w, flipped(w)) for w in ch]))
    if ws:
        cases.append(("stored disabled flag", [line(ws[0], enabled=0)]))
        cases.append(("stored disabled, all but first",
                      [line(w, enabled=0) for w in ws[1:]] or [line(ws[0], enabled=0)]))
    if os.path.basename(dlg).startswith("ned"):
        #  "all non-default" switches off most of what one tick greys.
        for w in ws:
            if w["kind"] == "check":
                cases.append(("%s flipped" % w["name"], [line(w, flipped(w))]))
    if os.path.basename(dlg).startswith(("gromacs", "ned")):
        #  Every choice by itself, and every number at a value of its own:
        #  the cases above leave the floats alone.
        for w in ws:
            for c in w.get("choices") or []:
                cases.append(("%s %s" % (w["name"], c), [line(w, c)]))
        numbers = [w for w in ws if w["kind"] in ("int", "float")]
        cases.append(("all numbers", [line(w, "7" if w["kind"] == "int" else "0.25")
                                      for w in numbers]))
        cases.append(("all numbers out of range", [line(w, "-1") for w in numbers]))
    un = [w for w in ws if w["unit"] and w["kind"] in ("int", "float")]
    if un:
        cases.append(("stale unit", [line(un[0], value="7", unit="Bogus")]))
    cp = [w for w in ws if w["kind"] == "calcpick"]
    if cp:
        urls = ("file:///proj/opt1", "file:///proj/in1", "file:///proj/gone")
        cases.append(("calcpick same", [line(w, urls[0]) for w in cp]))
        cases.append(("calcpick different",
                      [line(w, urls[i % 2]) for i, w in enumerate(cp)]))
        cases.append(("calcpick first only", [line(cp[0], urls[1])]))
        cases.append(("calcpick unknown url", [line(cp[0], urls[2])]))
    if any(w["name"] == "ES.Theory.SCF.RIMode" for w in ws):
        modekey = "ES.Theory.SCF.RIMode"
        legacy = tog("ES.Theory.SCF.UseRIJCOSX", 1)
        cases.extend([("RI legacy on", [legacy]),
                      ("RI legacy off", [tog("ES.Theory.SCF.UseRIJCOSX", 0)])])
        for mode in ("None", "RIJCOSX", "RIJONX"):
            cases.extend([("RI " + mode, [menu(modekey, mode)]),
                          ("RI override " + mode, [legacy, menu(modekey, mode)]),
                          ("RI override reversed " + mode, [menu(modekey, mode), legacy])])
    cases.append(("unknown key", ["ES.Nothing|7||1|1|integer_input"]))
    return cases


# ---- inventory diff --------------------------------------------------------

KIND = {"EcceCheckBox": "check", "EcceComboBox": "combo", "EcceSpinCtrl": "int",
        "EcceFloatInput": "float", "EcceExpInput": "float",
        "EcceTextInput": "text"}


def same(a, b):
    try:
        return float(a) == float(b)
    except (TypeError, ValueError):
        return str(a) == str(b)


def inventoryDiff(py, native):
    """Differences between _introspect.py's inventory and --inventory's."""
    out = []
    nat = {w["name"]: w for w in native["widgets"]}
    seen = set()
    for rec in py["widgets"]:
        live = rec.get("live") or {}
        name = live.get("name")
        if not name or rec["widget"] not in KIND:
            continue
        seen.add(name)
        w = nat.get(name)
        if w is None:
            out.append("%s: only in the Python dialog" % name)
            continue
        if KIND[rec["widget"]] != w["kind"] and not (
                KIND[rec["widget"]] == "combo" and w["kind"] == "calcpick"):
            out.append("%s: kind %s vs %s" % (name, KIND[rec["widget"]], w["kind"]))
        kind = w["kind"]
        if kind in ("combo", "calcpick"):
            if live.get("choices") != w["choices"]:
                out.append("%s: choices %r vs %r" % (name, live.get("choices"),
                                                    w["choices"]))
            d = live.get("default")
            ch = live.get("choices") or []
            pyDef = ch[d] if isinstance(d, int) and 0 <= d < len(ch) else ""
            if kind == "calcpick":
                pyDef = ""
            if pyDef != w["default"]:
                out.append("%s: default %r vs %r" % (name, pyDef, w["default"]))
        elif kind == "check":
            if str(int(bool(live.get("default")))) != w["default"]:
                out.append("%s: default %r vs %r" % (name, live.get("default"),
                                                    w["default"]))
        elif kind in ("int", "float"):
            if not same(live.get("default"), w["default"]):
                out.append("%s: default %r vs %r" % (name, live.get("default"),
                                                    w["default"]))
            if (live.get("unit") or "") != w["unit"]:
                out.append("%s: unit %r vs %r" % (name, live.get("unit"), w["unit"]))
            for key in ("softRange", "hardRange"):
                if (live.get(key) or "") != w[key]:
                    out.append("%s: %s %r vs %r" % (name, key, live.get(key), w[key]))
        if int(live.get("export") or 0) != w["export"]:
            out.append("%s: export %r vs %r" % (name, live.get("export"), w["export"]))
        # Sizer-based widgets (combo, text) have no IsEnabled: None = unknown;
        # their enabled bit is checked through the lines they send.
        if live.get("enabled") is not None and \
                bool(live["enabled"]) != w["enabled"]:
            out.append("%s: enabled %r vs %r" % (name, live.get("enabled"),
                                                 w["enabled"]))
    for name, w in nat.items():
        if name not in seen and w["kind"] not in ("radiopair",):
            out.append("%s: only in the native dialog" % name)
    if native.get("warnings"):
        out.append("native warnings: %s" % native["warnings"])
    return out


# ---- layout (pilot only) ---------------------------------------------------

def layout(a, env, pyCmd, nativeCmd):
    """The windows must look the same: pixel-compare screenshots."""
    if not (shutil.which("import") and shutil.which("compare")):
        print("skip layout: needs ImageMagick")
        return 0
    failed = 0
    for title, ov in (("DFT open shell", {"category": "DFT", "spinMultiplicity": 3}),
                      ("SCF closed shell", {"category": "SCF", "spinMultiplicity": 1})):
        work = tempfile.mkdtemp(prefix="ecce-native-shot-")
        try:
            for tag, cmd in (("py", pyCmd), ("native", nativeCmd)):
                run(cmd, env, CODEREG, [], ov, shot=os.path.join(work, tag + ".png"))
            r = subprocess.run(["compare", "-metric", "AE",
                                os.path.join(work, "py.png"),
                                os.path.join(work, "native.png"), "null:"],
                               capture_output=True, text=True)
            ok = r.stderr.strip().split()[0:1] == ["0"]
            failed += not ok
            print("%s  layout %s (%s pixels differ)" % (
                "ok  " if ok else "FAIL", title, r.stderr.strip()))
        finally:
            shutil.rmtree(work, ignore_errors=True)
    return failed


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dialog", required=True, help="the ecce-dialog binary")
    ap.add_argument("--py", default=os.path.join(CODEREG, "ecceqmtheory.py"))
    ap.add_argument("--dlg", default="")
    ap.add_argument("-v", action="store_true")
    ap.add_argument("--case", default="", help="only cases whose title has this")
    ap.add_argument("--jobs", type=int, default=4)
    ap.add_argument("--no-layout", action="store_true")
    ap.add_argument("--dedupe", action="store_true",
                    help="inventory-diff every context and variant, but replay "
                         "the restore cases once per group of contexts whose "
                         "Python inventories are identical")
    a = ap.parse_args()
    # Never read the developer's ~/.ECCE (fonts) -- the dialogs honour this.
    os.environ.pop(B3LYP, None)
    os.environ.setdefault("ECCE_REALUSERHOME",
                          os.path.join(tempfile.gettempdir(), "none"))
    py = os.path.abspath(a.py)
    dlg = os.path.abspath(a.dlg or os.path.splitext(py)[0] + ".dlg")
    binary = os.path.abspath(a.dialog)
    if not os.path.exists(binary):
        # --dialog is required, so a missing binary is a broken build.
        print("FAIL: %s is not built" % binary)
        return 1
    if not (shutil.which("Xvfb") and shutil.which("python3")):
        print("skip: needs Xvfb and python3")
        return 77
    try:
        subprocess.run([sys.executable, "-c", "import wx"], check=True,
                       capture_output=True)
    except Exception:
        print("skip: python3 has no wx")
        return 77

    #  tests/apps' Display owns the display-number race (-displayfd), so a
    #  parallel apps test cannot end up on the same X server.
    try:
        #  The pointer rests in the middle of the screen: large, so that it is
        #  outside the dialog and no tooltip is in the picture.
        xserver = xdisplay.Display(screen="3200x2400x24")
        xserver.__enter__()
    except xdisplay.DisplayUnavailable as exc:
        print("skip: %s" % exc)
        return 77
    work = tempfile.mkdtemp(prefix="ecce-native-cand-")
    cand = os.path.join(work, "candidates.tsv")
    with open(cand, "w") as f:
        f.write(CANDIDATES)
    env = dict(os.environ, DISPLAY=xserver.name, GDK_BACKEND="x11",
               PYTHONPATH=CODEREG, PYTHONDONTWRITEBYTECODE="1",
               ECCE_QST_CANDIDATES=cand,
               ECCE_REALUSERHOME=tempfile.gettempdir() + "/none")
    env.pop("WAYLAND_DISPLAY", None)
    os.environ["ECCE_QST_CANDIDATES"] = cand   # for the Python inventory run
    pyCmd = [sys.executable, py]
    nativeCmd = [binary, dlg]
    failed = 0

    def check(title, ov, restore, flag, pyCmd=pyCmd, nativeCmd=nativeCmd):
        pl, perr, pdone = run(pyCmd, env, CODEREG, restore, ov, flag)
        nl, nerr, ndone = run(nativeCmd, env, CODEREG, restore, ov, flag)
        ok = pdone and ndone and pl == nl
        if " RI " in title:
            stored = dict((p[0], p[1]) for p in
                          (l.split("|") for l in restore))
            expected = stored.get("ES.Theory.SCF.RIMode",
                                  "RIJCOSX" if stored.get("ES.Theory.SCF.UseRIJCOSX") == "1"
                                  else "None") if flag == "GUIValues" else "None"
            for lines in (pl, nl):
                values = {p[0]: p for p in (l.split("|") for l in lines)
                          if len(p) == 6}
                mode = values.get("ES.Theory.SCF.RIMode", [])
                aux = values.get("ES.Theory.SCF.RIJCOSXAuxBasis", [])
                ok = ok and bool(mode and aux and mode[1] == expected and
                                 aux[3] == ("0" if expected == "None" else "1"))
        return title, ok, pl, nl, perr, nerr

    try:
        time.sleep(1.5)
        jobs = []
        pilot = os.path.basename(py) == "ecceqmtheory.py"
        if pilot:
            for title, ov, restore in PILOT_CASES:
                jobs.append((title, ov, restore, "GUIValues"))
        ctxs = contexts(py)
        print("%d context(s): %s" % (len(ctxs), ", ".join("/".join(c) for c in ctxs)))
        diffs = []
        with harness.Display() as display:
            # The inventories and restore cases of ~1000 contexts are the
            # bulk of the work for the Runtype dialogs; build them in the pool.
            tasks = []
            for category, theory, runtype in ctxs:
                for vname, vov in VARIANTS + EXTRA_VARIANTS.get(
                        os.path.basename(py), ()):
                    ov = dict(vov, category=category, theory=theory,
                              runType=runtype)
                    tag = "%s/%s/%s %s" % (category, theory, runtype, vname)
                    # --case "CAT/THEORY/RUN" narrows the contexts built too.
                    if "/" in a.case and a.case not in tag and \
                            not tag.startswith(a.case.split(" ")[0]):
                        continue
                    tasks.append((tag, vname, ov, tag[:len(tag) - len(vname) - 1]))

            def prepare(t):
                tag, vname, ov, _ctx = t
                nat = nativeInventory(binary, dlg, ov, env)
                found = []
                key = None
                if vname not in ("mult3", "rxn nfrozen-1") or a.dedupe:
                    pyInv = harness.runDialog(
                        display, py, environ=ov.get("env"),
                        **{k: v for k, v in ov.items() if k != "env"})
                    found = ["%s: %s" % (tag, d)
                             for d in inventoryDiff(pyInv, nat)]
                    key = json.dumps([pyInv.get("widgets"), pyInv.get("error")],
                                     sort_keys=True)
                return t, found, restoreCases(nat, dlg), key

            with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
                prepared = list(pool.map(prepare, tasks))
            seen = {}
            perCtx = {}
            for (tag, vname, ov, ctx), found, cases, key in prepared:
                perCtx.setdefault(ctx, []).append(key)
            for (tag, vname, ov, ctx), found, cases, key in prepared:
                diffs.extend(found)
                if a.dedupe and seen.setdefault(tuple(perCtx[ctx]), ctx) != ctx:
                    continue
                for cname, restore in cases:
                    if vname not in ("mult1", "mult3") and cname not in (
                            "defaults", "one non-default"):
                        continue
                    for flag in ("GUIValues", "NO_GUIValues"):
                        if flag == "NO_GUIValues" and vname != "mult3":
                            continue
                        jobs.append(("%s %s %s" % (tag, cname, flag), ov,
                                     restore, flag))
            for title, fpy, fdlg, cases, note in folderSets(py, dlg, work):
                category, theory, runtype = ctxs[0]
                ov = dict(VARIANTS[0][1], category=category, theory=theory,
                          runType=runtype)
                nat = nativeInventory(binary, fdlg, ov, env)
                diffs.extend("folder %s: %s" % (title, d) for d in
                             inventoryDiff(harness.runDialog(display, fpy, **ov),
                                           nat))
                if not any(note in n for n in nat["notes"]):
                    diffs.append("folder %s: notes %r" % (title, nat["notes"]))
                jobs.extend(("folder %s, %s" % (title, cname), ov, restore,
                             "GUIValues", [sys.executable, fpy], [binary, fdlg])
                            for cname, restore in cases)
        for d in diffs:
            if a.case in d:
                print("FAIL  inventory " + d)
                failed += 1
        print("%s  inventory diff (%d contexts)" % (
            "ok  " if not diffs else "FAIL", len(tasks)))
        jobs = [j for j in jobs if a.case in j[0]]
        with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
            for title, ok, pl, nl, perr, nerr in pool.map(
                    lambda j: check(*j), jobs):
                if not ok:
                    failed += 1
                print("%s  %s" % ("ok  " if ok else "FAIL", title))
                if a.v or not ok:
                    for tag, l in (("python", pl), ("native", nl)):
                        print("    " + tag)
                        for x in l:
                            print("      " + x)
                    if not ok:
                        print("    python stderr: " + perr.strip()[-300:])
                        print("    native stderr: " + nerr.strip()[-300:])
        if pilot and not a.no_layout:
            failed += layout(a, env, pyCmd, nativeCmd)
    finally:
        xserver.__exit__(None, None, None)
        shutil.rmtree(work, ignore_errors=True)
    print("%d checks differ" % failed)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
