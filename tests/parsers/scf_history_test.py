#!/usr/bin/env python3
"""SCF iterations and convergence per geometry step (#706), Gaussian 16 and NWChem.

The shipped monitor reads each output whole, and live as it grows; both must
store the same two series.  What stands when the file is cut in the middle of
an SCF is what a run that stopped there leaves: the steps before it.
"""
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import eccejobmonitor_sim as sim  # noqa: E402
from monitor_release_test import FIX, MONITORS, PARSERS, Block, blocks, live  # noqa: E402

# desc, output, parser arguments, line of the last SCF to cut after,
# the whole series, and the steps finished at the cut
CASES = [
    ("gaussian-16", "gaussian-16/nh3_opt_scf_failed.log", ("Geometry", "SCF", "RHF", "0"),
     "Requested convergence on RMS density matrix", ([10, 129, 8], [1, 0, 1]), 2),
    ("nwchem", "nwchem/h2o_dft_optfreq.eprint", ("GeoVib", "DFT", "RDFT", "0"),
     "task_optimize driver task_gradient dft%begin%iteration counter", ([6, 11, 4, 2], [1, 1, 1, 1]), 1),
    ("nwchem", "nwchem/h2o_opt_scf_failed.eprint", ("Geometry", "DFT", "RDFT", "0"),
     "dft%begin%iteration counter", ([4], [0]), 0),
]


def series(desc, texts, args, work):
    """The two series these blocks append, in the order they came."""
    os.makedirs(work)
    out = {"SCFITERVEC": [], "SCFCONVVEC": []}
    for ptype, text in texts:
        entry = [e for e in desc.entries if e.type == ptype][0]
        got, err, rc = sim.run_parser(PARSERS, entry, Block(text), (".",) + args, workdir=work)
        assert not rc and not err, (ptype, err)
        for rec in sim.parse_parser_output(got):
            if rec["key"] in out:
                out[rec["key"]].append(int("".join(rec["sections"]["values"])))
    return out["SCFITERVEC"], out["SCFCONVVEC"]


def main():
    top = tempfile.mkdtemp(prefix="scfhist-", dir=os.environ.get("ECCE_TEST_TMP"))
    bad = 0
    try:
        for n, (name, fixture, args, marker, want, done) in enumerate(CASES):
            path = os.path.join(PARSERS, name + ".desc")
            desc = sim.read_desc(path)
            text = open(os.path.join(FIX, fixture), "rb").read()
            cut = text.index(b"\n", text.rindex(marker.encode())) + 1
            for lang, command in MONITORS:
                work = os.path.join(top, "%d-%s" % (n, lang))
                desc_text = open(path, encoding="latin-1").read()
                running, grown = live(command, desc_text, text, cut, work)
                _, whole = live(command, desc_text, text, len(text), work + "-w")
                for what, msgs, expect in (
                        ("whole", whole, want), ("grown", grown, want),
                        ("cut", running, tuple(v[:done] for v in want))):
                    got = series(desc, [b[1:4:2] for b in blocks(msgs)], args, "%s-%s" % (work, what))
                    ok = got == expect
                    bad += not ok
                    print("  %s  %s, %s monitor, %s: %s" % ("ok  " if ok else "FAIL", fixture, lang, what, got))
    finally:
        shutil.rmtree(top, ignore_errors=True)
    print("FAILED: %d" % bad if bad else "PASS")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
