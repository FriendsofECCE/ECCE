#!/usr/bin/env python3
"""The Ligand-field view of an octahedral complex as the textbook draws it (#162).

    tests/apps/modiagram_ligand_field_test.py

Cr(CO)6 (tests/modiagram/fixtures/orca-crco6, ORCA RHF/def2-SVP), a
pi acceptor, and [Co(NH3)6]3+ (tests/fragorb/fixtures/conh36, ORCA
BP86/def2-SVP), sigma only, opened from local data with the Ligand-field
view on.  Andy's decisions of 2026-12-31:

- the case word (sigma only / pi donor / pi acceptor) comes from the
  calculation's t2g metal share and is in the dump's "case:" line;
- the t2g* partner of the metal-heavy t2g is drawn, not folded;
- the lower (CO 4sigma) donor stack is hidden: the ligand column keeps one
  occupied sigma set per irrep, and a1g*, t1u*, eg* pair with the drawn one;
- Delta_o is an arrow in the calculation column between t2g and eg*,
  with its value in eV for DFT, without a number for Hartree-Fock, and
  the note then says why.

Same isolation as modiagram_panel_test.py.  Exit 77 (skip) without an
install or Xvfb.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps                   # noqa: E402
import isolate                # noqa: E402
import orca_mo_test as base   # noqa: E402
from modiagram_panel_test import makeFrom   # noqa: E402
import xdisplay               # noqa: E402

TESTS = os.path.dirname(HERE)
CRCO6 = os.path.join(TESTS, "modiagram", "fixtures", "orca-crco6")
CONH36 = os.path.join(TESTS, "fragorb", "fixtures", "conh36")
SCENE = "hold 3\nmodiagram boxes calcboxes 0\n"


def levels(dump, column):
    """The dump's levels of one column, each a dict (tag kept whole)."""
    rows, inside = [], False
    for line in dump.splitlines():
        if line.startswith("column "):
            inside = line.strip() == "column " + column
        elif inside and line.lstrip().startswith("level "):
            f = dict(re.findall(r'(\w+)=("[^"]*"|\S+)', line))
            m = re.search(r" label=(.*?) (?:tag|character)=", line)
            if m:
                f["label"] = m.group(1)
            m = re.search(r" tag=(.*?) sym=", line)
            if m:
                f["tag"] = m.group(1)
            rows.append(f)
    return rows


def field(dump, key):
    m = re.search(r"^%s: (.*)$" % key, dump, re.M)
    return m.group(1) if m else None


def run(display, data, work, name, source, theory, failures):
    """Opens one calculation with the Ligand-field view; returns (dump, boxes)."""
    url = makeFrom(data, name, source)
    calc = url[len("file://"):].rstrip("/")
    meta = os.path.join(calc, ".ecce-meta")
    text = open(meta).read()
    text = re.sub(r"(ecce:theory\t\t)\S+", r"\g<1>" + theory, text)
    with open(meta, "w") as handle:
        handle.write(text)
    out = os.path.join(work, name)
    dumpPath = os.path.join(work, name + ".dump")
    result = base.runBuilder(display, url, out, SCENE, panel="MO Diagram",
                             extraEnv={"ECCE_MODIAGRAM_LFVIEW": "1",
                                       "ECCE_MODIAGRAM_DUMP": dumpPath})
    if result.crashed:
        failures.append("%s: the Builder crashed" % name)
    dump = open(dumpPath).read() if os.path.exists(dumpPath) else ""
    boxPath = os.path.join(out, "boxes.txt")
    boxes = open(boxPath).read() if os.path.exists(boxPath) else ""
    print("%s case: %s" % (name, field(dump, "case")))
    print("%s deltao: %s" % (name, field(dump, "deltao")))
    print("%s note: %s" % (name, (field(dump, "note") or "")[:600]))
    for f in levels(dump, "centre"):
        print("  %s %s occ=%s pairing=%s metal=%s tag=%s" % (
            f.get("label"), f.get("character"), f.get("occupancy"), f.get("pairing"),
            f.get("shareLeft"), f.get("tag")))
    print("  right: %s" % [(f.get("label"), f.get("occupancy")) for f in levels(dump, "right")])
    print("  boxes: %s" % [l for l in boxes.splitlines() if l.startswith("deltao")])
    return dump, boxes


