"""Is a program that a test needs usable here?  One line says why not.

A program that is installed but does not run (a build for another processor, a
queue without a node) tells nothing about ECCE: the test is skipped, and says so.
A program that runs and gives a wrong answer is never excused here.
"""

import os
import shutil
import signal
import subprocess
import tempfile


def g16Problem(exe):
    """'' if Gaussian 16 finishes a hydrogen atom, else the reason."""
    if not (exe and os.access(exe, os.X_OK)):
        return "no Gaussian 16"
    work = tempfile.mkdtemp(prefix="g16probe-", dir=os.path.expanduser("~/.cache")
                            if os.path.isdir(os.path.expanduser("~/.cache")) else None)
    root = os.path.dirname(exe)
    try:
        run = subprocess.run(
            [exe], cwd=work, input="# HF/STO-3G\n\nprobe\n\n0 2\nH 0. 0. 0.\n\n",
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60,
            universal_newlines=True, errors="replace",
            env=dict(os.environ, GAUSS_EXEDIR=root, GAUSS_SCRDIR=work,
                     g16root=os.path.dirname(root)))
    except (OSError, subprocess.TimeoutExpired) as why:
        return "Gaussian 16 does not run: %s" % why
    finally:
        shutil.rmtree(work, ignore_errors=True)
    if "Normal termination" in run.stdout:
        return ""
    if run.returncode < 0:
        return "Gaussian 16 crashes on this machine (%s)" % signal.Signals(-run.returncode).name
    return "Gaussian 16 does not finish a hydrogen atom (exit status %d)" % run.returncode


def slurmProblem():
    """'' if some Slurm node can take a job now or later, else the reason."""
    if not shutil.which("sinfo"):
        return "no Slurm"
    try:
        run = subprocess.run(["sinfo", "-h", "-o", "%t"], stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT, timeout=20, universal_newlines=True)
    except (OSError, subprocess.TimeoutExpired) as why:
        return "Slurm does not answer: %s" % why
    states = run.stdout.split()
    if run.returncode != 0:
        return "Slurm does not answer: %s" % " ".join(states)[:120]
    #  A trailing * is a node that does not respond.
    if any(s in ("idle", "mix", "alloc", "comp") for s in states):
        return ""
    return "Slurm has no usable node (%s)" % (", ".join(sorted(set(states))) or "none")
