#!/usr/bin/env python3
"""md.gmxtask leaves the PME grid to grompp, whatever grid the stored task carries."""
import os
import subprocess
import sys

TOP = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PARSERS = os.path.join(TOP, "scripts", "parsers")
XML = """<ecceMdSetup>
  <TaskType>%s</TaskType>
  <Interaction>
    <InteractionOption>%d</InteractionOption>
%s  </Interaction>
</ecceMdSetup>
"""
bad = 0


def check(ok, what):
    global bad
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    bad += not ok


def mdp(task, option, grid):
    text = XML % (task, option, "    <GridDimensions>%d</GridDimensions>\n" % grid if grid else "")
    env = dict(os.environ, ECCE_HOME=TOP)
    r = subprocess.run([sys.executable, os.path.join(PARSERS, "md.gmxtask")], input=text.encode(),
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env)
    if r.returncode:
        print(r.stderr.decode(errors="replace")[-400:])
    return r.stdout.decode()


for task in ("ecceMdOptimize", "ecceMdEquilibrate", "ecceMdDynamics"):
    plain = mdp(task, 0, 0)
    check("= PME" in plain, "%s: an input with PME is written" % task)
    for grid in (8, 32, 128):
        out = mdp(task, 0, grid)
        check(out == plain and "fourier" not in out, "%s: a stored grid of %d changes nothing" % (task, grid))
sys.exit(1 if bad else 0)
