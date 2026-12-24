#!/usr/bin/env python3
"""ai.ecceqm writes "trace true" from the Theory Details tick box and nothing
without it; the import of a traced run keeps its theory."""
import os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), os.pardir, os.pardir))
PARSERS = os.path.join(ROOT, "scripts", "parsers")
CASES = [("Energy", "1", "trace true"),
         ("Geometry", "1", "trace true"),
         ("Energy", "0", None),
         ("Energy", None, None)]


def deck(runtype, trace):
    work = tempfile.mkdtemp(prefix="ecce-qmdeck-")
    try:
        shutil.copy(os.path.join(PARSERS, "ecceqm.tpl"), os.path.join(work, "t.tpl"))
        open(os.path.join(work, "w.frag"), "w").write(
            "# frag\nnum_atoms: 3\ntitle: w\natom_info: symbol\natom_list:\n"
            "O 0 0 0.1\nH 0 0.76 -0.47\nH 0 -0.76 -0.47\n")
        open(os.path.join(work, "w.basis"), "w").write("basis 6-31G*\nend\n")
        params = ["Category: SCF", "Theory: HF", "RunType: " + runtype, "Charge: 0",
                  "ChemSys.Multiplicity: 1"]
        if trace is not None:
            params.append("ES.Theory.ECCEQM.Trace: " + trace)
        open(os.path.join(work, "w.param"), "w").write("\n".join(params) + "\n")
        p = subprocess.run([sys.executable, os.path.join(PARSERS, "ai.ecceqm"), "-p", "-f", "-b",
                            "-n", "w", "-t", "t.tpl"], cwd=work, capture_output=True,
                           text=True, env=dict(os.environ, ECCE_HOME=ROOT))
        if p.returncode:
            raise RuntimeError(p.stderr)
        return open(os.path.join(work, "t.tpl")).read()
    finally:
        shutil.rmtree(work, ignore_errors=True)


def imported(text):
    work = tempfile.mkdtemp(prefix="ecce-qmdeck-")
    try:
        open(os.path.join(work, "w.qmout"), "w").write(text)
        return subprocess.run([sys.executable, os.path.join(PARSERS, "ECCE-QM.expt"), "w.qmout"], cwd=work,
                              capture_output=True, text=True, env=dict(os.environ, ECCE_HOME=ROOT)).stdout
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    fails = 0
    for runtype, trace, want in CASES:
        got = [l for l in deck(runtype, trace).splitlines() if l.startswith("trace")]
        ok = got == ([want] if want else [])
        print("%-4s %s Trace=%s -> %s" % ("ok" if ok else "FAIL", runtype, trace, got))
        fails += not ok
    out = open(os.path.join(ROOT, "tests/parsers/fixtures/ecceqm/water_scf_trace.qmout")).read()
    out = re.sub(r"^method .*", "method hf", out, count=1, flags=re.M)   # an HF run as the program writes it
    out = re.sub(r"(?<=\nbegin scf_trace)(.*\n)method .*", r"\1method hf hf restricted", out)
    got = imported(out)
    ok = "HF" in got and "DFT" not in got and got == imported(re.sub(r"(?ms)^begin scf_trace.*?^end scf_trace\n", "", out))
    print("%-4s a traced HF run is imported as HF, as without its trace" % ("ok" if ok else "FAIL"))
    fails += not ok
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
