#!/usr/bin/env python3
"""The Ligand-field view of an octahedral complex as the textbook draws it (#162).

    tests/apps/modiagram_ligand_field_test.py

Cr(CO)6 (tests/modiagram/fixtures/orca-crco6, ORCA RHF/def2-SVP), a
pi acceptor, and [Co(NH3)6]3+ (tests/fragorb/fixtures/conh36, ORCA
BP86/def2-SVP), sigma only, and [CrCl6]3- (tests/modiagram/fixtures/
orca-crcl6-quartet, ORCA UKS BP86/def2-SVP), pi donor, opened from local
data with no choice made: an octahedral complex opens in the Ligand-field
view, and Cr(CO)6 with the box unticked (ECCE_MODIAGRAM_LFVIEW=0) gives the
full diagram.  N2 and Td [CoCl4]2- do not open in the view.  Andy's
decisions of 2026-12-31:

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
import json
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
CRCL6 = os.path.join(TESTS, "modiagram", "fixtures", "orca-crcl6-quartet")
COCL4 = os.path.join(TESTS, "modiagram", "fixtures", "orca-cocl4-quartet")
N2 = os.path.join(TESTS, "modiagram", "fixtures", "ecceqm-n2")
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


def setMeta(path, entry, key, value):
    """Sets one .ecce-meta property (adds the line if it is not there)."""
    text = open(path).read() if os.path.exists(path) else ""
    line = "%s\thttp://www.emsl.pnl.gov/ecce:%s\t\t%s" % (entry, key, value)
    pattern = r"^%s\thttp://www\.emsl\.pnl\.gov/ecce:%s\t\t.*$" % (re.escape(entry), key)
    if re.search(pattern, text, re.M):
        text = re.sub(pattern, lambda m: line, text, flags=re.M)
    else:
        text += ("" if text.endswith("\n") or not text else "\n") + line + "\n"
    with open(path, "w") as handle:
        handle.write(text)


def run(display, data, work, name, source, theory, failures, lfview=None,
        multiplicity="Singlet"):
    """Opens one calculation; lfview "0"/"1" stands for the box clicked,
    None for no choice (the default).  Returns (dump, boxes)."""
    url = makeFrom(data, name, source)
    calc = url[len("file://"):].rstrip("/")
    meta = os.path.join(calc, ".ecce-meta")
    setMeta(meta, ".", "theory", theory)
    setMeta(meta, ".", "spinmultiplicity", multiplicity)
    #  The source's own basis metadata (an ORCA fixture's Parameters/.ecce-meta,
    #  an ECCE-QM fixture's .davprops), so the basis is read as it ran.
    params = os.path.join(source, "Parameters", ".ecce-meta")
    if os.path.exists(params):
        shutil.copy(params, os.path.join(calc, "Parameters", ".ecce-meta"))
    davprops = os.path.join(source, ".davprops")
    if os.path.exists(davprops):
        props = json.load(open(davprops))
        for key, value in props.get("", {}).items():
            setMeta(meta, ".", key, value)
        for key, value in props.get("Parameters/BasisSet.ecce_basisset", {}).items():
            setMeta(os.path.join(calc, "Parameters", ".ecce-meta"),
                    "BasisSet.ecce_basisset", key, value)
    out = os.path.join(work, name)
    dumpPath = os.path.join(work, name + ".dump")
    env = {"ECCE_MODIAGRAM_DUMP": dumpPath}
    if lfview is not None:
        env["ECCE_MODIAGRAM_LFVIEW"] = lfview
    #  Why the full-group labels fail or succeed, for the run log.
    mosym = os.path.join(work, name + ".mosym")
    env["ECCE_DEBUG_MOSYM_LOG"] = mosym
    result = base.runBuilder(display, url, out, SCENE, panel="MO Diagram", extraEnv=env)
    if result.crashed:
        failures.append("%s: the Builder crashed" % name)
    dump = open(dumpPath).read() if os.path.exists(dumpPath) else ""
    boxPath = os.path.join(out, "boxes.txt")
    boxes = open(boxPath).read() if os.path.exists(boxPath) else ""
    print("%s case: %s" % (name, field(dump, "case")))
    print("%s deltao: %s" % (name, field(dump, "deltao")))
    print("%s note: %s" % (name, (field(dump, "note") or "")[:600]))
    if os.path.exists(mosym):
        lines = open(mosym, errors="replace").read().splitlines()
        for l in [l for l in lines if "group" in l.lower() or "fail" in l.lower()][:25]:
            print("  mosym: %s" % l[:300])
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
    os.environ.pop("ECCE_MODIAGRAM_LFVIEW", None)    # no choice made unless a run says so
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
            #  No ECCE_MODIAGRAM_LFVIEW: an octahedral complex opens in the view.
            dump, boxes = run(display, data, work, "crco6", CRCO6, "SCF/RHF", failures)
            if check(dump != "", "Cr(CO)6: the diagram was dumped"):
                check(field(dump, "case") is not None and
                      "(Ligand-field view)" in (field(dump, "note") or ""),
                      "Cr(CO)6: opens in the Ligand-field view with no choice made")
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
                #  A real pi case keeps the calculation's bonding character (decision 9).
                check(len(t2g) == 1 and t2g[0]["label"] == "2t2g" and t2g[0]["character"] == "BONDING" and
                      len(tstar) == 1 and tstar[0]["label"] == "3t2g*",
                      "Cr(CO)6: the labels stay 2t2g (bonding) and 3t2g* (%s)"
                      % [(f["label"], f.get("character")) for f in t2g + tstar])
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

            #  --- Cr(CO)6 with the box unticked: the full diagram -------------
            dump, boxes = run(display, data, work, "crco6-full", CRCO6, "SCF/RHF", failures, lfview="0")
            if check(dump != "", "Cr(CO)6 unticked: the diagram was dumped"):
                note = field(dump, "note") or ""
                check(field(dump, "case") is None and field(dump, "deltao") is None and
                      "(Ligand-field view)" not in note,
                      "Cr(CO)6 unticked: no case word, no Δo arrow, no Ligand-field view band")
                low = min((float(f["energy"]) for f in levels(dump, "centre")
                           if float(f["occupancy"]) > 0), default=0)
                check(low < -0.6, "Cr(CO)6 unticked: the lower CO σ levels are drawn (lowest %.3f Eh)" % low)

            #  --- [Co(NH3)6]3+, BP86: sigma only ----------------------------
            #  The hydrogens break the molecule's symmetry; "octahedral" and
            #  the d-level labels come from the CoN6 core (decision 7).
            dump, boxes = run(display, data, work, "conh36", CONH36, "DFT/RDFT", failures)
            if check(dump != "", "[Co(NH3)6]3+: the diagram was dumped"):
                note = field(dump, "note") or ""
                check("= 54" in note, "[Co(NH3)6]3+: 54 electrons, the charge kept (%s)"
                      % re.findall(r"= \d+", note))
                check("CoN6 core: Oh" in dump and "the whole molecule is" in dump,
                      "[Co(NH3)6]3+: a note names the CoN6 core (Oh) and the whole molecule's group")
                #  The d levels are the metal-majority ones; "*" or " nb" after
                #  the irrep is the bonding character, not part of the label.
                centre = levels(dump, "centre")
                dlab = sorted(re.sub(r"^\d+|\*$| nb$", "", f.get("label") or "").lower()
                              for f in centre if float(f.get("shareLeft", 0)) >= 0.5)
                check(dlab == ["eg", "t2g"],
                      "[Co(NH3)6]3+: the d levels are labelled t2g and eg (%s; all: %s)"
                      % (dlab, [f.get("label") or "" for f in centre]))
                check(field(dump, "case") is not None,
                      "[Co(NH3)6]3+: opens in the Ligand-field view with no choice made")
                check(field(dump, "case") == "σ only",
                      "[Co(NH3)6]3+: the case word is \"σ only\" (got %r)" % field(dump, "case"))
                check("σ only: calculated t2g" in note,
                      "[Co(NH3)6]3+: the headline note keeps \"σ only: calculated t2g ... % metal\"")
                #  Decision 9: sigma only, so the metal t2g (about 5 % N-H) is
                #  non-bonding as textbooks draw it; eg* (about half ligand) stays.
                mt2g = [f for f in centre if f.get("irrep", "").lower() == "t2g" and
                        float(f.get("shareLeft", 0)) >= 0.5]
                check(len(mt2g) == 1 and mt2g[0].get("character") == "NONBONDING" and
                      mt2g[0]["label"].endswith("t2g nb") and "*" not in mt2g[0]["label"] and
                      "*" not in mt2g[0].get("calcLabel", ""),
                      "[Co(NH3)6]3+: the metal t2g is non-bonding, \"t2g nb\" (%s)"
                      % [(f["label"], f.get("character"), f.get("shareRight"), f.get("calcLabel")) for f in mt2g])
                meg = [f for f in centre if f.get("irrep", "").lower() == "eg" and
                       float(f.get("shareLeft", 0)) >= 0.5]
                check(len(meg) == 1 and meg[0].get("character") == "ANTIBONDING" and
                      meg[0]["label"].endswith("eg*"),
                      "[Co(NH3)6]3+: the metal eg stays antibonding, \"eg*\" (%s)"
                      % [(f["label"], f.get("character"), f.get("shareRight")) for f in meg])
                d = field(dump, "deltao") or ""
                check(re.search(r"text=Δo \d+\.\d eV$", d),
                      "[Co(NH3)6]3+ (DFT): the Δo arrow carries its value in eV (%r)" % d)
                check(arrowDrawn(boxes), "[Co(NH3)6]3+: the Δo arrow is drawn in the calculation column")

            #  --- [CrCl6]3-, UKS BP86 quartet: pi donor ------------------------
            dump, boxes = run(display, data, work, "crcl6", CRCL6, "DFT/UDFT", failures,
                              multiplicity="Quartet")
            if check(dump != "", "[CrCl6]3-: the diagram was dumped"):
                check(field(dump, "case") == "π donor",
                      "[CrCl6]3-: the case word is \"π donor\" (got %r)" % field(dump, "case"))
                centre = levels(dump, "centre")
                t2g = [f for f in centre if f.get("irrep", "").lower() == "t2g"]
                metal = [f for f in t2g if float(f["shareLeft"]) >= 0.5]
                partner = [f for f in t2g if metal and f is not metal[0] and
                           f.get("pairing") == metal[0].get("pairing") and int(f["pairing"]) >= 0 and
                           float(f["shareLeft"]) < 0.5 and float(f["occupancy"]) > 0]
                check(len(metal) == 1 and len(partner) == 1,
                      "[CrCl6]3-: the t2g partner (filled, on Cl) is drawn and paired (%s)"
                      % [(f["label"], f.get("pairing"), f.get("shareLeft"), f.get("occupancy")) for f in t2g])
                #  A real pi case keeps the calculation's character: the metal
                #  t2g is the antibonding partner of the filled Cl t2g.
                check(len(metal) == 1 and metal[0].get("character") == "ANTIBONDING" and
                      metal[0]["label"].endswith("t2g*"),
                      "[CrCl6]3-: the metal t2g stays antibonding, \"t2g*\" (%s)"
                      % [(f["label"], f.get("character"), f.get("shareRight")) for f in metal])
                d = field(dump, "deltao") or ""
                check(re.search(r"text=Δo \d+\.\d eV$", d),
                      "[CrCl6]3- (DFT): the Δo arrow carries its value in eV (%r)" % d)
                check(arrowDrawn(boxes), "[CrCl6]3-: the Δo arrow is drawn in the calculation column")

            #  --- not octahedral: unchanged, no Ligand-field view ---------------
            for name, source, theory, mult, what in (
                    ("n2", N2, "DFT/RDFT", "Singlet", "N₂"),
                    ("cocl4", COCL4, "DFT/UDFT", "Quartet", "[CoCl4]2- (Td)")):
                dump, boxes = run(display, data, work, name, source, theory, failures,
                                  multiplicity=mult)
                if check(dump != "" and levels(dump, "centre"), "%s: the diagram was dumped" % what):
                    check(field(dump, "case") is None and field(dump, "deltao") is None and
                          "(Ligand-field view)" not in (field(dump, "note") or ""),
                          "%s: does not open in the Ligand-field view" % what)
        finally:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                           env=display.env(), timeout=120)
    if not failures:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
