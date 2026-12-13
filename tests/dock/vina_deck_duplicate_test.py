#!/usr/bin/env python3
"""A Vina deck with a repeated ECCE comment resolves the same way for the job
as it does in the editor: the last line wins (#1446).

gensub extracts LIGAND_ATOMS, RECEPTOR_ATOMS and FLEXIBLE_AMIDES from the deck
into shell variables.  Without a tail the variable held EVERY matching line at
once, so a hand-edited deck ran with an atom list the editor never showed, and
a repeated FLEXIBLE_AMIDES=1 turned flexible amides off ("1\\n1" is not "1").
This runs the three assignments gensub emits, against a deck that repeats each
key, and checks what the job would actually use.
"""
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
GENSUB = os.path.join(REPO, "scripts", "gensub")

DECK = """#| LIGAND_ATOMS=11-14
#| RECEPTOR_ATOMS=1-10
#| FLEXIBLE_AMIDES=1
#| LIGAND_ATOMS=11-13
#| RECEPTOR_ATOMS=1-9
#| FLEXIBLE_AMIDES=1
"""
WANT = {"LIGAND_ATOMS": "11-13", "RECEPTOR_ATOMS": "1-9",
        "FLEXIBLE_AMIDES": "1"}


def main():
    if not os.path.exists(GENSUB):
        print("SKIP: no %s" % GENSUB)
        return 77
    source = open(GENSUB).read()
    #  The assignments as gensub writes them, taken from its own source so the
    #  test cannot drift from the script.
    lines = []
    for key in WANT:
        m = re.search(r'"(%s=`sed -n [^`]*`)\\n"' % key, source)
        if not m:
            print("FAIL: no %s assignment found in gensub" % key)
            return 1
        lines.append(m.group(1))

    failures = []
    work = tempfile.mkdtemp(prefix="vinadup")
    try:
        prep = os.path.join(work, "vina.ecceprep")
        #  What gensub's awk leaves behind: the comments with "#| " stripped.
        with open(prep, "w") as handle:
            handle.write("".join(l[3:] for l in DECK.splitlines(True)))
        script = "cd %s\n%s\n" % (work, "\n".join(lines))
        for key in WANT:
            script += 'printf "%s=[%%s]\\n" "$%s"\n' % (key, key)
        out = subprocess.run(["/bin/sh", "-c", script], capture_output=True,
                             text=True).stdout
        for key, want in sorted(WANT.items()):
            got = re.search(re.escape(key) + r"=\[([^\]]*)\]", out)
            got = got.group(1) if got else "<none>"
            ok = got == want
            print("  %s  %s is %r, want %r"
                  % ("PASS" if ok else "FAIL", key, got, want))
            if not ok:
                failures.append("%s is %r, want %r" % (key, got, want))
        #  The consequence that is easy to miss: the flex flag is compared
        #  against the literal 1, so any extra line silently disables it.
        flex = re.search(r"FLEXIBLE_AMIDES=\[([^\]]*)\]", out)
        if flex and flex.group(1) != "1":
            failures.append("flexible amides would be off: %r" % flex.group(1))
    finally:
        import shutil
        shutil.rmtree(work, ignore_errors=True)

    print("FAILED: " + "; ".join(failures) if failures
          else "PASSED: a repeated deck comment resolves to its last line")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