def arrowDrawn(boxes):
    """A 'deltao x top bottom' line with the top above the bottom."""
    m = re.search(r"^deltao (-?\d+) (-?\d+) (-?\d+)", boxes, re.M)
    return bool(m) and int(m.group(2)) < int(m.group(3))


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return 77
    isolate.apply(apps.INSTALL)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="modiagram-lf-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    xdisplay.SCREEN = "1900x1100x24"
    failures = []

    def check(ok, what):
        ok = bool(ok)
        print("%s %s" % ("ok   " if ok else "FAIL ", what))
        if not ok:
            failures.append(what)
        return ok

    with xdisplay.Display() as display:
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        try:
            #  --- Cr(CO)6, RHF: pi acceptor --------------------------------
            dump, boxes = run(display, data, work, "crco6", CRCO6, "SCF/RHF", failures)
            if check(dump != "", "Cr(CO)6: the diagram was dumped"):
                check(field(dump, "case") == "π acceptor",
                      "Cr(CO)6: the case word is \"π acceptor\" (got %r)" % field(dump, "case"))
                centre = levels(dump, "centre")
                tstar = [f for f in centre if f.get("irrep", "").lower() == "t2g" and
                         f.get("character") == "ANTIBONDING" and float(f["occupancy"]) == 0]
                check(len(tstar) == 1 and "CO π*" in tstar[0].get("tag", ""),
                      "Cr(CO)6: the t2g* partner (CO π*) is drawn (%s)"
                      % [(f["label"], f.get("tag")) for f in tstar])
                t2g = [f for f in centre if f.get("irrep", "").lower() == "t2g" and
                       float(f["occupancy"]) > 0 and float(f["shareLeft"]) >= 0.5]
                check(len(t2g) == 1 and len(tstar) == 1 and t2g[0]["pairing"] == tstar[0]["pairing"] and
                      int(t2g[0]["pairing"]) >= 0, "Cr(CO)6: t2g and t2g* are one pair")
                right = levels(dump, "right")
                occ = [re.sub(r" \(FO[^)]*\)$", "", f["label"]) for f in right if float(f["occupancy"]) > 0]
                check(occ and len(occ) == len(set(occ)),
                      "Cr(CO)6: one occupied ligand set per irrep (the lower CO σ stack hidden): %s" % occ)
                low = min((float(f["energy"]) for f in centre if float(f["occupancy"]) > 0), default=0)
                check(low > -0.6, "Cr(CO)6: no drawn model level from the lower stack (lowest %.3f Eh)" % low)
                note = field(dump, "note") or ""
                check(re.search(r"lower CO σ levels: 6 levels, 12 e \(Ligand-field view\)", note),
                      "Cr(CO)6: the note counts the hidden lower stack")
                for ir in ("a1g", "t1u", "eg"):
                    star = [f for f in centre if f.get("irrep", "").lower() == ir and
                            f.get("character") == "ANTIBONDING"]
                    partners = [f for f in centre if star and f is not star[0] and
                                f.get("pairing") == star[0].get("pairing") and int(f["pairing"]) >= 0]
                    check(len(star) == 1 and len(partners) == 1 and float(partners[0]["occupancy"]) > 0,
                          "Cr(CO)6: %s* is paired with a drawn %s level" % (ir, ir))
                d = field(dump, "deltao") or ""
                check(re.search(r"text=Δo$", d), "Cr(CO)6 (HF): the Δo arrow has no number (%r)" % d)
                check("Hartree–Fock virtual orbitals overestimate" in note,
                      "Cr(CO)6 (HF): the note says HF virtual orbitals overestimate the gap")
                check(arrowDrawn(boxes), "Cr(CO)6: the Δo arrow is drawn in the calculation column")

            #  --- [Co(NH3)6]3+, BP86: sigma only ----------------------------
            dump, boxes = run(display, data, work, "conh36", CONH36, "DFT/RDFT", failures)
            if check(dump != "", "[Co(NH3)6]3+: the diagram was dumped"):
                check(field(dump, "case") == "σ only",
                      "[Co(NH3)6]3+: the case word is \"σ only\" (got %r)" % field(dump, "case"))
                d = field(dump, "deltao") or ""
                check(re.search(r"text=Δo \d+\.\d eV$", d),
                      "[Co(NH3)6]3+ (DFT): the Δo arrow carries its value in eV (%r)" % d)
                check(arrowDrawn(boxes), "[Co(NH3)6]3+: the Δo arrow is drawn in the calculation column")
        finally:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                           env=display.env(), timeout=120)
    if not failures:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
