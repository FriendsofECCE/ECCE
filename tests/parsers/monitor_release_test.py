#!/usr/bin/env python3
"""Release=<pattern> (#602): an Opt+Freq job delivers the optimised structure's
results while the frequencies run, and stores the same results at the end.

Both monitors run live on a growing copy of each fixture, with the shipped
.desc and with the same file without its Release lines.  The blocks go through
the shipped parser scripts in the order they arrive.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import eccejobmonitor_sim as sim  # noqa: E402
from monitor_follow_test import messages  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
SCRIPTS = os.path.join(ROOT, "scripts")
PARSERS = os.path.join(SCRIPTS, "parsers")
FIX = os.path.join(HERE, "fixtures")
MONITORS = [("python", [sys.executable, os.path.join(SCRIPTS, "eccejobmonitor")])]
if shutil.which("perl"):
    MONITORS.append(("perl", ["perl", os.path.join(SCRIPTS, "eccejobmonitor.pl")]))

# desc, output, line in the frequency stage to stop at, properties wanted there
CASES = [
    ("orca", "orca/h2o_optfreq.out", "POPLE LINEAR EQUATION SOLVER",
     ["MO", "ORBENG", "ORBOCC", "MULLIKEN", "LOEWDIN"]),
    ("orca", "orca/ethanol_sym_optfreq.out", "VIBRATIONAL FREQUENCIES",
     ["ORBSYM", "MULLIKEN", "LOEWDIN", "DIPOLE"]),
    ("gaussian-16", "gaussian-16/h2o_optfreq.log", "#P Geom=AllCheck",
     ["ORBOCC", "MULLIKEN", "DIPOLE", "QUADPOLE"]),
    ("nwchem", "nwchem/h2o_dft_optfreq.eprint", "%begin%iterative total density difference",
     ["MO", "ORBENG", "ORBOCC", "ORBSYM", "DIPOLE", "TE", "SCFITERVEC"]),
]
fails = 0


def check(ok, what):
    global fails
    print("  %s  %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok


def live(command, desc_text, text, cut, work):
    """(messages when the output stood at `cut`, all messages)"""
    os.makedirs(work)
    with open(os.path.join(work, "t.desc"), "w", encoding="latin-1") as fh:
        fh.write(desc_text)
    job_out = open(os.path.join(work, "job.out"), "wb")
    job_out.write(text[:cut])
    job_out.flush()
    out = os.path.join(work, "out")
    job = subprocess.Popen(["sleep", "300"])
    log = open(os.path.join(work, "log"), "wb")
    mon = subprocess.Popen(
        command + ["-commType", "stdio", "-monitoringMode", "live", "-jobOutputFile", "job.out",
                   "-parseDescriptorFile", "t.desc", "-parseTypes", "ALL", "-outputFile", out,
                   "-calcName", "p", "-logFile", "m.log", "-filesToTransfer", "",
                   "-importDir", work + os.sep, "-timePauseReadLine", "1",
                   "-timePauseJobExist", "1", "-timePauseJobDone", "1", "-timePauseFileExist", "1",
                   "-timePauseFileExistStat", "1", "-jobQ", "shell", "-jobId", str(job.pid)],
        cwd=work, stdin=subprocess.DEVNULL, stdout=log, stderr=log)
    try:
        # steady for two of the monitor's reading pauses = it has read the cut
        size, since = -1, time.time()
        quiet = sim.patience.limit(2.5)
        end = since + sim.patience.limit(60)
        while time.time() < end and (size <= 0 or time.time() - since < quiet):
            now = os.path.getsize(out) if os.path.exists(out) else 0
            if now != size:
                size, since = now, time.time()
            time.sleep(0.2)
        running = messages(out)
        job_out.write(text[cut:])
        job_out.close()
        job.kill()
        job.wait()
        with open(os.path.join(work, ".ecce.status"), "w") as fh:
            fh.write("0\n")
        check(mon.wait(timeout=90) == 0, "monitor exit status %s" % mon.returncode)
    finally:
        for proc in (job, mon):
            if proc.poll() is None:
                proc.kill()
                proc.wait()
        log.close()
    return running, messages(out)


def blocks(msgs):
    """(bookmark, parse type, count, text) of every property message"""
    return [tuple(m[1:4]) + ("\0".join(m[4:]),) for m in msgs if m[0] == "jmPROP"]


class Block(object):
    def __init__(self, text):
        self.text = text


def stored(desc, blks, work):
    """The properties after these blocks, a later one replacing an earlier."""
    os.makedirs(work)
    props = {}
    for _, ptype, _, text in blks:
        entry = [e for e in desc.entries if e.type == ptype][0]
        out, err, rc = sim.run_parser(PARSERS, entry, Block(text), (".", "GeoVib", "SCF", "RHF", "0"), workdir=work)
        if rc or err:
            check(False, "%s: exit %d %s" % (ptype, rc, err[:200]))
        for rec in sim.parse_parser_output(out):
            props[rec["key"]] = rec["sections"]
    return props


def main():
    top = tempfile.mkdtemp(prefix="release-", dir=os.environ.get("ECCE_TEST_TMP"))
    try:
        for n, (name, fixture, marker, wanted) in enumerate(CASES):
            path = os.path.join(PARSERS, name + ".desc")
            desc = sim.read_desc(path)
            new_text = open(path, encoding="latin-1").read()
            old_text = "".join(ln for ln in new_text.splitlines(True) if not ln.startswith("Release="))
            text = open(os.path.join(FIX, fixture), "rb").read()
            at = text.rindex(marker.encode())
            cut = text.index(b"\n", at) + 1
            seen = []
            for lang, command in MONITORS:
                print("%s, %s monitor" % (fixture, lang))
                work = os.path.join(top, "%d-%s" % (n, lang))
                old_run, old_all = live(command, old_text, text, cut, work + "-old")
                new_run, new_all = live(command, new_text, text, cut, work + "-new")
                seen.append(blocks(new_all))
                released = [e.type for e in desc.entries if "release" in e.rules]
                early = [b for b in blocks(new_all) if b[0] != "EOF" and b[1] in released]
                rest = [b for b in blocks(new_all) if b not in early]
                check(early and rest == blocks(old_all),
                      "%d blocks early; the others are the old run's, in its order" % len(early))
                check(all(b[0].isdigit() for b in early), "an early block's bookmark is a file position")
                if lang == "python":
                    now = stored(desc, blocks(new_run), work + "-p1")
                    before = stored(desc, blocks(old_run), work + "-p2")
                    missing = [k for k in wanted if k not in now]
                    check(not missing, "in the middle of the frequencies: missing %s; new there: %s"
                          % (missing, " ".join(sorted(set(now) - set(before)))))
                    end_new = stored(desc, blocks(new_all), work + "-p3")
                    end_old = stored(desc, blocks(old_all), work + "-p4")
                    check(end_new == end_old, "%d stored properties at the end, the same as without Release" % len(end_old))
            check(all(s == seen[0] for s in seen), "both monitors sent the same blocks")
    finally:
        shutil.rmtree(top, ignore_errors=True)
    print("FAILED: %d" % fails if fails else "PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
